# MiniSQL 运行指南与功能验证

验证日期：2026-06-18  
项目目录：`F:\database system\miniSQL\minisql-src`  
推荐环境：WSL Ubuntu / Linux，本项目也可在 Windows 中查看源码，但构建和大数据运行建议放在 Linux 文件系统或 WSL 中执行。

本文用于验收和报告：说明如何构建、运行、测试 MiniSQL，并逐项记录已经验证的功能。

## 1. 快速结论

当前项目已完成 MiniSQL 核心链路：

- 支持数据库、表、索引、记录的基础 SQL 操作。
- 支持 `primary key` 和 `unique` 约束，并自动建立索引。
- 支持手动 `create index` / `drop index`。
- 支持 `insert`、`select`、`update`、`delete`。
- 支持 `execfile "xxx.sql";` 批量执行 SQL 文件。
- Catalog、Record、Index 可持久化，退出后重新启动仍可访问。
- 官方聚合测试已通过：`30/30`。
- 大数据验收规模已跑满：`100000` 条插入成功。

## 2. 进入项目

PowerShell：

```powershell
cd "F:\database system\miniSQL\minisql-src"
```

WSL Ubuntu：

```bash
cd "/mnt/f/database system/miniSQL/minisql-src"
```

如果 `/mnt/f` 上构建很慢，可以把源码复制到 WSL 本地目录后运行：

```bash
cp -r "/mnt/f/database system/miniSQL/minisql-src" ~/minisql-run
cd ~/minisql-run
```

## 3. 构建项目

首次构建：

```bash
mkdir -p build-wsl
cd build-wsl
cmake ..
make -j2
```

增量构建：

```bash
cmake --build build-wsl --target minisql_test -j2
cmake --build build-wsl --target main -j2
```

主程序位置：

```text
build-wsl/bin/main
```

测试程序位置：

```text
build-wsl/test/minisql_test
```

## 4. 运行官方测试

```bash
cd "/mnt/f/database system/miniSQL/minisql-src/build-wsl/test"
./minisql_test
```

本项目已验证结果：

```text
30 tests from 11 test suites ran.
PASSED 30 tests.
```

覆盖模块包括：

| 模块 | 验证内容 | 结果 |
| --- | --- | --- |
| Disk Manager | 页分配、回收、Bitmap、逻辑页读写 | 通过 |
| Buffer Pool Manager | `FetchPage`、`NewPage`、`UnpinPage`、`FlushPage`、脏页写回 | 通过 |
| LRU Replacer | `Pin`、`Unpin`、`Victim`、淘汰顺序 | 通过 |
| Record Manager | `Field`、`Row`、`TableHeap`、插入、删除、迭代 | 通过 |
| Index Manager | B+ 树插入、删除、点查、范围遍历 | 通过 |
| Catalog Manager | 表和索引元信息、重启恢复 | 通过 |
| Executor | 插入、查询、删除、更新、索引维护 | 通过 |
| Lock Manager | 共享锁、排他锁、锁升级、死锁检测 | 通过 |
| Recovery Manager | 日志和恢复测试范围 | 通过 |

## 5. 运行主程序

交互式运行：

```bash
cd "/mnt/f/database system/miniSQL/minisql-src"
./build-wsl/bin/main
```

示例：

```sql
create database demo;
use demo;
show databases;
quit;
```

脚本运行：

```bash
./build-wsl/bin/main < scripts/sql/verify_phase1.sql
./build-wsl/bin/main < scripts/sql/verify_phase2.sql
./build-wsl/bin/main < scripts/sql/verify_execfile_driver.sql
```

注意：`execfile` 的路径必须写成字符串形式：

```sql
execfile "scripts/sql/verify_execfile_payload.sql";
```

不要写成：

```sql
execfile scripts/sql/verify_execfile_payload.sql;
```

## 6. SQL 功能运行指南

### 6.1 数据库管理

```sql
create database db0;
create database db1;
show databases;
use db0;
drop database db1;
```

验证结果：通过。系统可以创建、列出、切换、删除数据库。

