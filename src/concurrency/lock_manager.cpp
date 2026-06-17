#include "concurrency/lock_manager.h"

#include <algorithm>
#include <functional>
#include <iostream>
#include <thread>

#include "common/rowid.h"
#include "concurrency/txn.h"
#include "concurrency/txn_manager.h"

void LockManager::SetTxnMgr(TxnManager *txn_mgr) { txn_mgr_ = txn_mgr; }

bool LockManager::LockShared(Txn *txn, const RowId &rid) {
    // READ_UNCOMMITTED cannot acquire shared locks; reads are allowed to bypass locking.
    if (txn->GetIsolationLevel() == IsolationLevel::kReadUncommitted) {
        txn->SetState(TxnState::kAborted);
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockSharedOnReadUncommitted);
    }
    LockPrepare(txn, rid);
    std::unique_lock<std::mutex> lock(latch_);
    auto &queue = lock_table_[rid];
    if (txn->GetSharedLockSet().count(rid) != 0 || txn->GetExclusiveLockSet().count(rid) != 0) {
        return true;
    }
    queue.EmplaceLockRequest(txn->GetTxnId(), LockMode::kShared);
    auto iter = queue.GetLockRequestIter(txn->GetTxnId());
    // A shared lock is blocked by an active writer or by a pending upgrade. The
    // upgrade flag prevents new readers from starving a transaction that is
    // trying to promote its S lock to X.
    while (queue.is_writing_ || queue.is_upgrading_) {
        CheckAbort(txn, queue);
        // Record temporary waits-for edges from this blocked transaction to all
        // current holders. The background detector also rebuilds these edges
        // periodically, but keeping them here makes GetEdgeList useful in tests.
        for (const auto &request : queue.req_list_) {
            if (request.txn_id_ != txn->GetTxnId() && request.granted_ != LockMode::kNone) {
                AddEdge(txn->GetTxnId(), request.txn_id_);
            }
        }
        queue.cv_.wait_for(lock, std::chrono::milliseconds(50));
        waits_for_[txn->GetTxnId()].clear();
    }
    iter->granted_ = LockMode::kShared;
    queue.sharing_cnt_++;
    txn->GetSharedLockSet().insert(rid);
    waits_for_[txn->GetTxnId()].clear();
    return true;
}

bool LockManager::LockExclusive(Txn *txn, const RowId &rid) {
    LockPrepare(txn, rid);
    std::unique_lock<std::mutex> lock(latch_);
    auto &queue = lock_table_[rid];
    if (txn->GetExclusiveLockSet().count(rid) != 0) {
        return true;
    }
    queue.EmplaceLockRequest(txn->GetTxnId(), LockMode::kExclusive);
    auto iter = queue.GetLockRequestIter(txn->GetTxnId());
    // X locks require complete ownership of the RID: no writer and no readers.
    while (queue.is_writing_ || queue.sharing_cnt_ > 0) {
        CheckAbort(txn, queue);
        for (const auto &request : queue.req_list_) {
            if (request.txn_id_ != txn->GetTxnId() && request.granted_ != LockMode::kNone) {
                AddEdge(txn->GetTxnId(), request.txn_id_);
            }
        }
        queue.cv_.wait_for(lock, std::chrono::milliseconds(50));
        waits_for_[txn->GetTxnId()].clear();
    }
    iter->granted_ = LockMode::kExclusive;
    queue.is_writing_ = true;
    txn->GetExclusiveLockSet().insert(rid);
    waits_for_[txn->GetTxnId()].clear();
    return true;
}

