#ifndef MINISQL_RECOVERY_MANAGER_H
#define MINISQL_RECOVERY_MANAGER_H

#include <map>
#include <unordered_map>
#include <vector>

#include "recovery/log_rec.h"

using KvDatabase = std::unordered_map<KeyType, ValType>;
using ATT = std::unordered_map<txn_id_t, lsn_t>;

struct CheckPoint {
    lsn_t checkpoint_lsn_{INVALID_LSN};
    ATT active_txns_{};
    KvDatabase persist_data_{};

    inline void AddActiveTxn(txn_id_t txn_id, lsn_t last_lsn) { active_txns_[txn_id] = last_lsn; }

    inline void AddData(KeyType key, ValType val) { persist_data_.emplace(std::move(key), val); }
};

class RecoveryManager {
public:
    /**
    * TODO: Student Implement
    */
    void Init(CheckPoint &last_checkpoint) {
        persist_lsn_ = last_checkpoint.checkpoint_lsn_;
        active_txns_ = last_checkpoint.active_txns_;
        data_ = last_checkpoint.persist_data_;
    }

    /**
    * TODO: Student Implement
    */
    void RedoPhase() {
        for (const auto &item : log_recs_) {
            auto log = item.second;
            if (log->lsn_ <= persist_lsn_) {
                continue;
            }
            switch (log->type_) {
                case LogRecType::kBegin:
                    active_txns_[log->txn_id_] = log->lsn_;
                    break;
                case LogRecType::kInsert:
                    data_[log->new_key_] = log->new_val_;
                    active_txns_[log->txn_id_] = log->lsn_;
                    break;
                case LogRecType::kDelete:
                    data_.erase(log->old_key_);
                    active_txns_[log->txn_id_] = log->lsn_;
                    break;
                case LogRecType::kUpdate:
                    data_[log->new_key_] = log->new_val_;
                    active_txns_[log->txn_id_] = log->lsn_;
                    break;
                case LogRecType::kCommit:
                    active_txns_.erase(log->txn_id_);
                    break;
                case LogRecType::kAbort:
                    UndoTxn(log->prev_lsn_);
                    active_txns_.erase(log->txn_id_);
                    break;
                default:
                    break;
            }
        }
    }

    /**
    * TODO: Student Implement
    */
    void UndoPhase() {
        std::vector<lsn_t> loser_last_lsns;
        loser_last_lsns.reserve(active_txns_.size());
        for (const auto &txn : active_txns_) {
            loser_last_lsns.emplace_back(txn.second);
        }
        for (auto lsn : loser_last_lsns) {
            UndoTxn(lsn);
        }
        active_txns_.clear();
    }

    // used for test only
    void AppendLogRec(LogRecPtr log_rec) { log_recs_.emplace(log_rec->lsn_, log_rec); }

    // used for test only
    inline KvDatabase &GetDatabase() { return data_; }

private:
    void UndoTxn(lsn_t lsn) {
        while (lsn != INVALID_LSN) {
            auto iter = log_recs_.find(lsn);
            if (iter == log_recs_.end()) {
                break;
            }
            auto log = iter->second;
            switch (log->type_) {
                case LogRecType::kInsert:
                    data_.erase(log->new_key_);
                    break;
                case LogRecType::kDelete:
                    data_[log->old_key_] = log->old_val_;
                    break;
                case LogRecType::kUpdate:
                    data_[log->old_key_] = log->old_val_;
                    if (log->new_key_ != log->old_key_) {
                        data_.erase(log->new_key_);
                    }
                    break;
                default:
                    break;
            }
            lsn = log->prev_lsn_;
        }
    }

    std::map<lsn_t, LogRecPtr> log_recs_{};
    lsn_t persist_lsn_{INVALID_LSN};
    ATT active_txns_{};
    KvDatabase data_{};  // all data in database
};

#endif  // MINISQL_RECOVERY_MANAGER_H