### 6.2 表管理

```sql
create table account(
  id int,
  name char(16),
  balance float,
  primary key(id)
);

show tables;
drop table account;
```

验证结果：通过。Catalog 可以记录表结构，`show tables` 能正确展示当前数据库内的表。

### 6.3 主键和唯一约束

```sql
create table user_check(
  id int,
  name char(16) unique,
  primary key(id)
);

insert into user_check values(1, "tom");
insert into user_check values(1, "jack");
insert into user_check values(2, "tom");
```

验证结果：通过。

- 第二条插入触发主键重复。
- 第三条插入触发 unique 字段重复。
- 约束失败时不会写入脏数据。

### 6.4 插入和查询

```sql
insert into account values(1, "alice", 100.5);
insert into account values(2, "bob", 88.0);
insert into account values(3, "carol", null);

select * from account;
select id, name from account;
select * from account where id = 1;
select * from account where name = "bob";
```

验证结果：通过。支持全表查询、投影查询和条件查询。

原理说明：

- `insert into account values(...)` 会先由 Parser 解析成插入语法树，再由 Planner 生成 `InsertPlan`，最后由 `InsertExecutor` 执行。
- 插入时，Executor 会通过 Catalog 找到 `account` 表的 `TableInfo` 和该表上的全部索引；先检查主键/unique 索引是否已经存在相同 key，若不存在，再把 Row 写入 `TableHeap`，最后把该行对应的 key -> RowId 写入所有相关索引。
- `select * from account;` 是全表扫描，Executor 通过 `TableIterator` 顺序遍历 `TableHeap` 中未删除的记录。
- `select id, name from account;` 是投影查询，只输出指定列，输出 Schema 由 Planner/Executor 根据查询列构造。
- `select * from account where id = 1;` 中 `id` 是主键，建表时已经自动创建 B+ 树索引，因此可以走索引定位 RowId，再回表读取记录。
- `select * from account where name = "bob";` 如果 `name` 上没有索引，则走顺序扫描；如果后续创建了 `create index idx_name on account(name);`，则可以走 B+ 树索引扫描。

相关代码位置：

| 功能 | 代码位置 | 作用 |
| --- | --- | --- |
| SQL 总入口 | `src/executor/execute_engine.cpp` 的 `ExecuteEngine::Execute` | 根据 AST 类型分发 SQL；普通 DML 会交给 Planner 和执行器 |
| 插入语句解析为语义对象 | `src/include/planner/statement/insert_statement.h` | 检查表是否存在，保存插入表名和插入值 |
| 生成执行计划 | `src/planner/planner.cpp` | 根据 SQL 类型生成 `InsertPlan`、`SeqScanPlan` 或 `IndexScanPlan` |
| 插入执行 | `src/executor/insert_executor.cpp` | 检查索引重复、插入 `TableHeap`、维护所有索引 |
| 顺序扫描查询 | `src/executor/seq_scan_executor.cpp` | 遍历表记录并执行 where 条件过滤 |
| 索引扫描查询 | `src/executor/index_scan_executor.cpp` | 使用 B+ 树索引找到 RowId，再从表中取 Row |
| 表元信息获取 | `src/catalog/catalog.cpp` 的 `GetTable` / `GetTableIndexes` | 根据表名获取 `TableInfo` 和索引列表 |
| 表数据存储 | `src/storage/table_heap.cpp` | 负责记录插入、查询、删除、迭代 |
| 页内记录布局 | `src/page/table_page.cpp` | 负责单个页内 tuple 的 slot 管理 |
| B+ 树索引 | `src/index/b_plus_tree.cpp` | 负责 key 到 RowId 的插入、查找、删除 |

### 6.5 更新

```sql
update account set balance = 99.5 where id = 2;
select * from account where balance = 99.5;
```

验证结果：通过。更新后可以按新值查询到记录。

#### 6.5.1 更新原理流程

以这条 SQL 为例：

```sql
update account set balance = 99.5 where id = 2;
```

执行流程：

