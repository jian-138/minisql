# LockManager 与 RecoveryManager 原理说明

本文说明本项目中 `LockManager` 和 `RecoveryManager` 的功能、核心数据结构、执行流程和当前验证范围。

## 1. LockManager

相关文件：

- `src/include/concurrency/lock_manager.h`
- `src/concurrency/lock_manager.cpp`
- `src/include/concurrency/txn.h`
- `src/include/concurrency/txn_manager.h`
- `src/concurrency/txn_manager.cpp`
- `test/concurrency/lock_manager_test.cpp`

### 1.1 设计目标

`LockManager` 提供记录级锁管理，支持：

- Shared Lock：共享锁，多个事务可同时持有，用于读。
- Exclusive Lock：排他锁，同一条记录只能由一个事务持有，用于写。
- Lock Upgrade：同一事务把共享锁升级为排他锁。
- Two-Phase Locking：在 `RepeatedRead` 下，事务释放第一个锁后进入 shrinking 阶段，不允许再加锁。
- Waits-for Graph：用等待图描述事务间阻塞关系。
- Deadlock Detection：后台线程周期性检测等待图中的环，选择环中事务 id 最大的事务作为 victim 并 abort。

### 1.2 核心数据结构

`LockRequest`

- `txn_id_`：发起请求的事务 id。
- `lock_mode_`：请求的锁模式，`kShared` 或 `kExclusive`。
- `granted_`：实际已授予的锁模式。`kNone` 表示正在等待。

`LockRequestQueue`

- `req_list_`：某个 `RowId` 上所有锁请求。
- `req_list_iter_map_`：通过事务 id 快速定位该事务在请求队列中的节点。
- `cv_`：阻塞事务等待的条件变量。
- `is_writing_`：当前是否有排他锁持有者。
- `is_upgrading_`：当前是否有事务正在执行 S -> X 升级。
- `sharing_cnt_`：当前已授予共享锁的事务数量。

`lock_table_`

- 类型是 `unordered_map<RowId, LockRequestQueue>`。
- 每条记录对应一个锁请求队列。

`waits_for_`

- 类型是 `unordered_map<txn_id_t, set<txn_id_t>>`。
- 边 `T1 -> T2` 表示事务 `T1` 正在等待 `T2` 释放锁。

### 1.3 Shared Lock 流程

`LockShared(txn, rid)` 的逻辑：

1. 如果事务隔离级别是 `ReadUncommitted`，共享锁请求不合法，事务 abort。
2. 检查事务是否已经 aborted 或进入 shrinking 阶段。
3. 如果事务已经持有该记录的 S/X 锁，直接返回成功。
4. 向该 `RowId` 的请求队列插入共享锁请求。
5. 如果当前有写者或升级者，则阻塞等待。
6. 等待期间把自己到当前锁持有者的依赖加入等待图。
7. 条件满足后授予共享锁，增加 `sharing_cnt_`，并把 `rid` 加入事务的 shared lock set。

阻塞新共享锁的原因：当某事务正在升级为排他锁时，如果继续放入新读者，升级者可能长期等不到所有共享锁释放，造成 starvation。

### 1.4 Exclusive Lock 流程

`LockExclusive(txn, rid)` 的逻辑：

1. 检查事务状态。
2. 如果事务已经持有该记录的排他锁，直接返回成功。
3. 插入排他锁请求。
4. 只要存在其他写者或共享锁持有者，就阻塞等待。
5. 等待期间维护等待图。
6. 条件满足后授予排他锁，设置 `is_writing_ = true`，并把 `rid` 加入事务的 exclusive lock set。

注意：如果事务已经持有共享锁，应调用 `LockUpgrade`，而不是直接调用 `LockExclusive`。

### 1.5 Lock Upgrade 流程

`LockUpgrade(txn, rid)` 的逻辑：

1. 检查事务状态。
2. 如果已有其他事务正在升级，当前事务立即 abort，原因是 `kUpgradeConflict`。
3. 当前事务必须已经持有该记录的共享锁。
4. 设置 `is_upgrading_ = true`。
5. 把当前事务原来的共享锁从共享计数和 shared lock set 中移除。
6. 等待其他共享锁和排他锁全部释放。
7. 授予排他锁，清除升级标记，把 `rid` 加入 exclusive lock set。

同一记录只允许一个升级者，这是为了避免两个读者同时等待对方释放共享锁而无法推进。

### 1.6 Unlock 与 2PL

`Unlock(txn, rid)` 的逻辑：

1. 找到该事务在 `rid` 请求队列中的锁请求。
2. 如果释放共享锁，减少 `sharing_cnt_` 并从事务 shared lock set 移除。
3. 如果释放排他锁，设置 `is_writing_ = false` 并从事务 exclusive lock set 移除。
4. 删除请求队列节点。
5. 如果事务处于 `Growing` 且隔离级别是 `RepeatedRead`，释放锁后进入 `Shrinking`。
6. 从等待图中删除该事务节点，并唤醒等待队列中的其他事务。

因此在 `RepeatedRead` 下，事务释放锁后再申请新锁会触发 `kLockOnShrinking` abort。

### 1.7 死锁检测

后台检测由 `RunCycleDetection()` 执行：