bool LockManager::LockUpgrade(Txn *txn, const RowId &rid) {
    LockPrepare(txn, rid);
    std::unique_lock<std::mutex> lock(latch_);
    auto &queue = lock_table_[rid];
    // Only one transaction may upgrade on a RID. If two readers both wait for
    // each other to release S locks, neither can make progress, so the second
    // upgrader is aborted immediately.
    if (queue.is_upgrading_) {
        txn->SetState(TxnState::kAborted);
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kUpgradeConflict);
    }
    if (txn->GetExclusiveLockSet().count(rid) != 0) {
        return true;
    }
    if (txn->GetSharedLockSet().count(rid) == 0) {
        return false;
    }

    auto iter = queue.GetLockRequestIter(txn->GetTxnId());
    queue.is_upgrading_ = true;
    iter->lock_mode_ = LockMode::kExclusive;
    iter->granted_ = LockMode::kNone;
    queue.sharing_cnt_--;
    txn->GetSharedLockSet().erase(rid);

    // After removing our own S lock, wait for every other holder to leave.
    while (queue.is_writing_ || queue.sharing_cnt_ > 0) {
        CheckAbort(txn, queue);
        for (const auto &request : queue.req_list_) {
            if (request.txn_id_ != txn->GetTxnId() && request.granted_ != LockMode::kNone) {
                AddEdge(txn->GetTxnId(), request.txn_id_);
            }
        }
        queue.cv_.wait_for(lock, std::chrono::milliseconds(50));
        waits_for_[txn->GetTxnId()].clear();
    }
    iter->granted_ = LockMode::kExclusive;
    queue.is_writing_ = true;
    queue.is_upgrading_ = false;
    txn->GetExclusiveLockSet().insert(rid);
    waits_for_[txn->GetTxnId()].clear();
    return true;
}

bool LockManager::Unlock(Txn *txn, const RowId &rid) {
    std::unique_lock<std::mutex> lock(latch_);
    auto table_iter = lock_table_.find(rid);
    if (table_iter == lock_table_.end()) {
        return false;
    }
    auto &queue = table_iter->second;
    if (queue.req_list_iter_map_.find(txn->GetTxnId()) == queue.req_list_iter_map_.end()) {
        return false;
    }
    auto iter = queue.GetLockRequestIter(txn->GetTxnId());
    if (iter->granted_ == LockMode::kShared) {
        queue.sharing_cnt_--;
        txn->GetSharedLockSet().erase(rid);
    } else if (iter->granted_ == LockMode::kExclusive) {
        queue.is_writing_ = false;
        txn->GetExclusiveLockSet().erase(rid);
    }
    if (queue.is_upgrading_ && iter->txn_id_ == txn->GetTxnId()) {
        queue.is_upgrading_ = false;
    }
    queue.EraseLockRequest(txn->GetTxnId());
    // Under repeatable read, releasing the first lock moves the transaction into
    // the shrinking phase; 2PL then forbids taking any new lock.
    if (txn->GetState() == TxnState::kGrowing && txn->GetIsolationLevel() == IsolationLevel::kRepeatedRead) {
        txn->SetState(TxnState::kShrinking);
    }
    DeleteNode(txn->GetTxnId());
    queue.cv_.notify_all();
    return true;
}

void LockManager::LockPrepare(Txn *txn, const RowId &rid) {
    // Centralized pre-check for all lock acquisition APIs.
    if (txn->GetState() == TxnState::kAborted) {
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kDeadlock);
    }
    if (txn->GetState() == TxnState::kShrinking) {
        txn->SetState(TxnState::kAborted);
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockOnShrinking);
    }
}

void LockManager::CheckAbort(Txn *txn, LockManager::LockRequestQueue &req_queue) {
    if (txn->GetState() != TxnState::kAborted) {
        return;
    }
    // The deadlock detector marks the victim aborted and wakes waiters. The
    // victim removes its pending request here before throwing to the caller.
    req_queue.EraseLockRequest(txn->GetTxnId());
    req_queue.is_upgrading_ = false;
    waits_for_[txn->GetTxnId()].clear();
    req_queue.cv_.notify_all();
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kDeadlock);
}

void LockManager::AddEdge(txn_id_t t1, txn_id_t t2) {
    waits_for_[t1].insert(t2);
}

void LockManager::RemoveEdge(txn_id_t t1, txn_id_t t2) {
    auto iter = waits_for_.find(t1);
    if (iter == waits_for_.end()) {
        return;
    }
    iter->second.erase(t2);
    if (iter->second.empty()) {
        waits_for_.erase(iter);
    }
}