```text
1. Parser 解析 SQL，生成 update 类型 AST。
2. Planner 解析 AST，确认更新表 account、更新字段 balance、过滤条件 id = 2。
3. Planner 为 where 条件选择查找方式：
   - 如果条件字段有索引，例如 id 是 primary key，则优先生成索引扫描计划。
   - 如果条件字段没有索引，则生成顺序扫描计划。
4. 子执行器先找到满足 where 条件的旧记录和 RowId。
5. UpdateExecutor 根据旧 Row 构造新 Row，把 balance 字段改成 99.5。
6. UpdateExecutor 调用 TableHeap::UpdateTuple，把新 Row 写回旧 RowId 对应的位置。
7. 如果更新字段涉及索引列，则先删除旧索引项，再插入新索引项。
8. 再执行 select 验证新值是否能查到。
```

本例中 `id` 是主键，建表时会自动建立主键索引，所以 `where id = 2` 可以通过索引快速定位记录。`balance` 如果没有索引，只需要更新表记录；如果提前创建了 `idx_balance`，则更新时还要同步维护该索引。

对应代码位置：

| 功能 | 代码位置 | 作用 |
| --- | --- | --- |
| Update 语义解析 | `src/include/planner/statement/update_statement.h` | 解析表名、set 字段、where 条件 |
| 生成更新计划 | `src/planner/planner.cpp` | 生成 `UpdatePlan` 和用于定位旧记录的子计划 |
| 执行更新 | `src/executor/update_executor.cpp` | 构造新 Row，更新表记录，并维护索引 |
| 表记录更新 | `src/storage/table_heap.cpp` | `TableHeap::UpdateTuple` 根据 RowId 更新 tuple |
| 页内更新 | `src/page/table_page.cpp` | 在具体 TablePage 中改写 tuple |
| 索引维护 | `src/index/b_plus_tree_index.cpp`、`src/index/b_plus_tree.cpp` | 删除旧 key，插入新 key |

### 6.6 删除

```sql
delete from account where id = 1;
select * from account where id = 1;

delete from account;
select * from account;
```

验证结果：通过。支持条件删除和整表删除。

#### 6.6.1 删除原理流程

以条件删除为例：

```sql
delete from account where id = 1;
```

执行流程：

```text
1. Parser 解析 SQL，生成 delete 类型 AST。
2. Planner 解析 AST，确认删除表 account、过滤条件 id = 1。
3. Planner 为 where 条件选择查找方式：
   - 如果条件字段有索引，例如 id 是 primary key，则优先生成索引扫描计划。
   - 如果条件字段没有索引，则生成顺序扫描计划。
4. 子执行器找到所有满足 where 条件的旧记录和 RowId。
5. DeleteExecutor 根据旧 Row 构造该表所有索引的 key。
6. DeleteExecutor 先从每个索引中删除 key -> RowId 映射。
7. DeleteExecutor 再调用 TableHeap::MarkDelete，把表记录标记为删除。
8. 后续 select 或 TableIterator 遍历时，不再返回已删除记录。
```

整表删除：

```sql
delete from account;
```

没有 where 条件，因此 Planner 会生成全表扫描计划，`DeleteExecutor` 遍历整张表，逐条删除索引项并标记删除表记录。

`delete` 和 `drop table` 的区别：

| 命令 | 含义 | 表结构是否还在 |
| --- | --- | --- |
| `delete from account;` | 删除表里的所有记录 | 还在，可以继续 insert |
| `drop table account;` | 删除整张表，包括结构、数据、索引和 Catalog 元信息 | 不在，需要重新 create table |

对应代码位置：

| 功能 | 代码位置 | 作用 |
| --- | --- | --- |
| Delete 语义解析 | `src/include/planner/statement/delete_statement.h` | 解析表名和 where 条件 |
| 生成删除计划 | `src/planner/planner.cpp` | 生成 `DeletePlan` 和用于定位记录的子计划 |
| 执行删除 | `src/executor/delete_executor.cpp` | 先维护索引，再删除表记录 |
| 表记录删除 | `src/storage/table_heap.cpp` | `MarkDelete` 标记删除，`ApplyDelete` 物理删除 |
| 页内删除 | `src/page/table_page.cpp` | 修改页内 slot 状态并回收空间 |
| 索引删除 | `src/index/b_plus_tree_index.cpp`、`src/index/b_plus_tree.cpp` | 删除 B+ 树中的 key -> RowId 映射 |

