#include "concurrency/lock_manager.h"

#include <algorithm>
#include <functional>
#include <iostream>
#include <thread>

#include "common/rowid.h"
#include "concurrency/txn.h"
#include "concurrency/txn_manager.h"

void LockManager::SetTxnMgr(TxnManager *txn_mgr) { txn_mgr_ = txn_mgr; }

/**
 * TODO: Student Implement
 */
bool LockManager::LockShared(Txn *txn, const RowId &rid) {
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
    while (queue.is_writing_ || queue.is_upgrading_) {
        CheckAbort(txn, queue);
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

/**
 * TODO: Student Implement
 */
bool LockManager::LockExclusive(Txn *txn, const RowId &rid) {
    LockPrepare(txn, rid);
    std::unique_lock<std::mutex> lock(latch_);
    auto &queue = lock_table_[rid];
    if (txn->GetExclusiveLockSet().count(rid) != 0) {
        return true;
    }
    queue.EmplaceLockRequest(txn->GetTxnId(), LockMode::kExclusive);
    auto iter = queue.GetLockRequestIter(txn->GetTxnId());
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

/**
 * TODO: Student Implement
 */
bool LockManager::LockUpgrade(Txn *txn, const RowId &rid) {
    LockPrepare(txn, rid);
    std::unique_lock<std::mutex> lock(latch_);
    auto &queue = lock_table_[rid];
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

/**
 * TODO: Student Implement
 */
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
    if (txn->GetState() == TxnState::kGrowing && txn->GetIsolationLevel() == IsolationLevel::kRepeatedRead) {
        txn->SetState(TxnState::kShrinking);
    }
    DeleteNode(txn->GetTxnId());
    queue.cv_.notify_all();
    return true;
}

/**
 * TODO: Student Implement
 */
void LockManager::LockPrepare(Txn *txn, const RowId &rid) {
    if (txn->GetState() == TxnState::kAborted) {
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kDeadlock);
    }
    if (txn->GetState() == TxnState::kShrinking) {
        txn->SetState(TxnState::kAborted);
        throw TxnAbortException(txn->GetTxnId(), AbortReason::kLockOnShrinking);
    }
}

/**
 * TODO: Student Implement
 */
void LockManager::CheckAbort(Txn *txn, LockManager::LockRequestQueue &req_queue) {
    if (txn->GetState() != TxnState::kAborted) {
        return;
    }
    req_queue.EraseLockRequest(txn->GetTxnId());
    req_queue.is_upgrading_ = false;
    waits_for_[txn->GetTxnId()].clear();
    req_queue.cv_.notify_all();
    throw TxnAbortException(txn->GetTxnId(), AbortReason::kDeadlock);
}

/**
 * TODO: Student Implement
 */
void LockManager::AddEdge(txn_id_t t1, txn_id_t t2) {
    waits_for_[t1].insert(t2);
}

/**
 * TODO: Student Implement
 */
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

/**
 * TODO: Student Implement
 */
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

/**
 * TODO: Student Implement
 */
void LockManager::RunCycleDetection() {
    while (enable_cycle_detection_) {
        std::this_thread::sleep_for(cycle_detection_interval_);
        std::unique_lock<std::mutex> lock(latch_);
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

/**
 * TODO: Student Implement
 */
std::vector<std::pair<txn_id_t, txn_id_t>> LockManager::GetEdgeList() {
    std::vector<std::pair<txn_id_t, txn_id_t>> result;
    for (const auto &edge : waits_for_) {
        for (auto dst : edge.second) {
            result.emplace_back(edge.first, dst);
        }
    }
    return result;
}