bool LockManager::HasCycle(txn_id_t &newest_tid_in_cycle) {
    newest_tid_in_cycle = INVALID_TXN_ID;
    std::set<txn_id_t> nodes;
    for (const auto &edge : waits_for_) {
        nodes.insert(edge.first);
        for (auto dst : edge.second) {
            nodes.insert(dst);
        }
    }

    std::unordered_set<txn_id_t> visited;
    std::unordered_set<txn_id_t> in_stack;
    std::vector<txn_id_t> path;
    // DFS over the waits-for graph. When an edge points to a node already in
    // the recursion stack, the stack segment is one deadlock cycle. The victim
    // policy used by the tests is to abort the youngest transaction, represented
    // by the largest transaction id in that cycle.
    std::function<bool(txn_id_t)> dfs = [&](txn_id_t node) {
        visited.insert(node);
        in_stack.insert(node);
        path.push_back(node);
        auto iter = waits_for_.find(node);
        if (iter != waits_for_.end()) {
            for (auto next : iter->second) {
                if (visited.find(next) == visited.end()) {
                    if (dfs(next)) {
                        return true;
                    }
                } else if (in_stack.find(next) != in_stack.end()) {
                    auto start = std::find(path.begin(), path.end(), next);
                    newest_tid_in_cycle = *std::max_element(start, path.end());
                    return true;
                }
            }
        }
        path.pop_back();
        in_stack.erase(node);
        return false;
    };

    for (auto node : nodes) {
        if (visited.find(node) == visited.end() && dfs(node)) {
            return true;
        }
    }
    return false;
}

void LockManager::DeleteNode(txn_id_t txn_id) {
    // Remove the node and every incoming edge so later cycle checks see a graph
    // consistent with the victim/finished transaction no longer participating.
    waits_for_.erase(txn_id);
    for (auto &edge : waits_for_) {
        edge.second.erase(txn_id);
    }

    auto *txn = txn_mgr_->GetTransaction(txn_id);
    if (txn == nullptr) {
        return;
    }

    for (const auto &row_id: txn->GetSharedLockSet()) {
        for (const auto &lock_req: lock_table_[row_id].req_list_) {
            if (lock_req.granted_ == LockMode::kNone) {
                RemoveEdge(lock_req.txn_id_, txn_id);
            }
        }
    }

    for (const auto &row_id: txn->GetExclusiveLockSet()) {
        for (const auto &lock_req: lock_table_[row_id].req_list_) {
            if (lock_req.granted_ == LockMode::kNone) {
                RemoveEdge(lock_req.txn_id_, txn_id);
            }
        }
    }
}

void LockManager::RunCycleDetection() {
    while (enable_cycle_detection_) {
        std::this_thread::sleep_for(cycle_detection_interval_);
        std::unique_lock<std::mutex> lock(latch_);
        // Rebuild the waits-for graph from the source of truth: every blocked
        // request waits for all currently granted holders on the same RID.
        waits_for_.clear();
        for (const auto &table_item : lock_table_) {
            const auto &queue = table_item.second;
            for (const auto &waiter : queue.req_list_) {
                if (waiter.granted_ != LockMode::kNone) {
                    continue;
                }
                for (const auto &holder : queue.req_list_) {
                    if (holder.txn_id_ != waiter.txn_id_ && holder.granted_ != LockMode::kNone) {
                        AddEdge(waiter.txn_id_, holder.txn_id_);
                    }
                }
            }
        }
        txn_id_t victim = INVALID_TXN_ID;
        // There may be multiple independent cycles. Keep removing the youngest
        // transaction from each detected cycle before sleeping again.
        while (HasCycle(victim)) {
            auto *txn = txn_mgr_ == nullptr ? nullptr : txn_mgr_->GetTransaction(victim);
            if (txn != nullptr) {
                txn->SetState(TxnState::kAborted);
            }
            DeleteNode(victim);
            for (auto &table_item : lock_table_) {
                table_item.second.cv_.notify_all();
            }
            victim = INVALID_TXN_ID;
        }
    }
}

std::vector<std::pair<txn_id_t, txn_id_t>> LockManager::GetEdgeList() {
    std::vector<std::pair<txn_id_t, txn_id_t>> result;
    for (const auto &edge : waits_for_) {
        for (auto dst : edge.second) {
            result.emplace_back(edge.first, dst);
        }
    }
    return result;
}