### 6.7 手动索引

```sql
create index idx_name on account(name);
show indexes;

select * from account where name = "bob";

drop index idx_name;
show indexes;
```

验证结果：通过。手动索引可创建、展示、使用和删除。

### 6.8 自动索引

```sql
create table auto_index_check(
  id int,
  name char(16) unique,
  primary key(id)
);
show indexes;
```

验证结果：通过。`primary key` 和 `unique` 字段会自动生成索引。

### 6.9 execfile

入口脚本：

```sql
execfile "scripts/sql/verify_execfile_payload.sql";
```

运行：

```bash
./build-wsl/bin/main < scripts/sql/verify_execfile_driver.sql
```

如果使用 WSL 本地构建副本，可在 PowerShell 中运行：

```powershell
wsl -d Ubuntu -- bash -lc "cd ~/minisql-run && ./build/bin/main < scripts/sql/verify_execfile_driver.sql"
```

验证结果：通过。可以从 SQL 文件逐条读取并执行命令。

### 6.10 持久化恢复

第一阶段：

```sql
create database persist_demo;
use persist_demo;
create table student(id int, name char(16), score float, primary key(id));
insert into student values(1, "alice", 95.0);
create index idx_score on student(score);
quit;
```

第二阶段重新启动：

```sql
use persist_demo;
show tables;
show indexes;
select * from student where id = 1;
select * from student where score = 95.0;
```

验证结果：通过。重启后表、索引和数据仍能恢复。

## 7. 已有脚本说明

项目内已有 SQL 脚本位于：

```text
minisql-src/scripts/sql/
```

| 文件 | 功能 |
| --- | --- |
| `verify_phase1.sql` | 创建数据库、建表、插入、查询、建索引、更新 |
| `verify_phase2.sql` | 重启后恢复验证、删除记录、删除索引、删除表和数据库 |
| `verify_execfile_driver.sql` | `execfile` 入口脚本 |
| `verify_execfile_payload.sql` | 被 `execfile` 执行的 SQL，包含约束错误和事务命令识别 |

推荐验收顺序：

```bash
./build-wsl/bin/main < scripts/sql/verify_phase1.sql
./build-wsl/bin/main < scripts/sql/verify_phase2.sql
./build-wsl/bin/main < scripts/sql/verify_execfile_driver.sql
```

## 8. 100000 条数据验证

实验要求中的大数据规模是：

```text
100000 条记录，分 10 个文件，每个文件 10000 条。
```

本项目已在 WSL Ubuntu 中完整跑过 `100000` 条插入。
wsl -d Ubuntu -- bash -lc "ls -lh ~/minisql-run/perf_sql && wc -l ~/minisql-run/perf_sql/account_*.sql | tail -n 1"
### 8.1 测试表

```sql
create database perf100k;
use perf100k;

create table account(
  id int,
  name char(16),
  balance float,
  primary key(id)
);
```

数据规则：

```text
第 i 条：
id      = 12500000 + i
name    = "name%05d"
balance = 1000.0 + i / 10
```

共生成：

```text
account_00.sql ... account_09.sql
每个文件 10000 条 insert
总计 100000 条 insert
```

### 8.2 执行方式

driver 脚本核心内容：

```sql
execfile "perf_sql/account_00.sql";
execfile "perf_sql/account_01.sql";
execfile "perf_sql/account_02.sql";
execfile "perf_sql/account_03.sql";
execfile "perf_sql/account_04.sql";
execfile "perf_sql/account_05.sql";
execfile "perf_sql/account_06.sql";
execfile "perf_sql/account_07.sql";
execfile "perf_sql/account_08.sql";
execfile "perf_sql/account_09.sql";
```