1. 周期性睡眠 `cycle_detection_interval_`。
2. 加锁保护全局 lock table 和 waits-for graph。
3. 清空旧等待图。
4. 遍历每个 `RowId` 的请求队列：
   - 对每个等待中的请求，向所有已授予锁的 holder 建边。
5. 调用 `HasCycle()` 做 DFS。
6. 如果发现环，选择环中事务 id 最大者作为 victim。
7. 把 victim 状态设为 `Aborted`，删除等待图节点，并唤醒所有等待队列。
8. 被唤醒的 victim 在 `CheckAbort()` 中删除自己的锁请求并抛出 `TxnAbortException`。

选择最大事务 id 作为 victim 是测试指定的策略，近似表示选择最年轻事务回滚。

### 1.8 已验证行为

测试文件：`test/concurrency/lock_manager_test.cpp`

已通过：

- Read Uncommitted 下请求共享锁会 abort。
- Repeated Read 下符合 two-phase locking。
- shrinking 阶段不能再加锁或升级。
- 同一记录只允许一个升级者。
- 共享锁升级为排他锁。
- abort 后等待中的升级请求能正确退出。
- 手工等待图环检测。
- 后台死锁检测能 abort victim 并释放锁。

本次验证结果：

```text
10 tests from LockManagerTest passed.
```

## 2. RecoveryManager

相关文件：

- `src/include/recovery/log_rec.h`
- `src/include/recovery/recovery_manager.h`
- `src/include/recovery/log_manager.h`
- `test/recovery/recovery_manager_test.cpp`

### 2.1 设计目标

`RecoveryManager` 是一个用于实验测试的简化恢复模块。它不是完整 WAL/ARIES 实现，而是在内存 key-value 数据库上模拟：

- checkpoint 之后的 redo。
- 已 abort 事务的回滚。
- 崩溃时未结束 loser transaction 的 undo。
- 通过 `prev_lsn_` 串联同一事务的日志链。

### 2.2 LogRec

`LogRec` 表示一条逻辑日志：

- `type_`：日志类型，包括 `Insert`、`Delete`、`Update`、`Begin`、`Commit`、`Abort`。
- `txn_id_`：所属事务。
- `lsn_`：全局递增日志序号。
- `prev_lsn_`：同一事务上一条日志的 LSN。
- `old_key_` / `old_val_`：before-image。
- `new_key_` / `new_val_`：after-image。

创建日志时，`LogRec::prev_lsn_map_` 会记录每个事务最新 LSN，下一条同事务日志把它写入 `prev_lsn_`，从而形成反向链表。

### 2.3 CheckPoint

`CheckPoint` 保存恢复起点：

- `checkpoint_lsn_`：checkpoint LSN，表示该 LSN 及以前的效果已经持久化。
- `active_txns_`：checkpoint 时仍活跃的事务表，记录 `txn_id -> last_lsn`。
- `persist_data_`：checkpoint 时已经持久化的数据快照。

`RecoveryManager::Init()` 用 checkpoint 初始化：

- `persist_lsn_`
- `active_txns_`
- `data_`

### 2.4 Redo Phase

`RedoPhase()` 从日志表中按 LSN 顺序遍历：

- 跳过 `lsn <= persist_lsn_` 的日志。
- `Begin`：把事务加入 active transaction table。
- `Insert`：写入 after-image。
- `Delete`：删除 before-image key。
- `Update`：写入 after-image。
- `Commit`：事务成为 winner，从 active table 删除。
- `Abort`：沿该事务 `prev_lsn_` 执行 undo，然后从 active table 删除。

这一步的作用是重复历史，让内存数据恢复到崩溃前日志描述的状态。

### 2.5 Undo Phase

`UndoPhase()` 处理 redo 后仍在 `active_txns_` 中的事务。这些事务没有 commit/abort 记录，属于 loser transaction。

流程：

1. 复制所有 loser transaction 的 last LSN。
2. 对每个 last LSN 调用 `UndoTxn()`。
3. 清空 active transaction table。

`UndoTxn()` 沿 `prev_lsn_` 反向遍历：

- Undo Insert：删除插入的 key。
- Undo Delete：恢复删除前的 key/value。
- Undo Update：恢复 old value；如果更新改变了 key，还删除 new key。
- Begin/Commit/Abort 等控制日志本身不修改数据。

### 2.6 已验证行为

测试文件：`test/recovery/recovery_manager_test.cpp`

测试场景包括：

- T0 在 checkpoint 前活跃，并在之后 abort。
- T1 在 checkpoint 后 insert 并 commit。
- T2 在 checkpoint 后 insert/update，但崩溃前没有结束。

期望结果：

- Redo 后：所有 checkpoint 后的历史效果可见，abort 的 T0 被回滚。
- Undo 后：未完成的 T2 被回滚，T1 的提交结果保留。

本次验证结果：

```text
1 test from RecoveryManagerTest passed.
```

### 2.7 当前边界

- 该恢复模块使用测试用的内存 key-value 数据，不直接恢复磁盘表页。
- `log_manager.h` 当前是接口占位，完整 WAL 刷盘和 crash recovery 不在本项目主线范围内。
- SQL 层的 `begin/commit/rollback` 当前可识别，但提示事务功能未启用；并发模块通过单元测试验证。
