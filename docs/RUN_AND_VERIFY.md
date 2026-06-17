# MiniSQL 运行指南与功能验证

验证日期：2026-06-17  
验证环境：Windows + WSL2 Ubuntu

本文记录本项目从构建、单元测试到 SQL 主程序的完整运行方式，并按模块逐一说明当前验证结果。

## 1. 进入项目

Windows PowerShell 中进入源码目录：

```powershell
cd "F:\database system\miniSQL\minisql-src"
```

推荐在 WSL Ubuntu 中运行：

```bash
cd "/mnt/f/database system/miniSQL/minisql-src"
```

本次实测环境：

```text
Linux DESKTOP-PRS3K3I 6.18.33.1-microsoft-standard-WSL2
cmake 4.2.3
g++ 15.2.0
GNU Make 4.4.1
```

## 2. 构建

首次构建：

```bash
mkdir -p build-wsl
cd build-wsl
cmake ..
make -j2
```

后续增量编译可直接指定目标：

```bash
cmake --build build-wsl --target minisql_test -j2
cmake --build build-wsl --target main -j2
```

说明：构建过程中会出现若干 `unused parameter` 警告，不影响当前测试通过。

## 3. 官方测试运行

运行聚合测试：

```bash
cd "/mnt/f/database system/miniSQL/minisql-src/build-wsl/test"
./minisql_test
```

本次实测结果：

```text
30 tests from 11 test suites ran.
PASSED 30 tests.
```

其中 `DiskManagerTest.FreePageAllocationTest` 耗时约 175 秒，属于大规模页分配测试的正常耗时。

## 4. SQL 主程序运行

编译主程序：

```bash
cd "/mnt/f/database system/miniSQL/minisql-src"
cmake --build build-wsl --target main -j2
```

交互式运行：

```bash
./build-wsl/bin/main
```

每条 SQL 以分号结束。例如：

```sql
create database demo;
use demo;
show databases;
quit;
```

也可以用脚本重定向输入：

```bash
./build-wsl/bin/main < scripts/sql/verify_phase1.sql
./build-wsl/bin/main < scripts/sql/verify_phase2.sql
./build-wsl/bin/main < scripts/sql/verify_execfile_driver.sql
```

## 5. 已验证脚本

### 5.1 基础功能脚本

文件：[verify_phase1.sql](../scripts/sql/verify_phase1.sql)

覆盖内容：

- 删除旧测试库、创建数据库、切换数据库
- 创建包含 `primary key` 和 `unique` 的表
- 查看表和自动索引
- 插入 3 条记录
- 全表查询
- 手动创建索引
- 更新记录
- 使用索引列查询更新结果

实测通过。关键输出包括：

```text
Tables_in_codex_verify_20260617: student
Index: __auto_student_name, __auto_student_id
3 row in set
Index: idx_score
score = 99.5 查询返回 bob
```

### 5.2 持久化恢复脚本

文件：[verify_phase2.sql](../scripts/sql/verify_phase2.sql)

覆盖内容：

- 重新启动主程序后 `use` 上一阶段创建的数据库
- 查看表和索引
- 查询退出前写入的数据
- 删除记录并确认查询为空
- 删除索引、表、数据库

实测通过。关键输出包括：

```text
Database changed
student 表仍存在
idx_score、__auto_student_name、__auto_student_id 仍存在
id = 1 查询返回 alice
score = 99.5 查询返回 bob
删除 id = 1 后查询为空
```

### 5.3 execfile 与错误场景脚本

入口文件：[verify_execfile_driver.sql](../scripts/sql/verify_execfile_driver.sql)  
被执行文件：[verify_execfile_payload.sql](../scripts/sql/verify_execfile_payload.sql)

运行命令：

```bash
./build-wsl/bin/main < scripts/sql/verify_execfile_driver.sql
```

覆盖内容：

- `execfile "scripts/sql/verify_execfile_payload.sql";`
- `show databases`
- 重复主键插入
- 重复 unique 字段插入
- 查询约束失败后表中剩余数据
- `begin`、`commit`、`rollback` 语句识别

实测通过。关键输出包括：

```text
key already exists
Query OK, 0 row affected
select * from account 只返回 id=1, name=tom
Transaction is not enabled in this MiniSQL build.
```