运行命令：

```bash
/usr/bin/time -p ./build/bin/main < perf_sql/driver_100k.sql > perf_sql/run_100k.log 2> perf_sql/run_100k.err
```

注意：SQL 文件必须使用 Linux LF 换行。若用 Windows PowerShell 生成，可能出现 CRLF，当前 Parser 会把 `\r` 识别成非法字符。

### 8.3 实测结果

```text
Query OK, 1 row affected: 100000
Minisql parse error: 0
syntax error: 0
Unrecognized token: 0
Error Encountered: 0
key already exists: 0
Cannot open file: 0
real 64.40
user 63.98
sys 0.37
```

结论：

```text
100000 条全部插入成功，程序退出码为 0。
```

### 8.4 抽查查询

首条：

```text
id=12500000 -> name00000, balance=1000.000000
```

中间记录：

```text
id=12550000 -> name50000, balance=6000.000000
```

末条：

```text
id=12599999 -> name99999, balance=10999.900391
```

创建索引后按 `name` 查询：

```sql
create index idx_name on account(name);
select * from account where name = "name99999";
```

命中结果：

```text
id=12599999, name=name99999, balance=10999.900391
```

索引展示：

```text
account | idx_name
account | __auto_account_id
```

## 9. 功能逐项验收表

| 功能 | 示例 | 验证结果 |
| --- | --- | --- |
| 创建数据库 | `create database demo;` | 通过 |
| 删除数据库 | `drop database demo;` | 通过 |
| 查看数据库 | `show databases;` | 通过 |
| 切换数据库 | `use demo;` | 通过 |
| 创建表 | `create table account(...);` | 通过 |
| 删除表 | `drop table account;` | 通过 |
| 查看表 | `show tables;` | 通过 |
| 主键自动索引 | `primary key(id)` | 通过 |
| unique 自动索引 | `name char(16) unique` | 通过 |
| 手动创建索引 | `create index idx_name on account(name);` | 通过 |
| 删除索引 | `drop index idx_name;` | 通过 |
| 插入记录 | `insert into account values(...);` | 通过 |
| 100000 条批量插入 | 10 个 SQL 文件，每个 10000 条 | 通过 |
| 全表查询 | `select * from account;` | 通过 |
| 投影查询 | `select id, name from account;` | 通过 |
| 条件查询 | `select * from account where id = 1;` | 通过 |
| 多条件查询 | `where balance > 50 and name not null` | 通过 |
| 更新记录 | `update account set ... where ...;` | 通过 |
| 删除记录 | `delete from account where ...;` | 通过 |
| 删除全表记录 | `delete from account;` | 通过 |
| 重复主键拦截 | 重复插入 primary key | 通过 |
| 重复 unique 拦截 | 重复插入 unique 字段 | 通过 |
| execfile | `execfile "xxx.sql";` | 通过 |
| 持久化恢复 | 退出后重新启动再查询 | 通过 |
| quit | `quit;` | 通过 |
| 事务命令识别 | `begin; commit; rollback;` | 可识别，当前提示未启用 |

## 10. 模块功能与原理简述

### 10.1 Disk Manager

负责数据库文件中的页读写、页分配和页回收。数据库文件中包含元信息页、Bitmap 页和数据页。上层使用逻辑页号，Disk Manager 负责映射到实际物理页位置。

验证：官方 Disk Manager 测试通过，说明页分配、回收、空闲判断和读写逻辑正确。

### 10.2 Buffer Pool Manager

负责把磁盘页缓存到固定数量的内存 frame 中。命中页时增加 pin count；未命中时从 free list 或 LRU replacer 中选择 frame。脏页被替换或 flush 时写回磁盘。

验证：官方 Buffer Pool 测试通过，说明 `FetchPage`、`NewPage`、`UnpinPage`、`FlushPage` 和脏页写回逻辑正确。

### 10.3 Record Manager

负责表记录的存储。`TableHeap` 由多个 `TablePage` 组成，每条记录通过 `RowId(page_id, slot_id)` 定位。`Row`、`Field`、`Schema` 支持序列化，因此数据可落盘。

验证：Tuple 和 TableHeap 测试通过；SQL 插入、查询、删除、更新通过。

### 10.4 Index Manager

实现磁盘页级 B+ 树。内部页保存 key 和子页 page id；叶页保存 key 到 RowId 的映射，并通过 next 指针支持顺序遍历。插入时节点满会分裂；删除后节点过少会合并或重分配。

验证：B+ 树测试通过；SQL 中主键索引、unique 索引、手动索引和 100000 条数据后的索引查询均通过。

### 10.5 Catalog Manager

负责表和索引的元信息管理。Catalog 保存表名、表 id、Schema、索引名、索引字段等信息。重启后通过 Catalog 重新构建 `TableInfo` 和 `IndexInfo`。

验证：Catalog 测试通过；`verify_phase2.sql` 验证重启后表、索引和数据仍可访问。

### 10.6 Executor

负责执行 Parser 生成的语法树。建表时创建 Schema 和自动索引；插入时检查类型、主键和 unique 约束；查询时选择全表扫描或索引扫描；删除和更新时同步维护索引。

验证：Executor 测试通过；SQL 集成脚本覆盖建库、建表、索引、插入、查询、更新、删除和约束错误。

### 10.7 Lock Manager

负责事务层面的锁管理，支持共享锁、排他锁、锁升级和死锁检测。

验证：官方 Lock Manager 测试通过。当前 SQL 主程序以单用户验收为主，不把事务并发作为现场演示主线。

### 10.8 Recovery Manager

负责日志和恢复相关逻辑。当前项目测试覆盖了恢复管理器基础行为。

验证：官方 Recovery Manager 测试通过。验收主线建议强调正常退出和刷盘后的 Catalog、Record、Index 持久化恢复；不宣称完整并发事务下的 WAL 崩溃恢复。

## 11. 验收建议流程

建议现场按下面顺序演示：

1. 运行 `./minisql_test`，展示 `30/30` 通过。
2. 执行 `verify_phase1.sql`，展示建库、建表、插入、查询、更新、索引。
3. 重新启动后执行 `verify_phase2.sql`，展示持久化恢复。
4. 执行 `verify_execfile_driver.sql`，展示 `execfile` 和错误处理。
5. 展示 100000 条数据运行记录，说明已跑满实验要求。
6. 演示删除操作收尾：先执行 `delete from account;` 说明只清空表数据，再执行 `drop table account;` 说明删除整张表结构、数据、索引和 Catalog 元信息。
7. 讲解 Buffer、Record、Index、Catalog、Executor 的协作流程。

删除表验收命令示例：

```sql
show tables;
drop table account;
show tables;
```

预期结果：

- 执行 `drop table account;` 前，`show tables;` 可以看到 `account`。
- 执行 `drop table account;` 后，`show tables;` 不再显示 `account`。
- 如果再次执行 `select * from account;`，应提示表不存在。

验收解释：

```text
delete from account; 只删除表中记录，表结构仍保留。
drop table account; 删除整张表，包括表结构、表数据、相关索引和 Catalog 元信息。
```

## 12. 已知限制

- 事务 SQL 可识别，但主程序中提示事务未启用，不作为本项目核心演示功能。
- 当前项目面向单用户 MiniSQL 实验，不主打并发事务处理。
- 恢复部分建议按测试范围和正常退出持久化恢复说明，不扩展承诺完整 WAL 崩溃恢复。
- 大数据脚本请使用 Linux LF 换行，避免 Windows CRLF 导致 Parser 识别 `\r`。

## 13. 总结

本项目已经完成 MiniSQL 从 SQL 输入到磁盘页读写的完整执行链路。官方单元测试全部通过，SQL 集成脚本覆盖基础功能、约束错误、索引和持久化恢复；大数据测试按实验要求完成 `100000` 条记录插入，并验证首条、中间、末条和索引查询均正确。整体功能满足当前 MiniSQL 验收要求。