说明：事务 SQL 当前可识别，但实现明确提示未启用，符合本项目当前单用户 MiniSQL 的验收说明。

## 6. 模块逐项验证结果

| 模块 | 要求 | 验证方式 | 结果 |
| --- | --- | --- | --- |
| Disk Manager | Bitmap 页分配、回收、空闲判断、逻辑页分配 | `DiskManagerTest.BitMapPageTest`、`DiskManagerTest.FreePageAllocationTest` | 通过 |
| Buffer Pool Manager | `FetchPage`、`NewPage`、`UnpinPage`、`FlushPage`、脏页写回、pin 管理 | `BufferPoolManagerTest.BinaryDataTest` | 通过 |
| LRU Replacer | victim 选择、pin/unpin、size 维护 | `LRUReplacerTest.SampleTest` | 通过 |
| Record Manager | `Field`、`Row` 序列化，表堆插入、更新、删除、迭代 | `TupleTest.*`、`TableHeapTest.TableHeapSampleTest` | 通过 |
| Index Roots Page | 索引根页记录和查询 | `PageTests.IndexRootsPageTest` | 通过 |
| B+ Tree / Index | 插入、删除、点查、范围迭代、泛型 Key 索引 | `BPlusTreeTests.*` | 通过 |
| Catalog Manager | Catalog 元信息、建表、建索引、重启恢复 | `CatalogTest.*`，SQL 阶段 2 恢复脚本 | 通过 |
| Executor | 顺序扫描、插入、删除、更新、索引维护 | `ExecutorTest.*`，SQL 阶段 1/2 | 通过 |
| SQL Parser / 主程序 | 建库、用库、建表、索引、增删改查、退出 | `verify_phase1.sql`、`verify_phase2.sql` | 通过 |
| execfile | 从 SQL 文件逐条执行命令 | `verify_execfile_driver.sql` | 通过 |
| Concurrency | 共享锁、排他锁、锁升级、死锁检测 | `LockManagerTest.*` | 通过 |
| Recovery | 日志记录和恢复管理器测试范围 | `RecoveryManagerTest.RecoveryTest` | 通过 |

## 7. SQL 功能逐项验证结果

| 功能 | 示例 | 结果 |
| --- | --- | --- |
| 创建数据库 | `create database codex_verify_20260617;` | 通过 |
| 删除数据库 | `drop database codex_verify_20260617;` | 通过 |
| 查看数据库 | `show databases;` | 通过 |
| 切换数据库 | `use codex_verify_20260617;` | 通过 |
| 创建表 | `create table student(...);` | 通过 |
| 删除表 | `drop table student;` | 通过 |
| 查看表 | `show tables;` | 通过 |
| 主键自动索引 | `primary key(id)` 后 `show indexes;` | 通过 |
| unique 自动索引 | `name char(20) unique` 后 `show indexes;` | 通过 |
| 手动创建索引 | `create index idx_score on student(score);` | 通过 |
| 删除索引 | `drop index idx_score;` | 通过 |
| 插入记录 | `insert into student values(...);` | 通过 |
| 全表查询 | `select * from student;` | 通过 |
| 条件查询 | `select * from student where score = 99.5;` | 通过 |
| 更新记录 | `update student set score = 99.5 where id = 2;` | 通过 |
| 删除记录 | `delete from student where id = 1;` | 通过 |
| 重复主键拦截 | 重复插入 `id = 1` | 通过 |
| 重复 unique 拦截 | 重复插入 `name = "tom"` | 通过 |
| 持久化恢复 | 退出后重新启动再查询 | 通过 |
| execfile | `execfile "scripts/sql/verify_execfile_payload.sql";` | 通过 |
| quit | `quit;` | 通过 |
| 事务命令识别 | `begin; commit; rollback;` | 可识别，当前提示未启用 |

## 8. 当前结论

在 WSL Ubuntu 环境下，项目可以正常构建，官方聚合测试 `30/30` 通过；主程序 SQL 验证覆盖了数据库管理、表管理、自动索引、手动索引、插入、查询、更新、删除、持久化恢复、`execfile` 和约束错误处理，均符合当前 MiniSQL 实现范围。
