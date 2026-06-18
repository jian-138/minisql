# MiniSQL 模块详细要求

本文档整理 MiniSQL 实验项目的总体目标、系统架构、开发环境、各模块实现要求、测试验收要求和可选 Bonus。用途是作为后续编码、测试、报告撰写和验收准备的统一检查清单。

配套阅读：`MiniSQL验收与报告细化方案.md` 侧重验收演示、报告写法、模块讲解话术和常见问答。

## 资料来源

- 本地资料：
  - `minisql 参考资料/#0 PROJECT MINISQL OVERVIEW.pdf`
  - `minisql 参考资料/#1 DISK AND BUFFER POOL MANAGER.pdf`
  - `minisql 参考资料/#2 RECORD MANAGER.pdf`
  - `minisql 参考资料/#3 INDEX MANAGER.pdf`
  - `minisql 参考资料/#4 CATALOG MANAGER.pdf`
  - `minisql 参考资料/#5 SQL EXECUTOR.pdf`
  - `minisql 参考资料/#6 MiniSQL项目框架.pdf`
  - `MiniSQL 实验指导书.doc`
  - `MiniSQL设计说明书样例.pdf`
  - `IndexManager报告样例.pdf`
- 在线参考：
  - [MiniSQL 项目概览](https://geekdaxue.co/read/yingchengjun%40minisql/vyufyi)
  - [MiniSQL 项目框架](https://geekdaxue.co/read/yingchengjun%40pcp6qx/kue938)
  - [MiniSQL Q&A / BugFix](https://geekdaxue.co/read/MiniSQL/QA-bugfix)

## 1. 实验总体要求

### 1.1 实验目标

MiniSQL 是一个精简型单用户 SQL 引擎。项目要求通过字符界面输入 SQL 语句，完成基本的数据库、表、索引、记录操作，并能通过索引提升查询性能。

核心目标包括：

- 设计并实现一个可运行的单用户 MiniSQL 系统。
- 支持基本 SQL 命令的解析、执行和结果输出。
- 支持表数据的持久化存储。
- 支持 B+ 树索引，并在查询、插入、删除中维护索引一致性。
- 通过模块化实现理解数据库系统底层组件，包括 Disk、Buffer、Record、Index、Catalog、Executor。

### 1.2 数据类型要求

必须支持以下三种基本数据类型：

- `char(n)`：定长或按框架约定存储的字符串类型，需要检查 `n` 的合法性。
- `integer` / `int`：整型。
- `float`：浮点型。

需要关注：

- `char(n)` 的 `n` 应为合法正整数。
- 插入数据时，字段类型必须与表定义匹配。
- `null` 的序列化、比较、查询语义需要明确处理。
- `float` 存储可能存在精度问题，可作为 Bonus 优化点。

### 1.3 表定义要求

- 一个表最多支持 32 个属性。
- 属性可以声明为 `unique`。
- 支持单属性主键定义。
- 主键字段应视为唯一且不可重复。
- 建表时需要进行基本语义检查：
  - 表名不能重复。
  - 字段名不能重复。
  - 主键字段必须存在。
  - `char(n)` 参数必须合法。
  - 字段数量不能超过上限。

### 1.4 索引定义要求

- 主键字段应自动建立 B+ 树索引。
- 声明为 `unique` 的字段也需要建立 B+ 树索引。
- 支持用户通过 SQL 显式创建和删除索引。
- 索引必须与表数据保持一致：
  - 插入记录时同步插入对应索引项。
  - 删除记录时同步删除对应索引项。
  - 建索引时需要扫描已有表数据并构建索引。
  - 删除索引时需要删除 Catalog 中的索引元信息和索引数据结构。

### 1.5 数据操作要求

必须支持：

- 单条记录插入。
- 单条或多条记录删除。
- 查询条件支持 `and`、`or` 连接。
- 查询条件支持等值查询和区间查询。
- 查询可使用索引优化，也必须支持无索引时全表扫描。

应重点处理：

- 主键重复。
- unique 字段重复。
- 查询不存在字段。
- 删除不存在记录。
- 条件表达式中的类型不匹配。
- 空值判断，如 `is null`、`not null`。

### 1.6 工程要求

- 使用 Git 管理源码。
- 提交历史和提交信息应清晰。
- 不修改框架提供的公共类和公共接口签名。
- 可以添加私有成员、辅助函数和局部工具类。
- 代码风格应统一，避免无关重构。
- 不要将代码发布到公共仓库。

## 2. 系统架构

### 2.1 总体调用链

MiniSQL 的主调用链如下：

```text
用户输入 SQL
  -> SQL Parser 解析并生成语法树
  -> Executor 解释语法树并生成执行行为
  -> Catalog Manager 获取表/索引元信息
  -> Record Manager 管理表记录
  -> Index Manager 管理索引
  -> Buffer Pool Manager 管理内存页
  -> Disk Manager 管理磁盘页
```

### 2.2 数据库实例

- 每个 `CREATE DATABASE` 创建一个数据库实例。
- 每个数据库实例对应一个 `DBStorageEngine`。
- `USE database_name` 用于切换当前数据库。
- 参考资料建议初期可先跑通单实例，再完善多数据库实例支持。

### 2.3 存储模型

- 实验采用共享表空间设计。
- 记录数据、索引数据和 Catalog 元数据共用同一个数据库文件。
- Disk Manager 负责页分配、回收、读写。
- Buffer Pool Manager 对上层屏蔽磁盘页是否已在内存中。

## 3. 开发与构建环境

### 3.1 推荐环境

Windows 主机推荐使用 WSL Ubuntu 开发。

基础依赖：

- `gcc` / `g++`：8.0+
- `cmake`：3.20+
- `gdb`：7.0+，可选
- `flex` / `bison`：一般不需要，除非修改 SQL 语法

安装示例：

```bash
sudo apt-get update
sudo apt install gcc g++ cmake gdb
```

### 3.2 构建命令

```bash
mkdir build
cd build
cmake ..
make -j
```

Debug 模式适合开发、断言和单元测试：

```bash
cmake -DCMAKE_BUILD_TYPE=Debug ..
make -j
```

Release 模式适合最终性能测试：

```bash
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j
```

### 3.3 测试入口

构建后，测试程序通常位于：

```text
build/test/minisql_test
```

可以运行全量测试：

```bash
./test/minisql_test
```

也可以构建并运行单个测试目标，例如：

```bash
make lru_replacer_test
./test/lru_replacer_test
```

## 4. 模块详细要求

## 4.1 Disk Manager

### 模块职责

Disk Manager 位于系统最底层，负责数据库文件中的数据页分配、回收、读取和写入。

数据库文件中包含：

- Disk Meta Page：记录分区信息。
- Bitmap Page：记录某个分区内数据页分配情况。
- Data Page：真正存放记录、索引或 Catalog 数据的页。

### 关键设计要求

- 页大小默认为 `PAGE_SIZE`，通常为 4KB。
- Bitmap Page 中每个 bit 表示一个数据页是否已分配。
- 逻辑页号与物理页号不完全相同，需要通过映射转换。
- Disk Meta Page 记录 extent 数量及每个 extent 的页分配统计。
- 上层 Buffer Pool Manager 使用逻辑页号，不应感知物理布局。

### 必做接口

`BitmapPage`：

- `BitmapPage::AllocatePage(&page_offset)`：分配一个空闲页，返回该页在当前 Bitmap 管辖范围内的 offset。
- `BitmapPage::DeAllocatePage(page_offset)`：回收已分配页。
- `BitmapPage::IsPageFree(page_offset)`：判断指定页是否空闲。

`DiskManager`：

- `DiskManager::AllocatePage()`：分配一个空闲磁盘页并返回逻辑页号。
- `DiskManager::DeAllocatePage(logical_page_id)`：释放指定逻辑页号对应的数据页。
- `DiskManager::IsPageFree(logical_page_id)`：判断指定逻辑页号对应页是否空闲。
- `DiskManager::MapPageId(logical_page_id)`：可按需要实现，用于将逻辑页号映射到物理页号。

### 相关代码与测试

- 代码：
  - `src/include/page/bitmap_page.h`
  - `src/page/bitmap_page.cpp`
  - `src/include/storage/disk_manager.h`
  - `src/storage/disk_manager.cpp`
- 测试：
  - `test/storage/disk_manager_test.cpp`

### Bonus

- 可优化页分配策略。
- 可增加更强的数据页一致性检查。

## 4.2 Buffer Pool Manager

### 模块职责

Buffer Pool Manager 管理内存缓冲池，负责在内存页与磁盘页之间移动数据。

主要职责：

- 根据 page id 获取页。
- 缓冲池未命中时从磁盘读取页。
- 缓冲池满时通过替换算法选择可淘汰页。
- 维护页的 dirty 状态和 pin 计数。
- 将脏页 flush 到磁盘。

### 关键设计要求

- `Page` 只是内存容器，不永久绑定某个磁盘页。
- `Page::page_id_` 记录当前装载的逻辑页号。
- `Page::pin_count_` 大于 0 时，该页不能被 replacer 淘汰。
- 脏页在被复用前必须写回磁盘。
- `FetchPage` 如果无空闲页且没有可替换页，应返回 `nullptr`。
- `FlushPage` 即使页面被 pin，也应能写回磁盘。

### 必做接口

`LRUReplacer`：

- `LRUReplacer::Victim(*frame_id)`：选择最近最少使用且可替换的 frame。
- `LRUReplacer::Pin(frame_id)`：将 frame 从可替换集合中移除。
- `LRUReplacer::Unpin(frame_id)`：将 pin count 归零的 frame 放入可替换集合。
- `LRUReplacer::Size()`：返回当前可替换 frame 数量。

`BufferPoolManager`：

- `BufferPoolManager::FetchPage(page_id)`：获取指定页，不在内存中则从磁盘读取。
- `BufferPoolManager::NewPage(&page_id)`：分配新页，并返回新逻辑页号。
- `BufferPoolManager::UnpinPage(page_id, is_dirty)`：减少页 pin 计数，并根据参数设置 dirty。
- `BufferPoolManager::FlushPage(page_id)`：将指定页写回磁盘。
- `BufferPoolManager::DeletePage(page_id)`：删除指定页。
- `BufferPoolManager::FlushAllPages()`：写回所有页。

### 相关代码与测试

- 代码：
  - `src/include/buffer/lru_replacer.h`
  - `src/buffer/lru_replacer.cpp`
  - `src/include/buffer/buffer_pool_manager.h`
  - `src/buffer/buffer_pool_manager.cpp`
- 测试：
  - `test/buffer/lru_replacer_test.cpp`
  - `test/buffer/buffer_pool_manager_test.cpp`

### Bonus

- 实现除 LRU 外的替换算法，例如 Clock Replacer。

## 4.3 Record Manager

### 模块职责

Record Manager 负责表记录管理。记录以堆表 `TableHeap` 形式组织，支持插入、删除、更新、查找和迭代。

核心概念：

- `Column`：字段定义，包括字段名、类型、是否 unique 等。
- `Schema`：表或索引的结构，由多个 Column 构成。
- `Field`：一条记录中某个字段的值。
- `Row`：一条记录或索引键，由多个 Field 构成。
- `RowId`：记录位置标识，通常包含 page id 和 slot id。

### 关键设计要求

- `Row`、`Column`、`Schema` 需要支持序列化和反序列化。
- 序列化时应写入必要元数据和魔数，用于反序列化校验。
- `Row` 序列化需要处理 null field，可使用 Null Bitmap。
- `TableHeap` 由多个 `TablePage` 链接组成。
- 支持变长记录。
- 不要求单条记录跨页存储。
- 删除分为逻辑删除和物理删除。
- 迭代器应跳过已删除记录。

### 必做接口

序列化相关：

- `Row::SerializeTo(*buf, *schema)`
- `Row::DeserializeFrom(*buf, *schema)`
- `Row::GetSerializedSize()`
- `Column::SerializeTo(*buf)`
- `Column::DeserializeFrom(*buf, *&column, *heap)`
- `Column::GetSerializedSize()`
- `Schema::SerializeTo(*buf)`
- `Schema::DeserializeFrom(*buf, *&schema, *heap)`
- `Schema::GetSerializedSize()`

堆表相关：

- `TableHeap::InsertTuple(&row, *schema)`：插入记录并回填 `RowId`。
- `TableHeap::UpdateTuple(&new_row, *old_row, *schema)`：更新记录，并将旧记录复制到 `old_row`。
- `TableHeap::ApplyDelete(&rid)`：物理删除指定记录。
- `TableHeap::GetTuple(*row, *schema)`：获取指定 `RowId` 的记录。
- `TableHeap::GetFirstTupleRid(*first_rid)`：获取第一条记录的 `RowId`。
- `TableHeap::GetNextTupleRid(&cur_rid, *next_rid)`：获取下一条记录的 `RowId`。
- `TableHeap::Begin()`：获取首迭代器。
- `TableHeap::End()`：获取尾迭代器。

迭代器相关：

- `TableIterator::operator++()`：前置自增，移动到下一条记录。
- `TableIterator::operator++(int)`：后置自增，移动到下一条记录。

### 相关代码与测试

- 代码：
  - `src/include/record/row.h`
  - `src/record/row.cpp`
  - `src/include/record/schema.h`
  - `src/record/schema.cpp`
  - `src/include/record/column.h`
  - `src/record/column.cpp`
  - `src/include/storage/table_heap.h`
  - `src/storage/table_heap.cpp`
  - `src/include/storage/table_iterator.h`
  - `src/storage/table_iterator.cpp`
- 测试：
  - `test/record/tuple_test.cpp`
  - `test/storage/table_heap_test.cpp`

### Bonus

- 修正或优化 `float` 类型持久化精度。
- 优化 `TableHeap` 和 `TablePage` 的元信息布局，提高插入、查找、删除效率。
- 使用 `MemHeap` 统一管理反序列化对象内存，降低泄漏风险。

## 4.4 Index Manager

### 模块职责

Index Manager 负责索引创建、删除、查找、范围扫描、键值插入和键值删除。本实验主要实现基于磁盘页的 B+ 树索引。

### 关键设计要求

- B+ 树每个节点对应一个数据页。
- 节点大小应与缓冲池页大小一致。
- B+ 树阶数由页大小、键大小和值大小计算。
- 内部节点不存实际记录，只存 key 和 child page id。
- 叶节点存 key 和 `RowId`。
- 内部节点第一个 key 可设为 invalid，用于适配 `m` 个 key-value pair 表示 `m + 1` 个指针的框架设计。
- 插入导致节点溢出时需要 split。
- 删除导致节点低于半满时需要 merge 或 redistribute。
- 根节点变化时必须持久化 root page id。
- 所有从 Buffer Pool fetch 的页在使用后必须 unpin。

### 必做内容

页类型：

- `BPlusTreePage`：内部页和叶页的公共父类，维护页类型、size、max size、parent page id、page id 等通用信息。
- `BPlusTreeInternalPage`：内部节点页，存储 key 和 child page id。
- `BPlusTreeLeafPage`：叶节点页，存储 key 和 `RowId`，并维护叶节点链表指针。

B+ 树操作：

- 初始化空树。
- 查找指定 key。
- 插入 key-value。
- 删除 key。
- 处理叶页和内部页 split。
- 处理节点 merge。
- 处理节点 redistribute。
- 更新父节点分隔 key。
- 更新并持久化 root page id。
- 提供 `Begin()` 和 `End()` 获取索引迭代器。

迭代器：

- 支持从最小 key 开始顺序遍历。
- 支持从指定 key 开始范围遍历。
- 支持到达尾后等于 `End()`。

### 相关代码与测试

- 代码：
  - `src/include/storage/page/b_plus_tree_page.h`
  - `src/page/b_plus_tree_page.cpp`
  - `src/include/storage/page/b_plus_tree_internal_page.h`
  - `src/storage/page/b_plus_tree_internal_page.cpp`
  - `src/include/storage/page/b_plus_tree_leaf_page.h`
  - `src/storage/page/b_plus_tree_leaf_page.cpp`
  - `src/include/storage/index/b_plus_tree.h`
  - `src/storage/index/b_plus_tree.cpp`
  - `src/include/storage/index/index_iterator.h`
  - `src/storage/index/index_iterator.cpp`
- 测试：
  - `test/index/b_plus_tree_test.cpp`
  - `test/index/b_plus_tree_index_test.cpp`
  - `test/index/index_iterator_test.cpp`

### Bonus

- 实现除 B+ 树外的索引类型，例如 Hash Index。
- 在 SQL 中支持通过 `using` 选择索引类型。

## 4.5 Catalog Manager

### 模块职责

Catalog Manager 负责管理和持久化数据库中的模式信息，为 Executor 提供表和索引的元数据查询能力。

Catalog 管理的信息包括：

- 所有表的定义信息。
- 表名、字段数量、字段定义、主键。
- 表上定义的所有索引。
- 每个索引所属表、索引名、索引字段。

### 关键设计要求

- `CatalogMeta` 持久化在固定 Catalog Meta Page 中。
- 每张表和每个索引的元信息可分配独立页进行序列化存储。
- 重启数据库实例时，应能从数据库文件恢复所有表和索引定义。
- `TableInfo` 和 `IndexInfo` 是内存中的表/索引对象。
- `TableMetadata` 和 `IndexMetadata` 是可序列化的元信息对象。
- 创建表或索引后必须更新并 flush Catalog 元信息。
- 删除表时需要同步删除该表相关索引。

### 必做接口

序列化相关：

- `CatalogMeta::SerializeTo(*buf)`
- `CatalogMeta::GetSerializedSize()`
- `CatalogMeta::DeserializeFrom(*buf, *heap)`
- `IndexMetadata::SerializeTo(*buf)`
- `IndexMetadata::GetSerializedSize()`
- `IndexMetadata::DeserializeFrom(*buf, *&index_meta, *heap)`
- `TableMetadata::SerializeTo(*buf)`
- `TableMetadata::GetSerializedSize()`
- `TableMetadata::DeserializeFrom(*buf, *&table_meta, *heap)`

初始化相关：

- `IndexInfo::Init(*index_meta_data, *table_info, *buffer_pool_manager)`

管理接口：

- `CatalogManager::CreateTable`
- `CatalogManager::DropTable`
- `CatalogManager::GetTable`
- `CatalogManager::GetTables`
- `CatalogManager::CreateIndex`
- `CatalogManager::DropIndex`
- `CatalogManager::GetIndex`
- `CatalogManager::GetTableIndexes`

### 相关代码与测试

- 代码：
  - `src/include/catalog/catalog.h`
  - `src/catalog/catalog.cpp`
  - `src/include/catalog/indexes.h`
  - `src/catalog/indexes.cpp`
  - `src/include/catalog/table.h`
  - `src/catalog/table.cpp`
- 测试：
  - `test/catalog/catalog_test.cpp`

### Bonus

- 在 Catalog 序列化和反序列化时使用 CRC32 或其他校验方式检测数据损坏。

## 4.6 Executor

### 模块职责

Executor 根据 Parser 生成的语法树执行 SQL 命令。它需要调用 Catalog Manager、Record Manager、Index Manager 完成实际操作，并通过 `ExecuteContext` 返回结果。

### 关键设计要求

- 识别语法树节点类型并分发到对应执行函数。
- 进行语义检查，而不仅是语法检查。
- 错误情况应返回明确结果，而不是崩溃。
- 查询时优先选择可用索引，否则全表扫描。
- 插入和删除时维护所有相关索引。
- `execfile` 应逐条读取并执行 SQL 文件中的语句。
- `quit` 应设置上下文退出标记。

### 支持的 SQL 类型

数据库操作：

- `create database db0;`
- `drop database db0;`
- `show databases;`
- `use db0;`

表操作：

- `show tables;`
- `create table t1(a int, b char(20) unique, c float, primary key(a));`
- `drop table t1;`

索引操作：

- `create index idx1 on t1(a);`
- `create index idx1 on t1(a) using btree;`
- `drop index idx1;`
- `show indexes;`

数据操作：

- `insert into t1 values(1, "aaa", null, 2.33);`
- `select * from t1;`
- `select id, name from t1;`
- `select * from t1 where id = 1;`
- `select * from t1 where id = 1 and name = "str";`
- `select * from t1 where id = 1 and name = "str" or age is null and bb not null;`
- `delete from t1;`
- `delete from t1 where id = 1 and amount = 2.33;`

其他命令：

- `execfile "a.txt";`
- `quit;`
- `begin;`、`commit;`、`rollback;` 事务相关命令可不实现。

### 必做接口

- `ExecuteEngine::ExecuteCreateDatabase(*ast, *context)`
- `ExecuteEngine::ExecuteDropDatabase(*ast, *context)`
- `ExecuteEngine::ExecuteShowDatabases(*ast, *context)`
- `ExecuteEngine::ExecuteUseDatabase(*ast, *context)`
- `ExecuteEngine::ExecuteShowTables(*ast, *context)`
- `ExecuteEngine::ExecuteCreateTable(*ast, *context)`
- `ExecuteEngine::ExecuteDropTable(*ast, *context)`
- `ExecuteEngine::ExecuteShowIndexes(*ast, *context)`
- `ExecuteEngine::ExecuteCreateIndex(*ast, *context)`
- `ExecuteEngine::ExecuteDropIndex(*ast, *context)`
- `ExecuteEngine::ExecuteSelect(*ast, *context)`
- `ExecuteEngine::ExecuteInsert(*ast, *context)`
- `ExecuteEngine::ExecuteDelete(*ast, *context)`
- `ExecuteEngine::ExecuteUpdate(*ast, *context)`
- `ExecuteEngine::ExecuteExecfile(*ast, *context)`
- `ExecuteEngine::ExecuteQuit(*ast, *context)`
- `ExecuteEngine::ExecuteTrxBegin(*ast, *context)`：事务相关，可不实现。
- `ExecuteEngine::ExecuteTrxCommit(*ast, *context)`：事务相关，可不实现。
- `ExecuteEngine::ExecuteTrxRollback(*ast, *context)`：事务相关，可不实现。

### 相关代码与测试

- 代码：
  - `src/main.cpp`
  - `src/include/executor/execute_engine.h`
  - `src/executor/execute_engine.cpp`
- 测试：
  - 可不单独设计 Executor 单元测试。
  - 建议使用 SQL 脚本进行手动和集成测试。

## 4.7 SQL Parser

### 模块职责

SQL Parser 负责接收 SQL 字符串，完成词法分析和语法分析，并生成语法树。

### 关键设计要求

- Parser 框架已提供，通常不需要修改。
- Executor 需要理解语法树结构并从 AST 中提取表名、字段名、条件和值。
- 若修改 SQL 语法，需要安装并使用 `flex` 和 `bison` 重新生成相关代码。

### 相关代码

- `src/include/parser/minisql.l`
- `src/include/parser/minisql.y`
- `src/include/parser/parser.h`
- `src/include/parser/syntax_tree.h`

## 4.8 Lock Manager

### 模块职责

Lock Manager 负责记录级并发控制，管理事务对 `RowId` 的共享锁和排他锁请求，并维护两阶段锁协议和死锁检测逻辑。

本项目 SQL 主程序以单用户 MiniSQL 演示为主，`begin`、`commit`、`rollback` 在 SQL 层可识别但不作为验收主线；Lock Manager 通过官方单元测试验证。

### 关键设计要求

- 支持 Shared Lock，共享锁可被多个事务同时持有，用于读操作。
- 支持 Exclusive Lock，排他锁同一时刻只能被一个事务持有，用于写操作。
- 支持 Lock Upgrade，即同一事务把已经持有的共享锁升级为排他锁。
- 同一个 `RowId` 上只允许一个事务处于升级状态，避免多个读者互等导致死锁。
- 支持 Two-Phase Locking。事务在 `RepeatedRead` 隔离级别下释放第一个锁后进入 shrinking 阶段，不允许再申请新锁。
- 维护 waits-for graph，边 `T1 -> T2` 表示事务 `T1` 正在等待 `T2`。
- 后台死锁检测线程周期性扫描等待图，发现环后选择事务 id 最大者作为 victim 并 abort。

### 必做接口

- `LockManager::LockShared(Txn *txn, const RowId &rid)`
- `LockManager::LockExclusive(Txn *txn, const RowId &rid)`
- `LockManager::LockUpgrade(Txn *txn, const RowId &rid)`
- `LockManager::Unlock(Txn *txn, const RowId &rid)`
- `LockManager::AddEdge(txn_id_t t1, txn_id_t t2)`
- `LockManager::RemoveEdge(txn_id_t t1, txn_id_t t2)`
- `LockManager::HasCycle(txn_id_t &txn_id)`
- `LockManager::RunCycleDetection()`

### 相关代码与测试

- 代码：
  - `src/include/concurrency/lock_manager.h`
  - `src/concurrency/lock_manager.cpp`
  - `src/include/concurrency/txn.h`
  - `src/include/concurrency/txn_manager.h`
  - `src/concurrency/txn_manager.cpp`
- 测试：
  - `test/concurrency/lock_manager_test.cpp`
  - 可单独运行 `./lock_manager_test`

### 当前验证范围

- Read Uncommitted 下申请共享锁会 abort。
- Repeated Read 下满足 two-phase locking。
- shrinking 阶段不能再加锁或升级。
- 支持共享锁、排他锁、锁升级和释放。
- 支持手工等待图环检测。
- 支持后台死锁检测，能 abort victim 并唤醒等待事务。

## 4.9 Recovery Manager

### 模块职责

Recovery Manager 负责恢复管理相关测试逻辑，使用日志记录、checkpoint、redo 和 undo 模拟数据库恢复过程。

当前实现是用于课程测试的简化恢复模块，主要验证恢复算法思想；SQL 主程序验收重点仍是 Catalog、Record、Index 在正常退出或刷盘后的持久化恢复，不宣称完整 WAL 崩溃恢复。

### 关键设计要求

- 使用 `LogRec` 表示逻辑日志，包含日志类型、事务 id、LSN、上一条同事务日志 LSN、before-image 和 after-image。
- 通过 `prev_lsn_` 把同一事务的日志串成反向链表，便于 abort 或 crash recovery 时回滚。
- 使用 `CheckPoint` 记录 checkpoint LSN、活跃事务表和持久化数据快照。
- Redo 阶段从 checkpoint 之后重放日志，使数据恢复到崩溃前日志描述的历史状态。
- Undo 阶段回滚 redo 后仍未 commit/abort 的 loser transaction。
- Abort 日志触发对该事务历史修改的 undo。

### 必做接口与数据结构

- `LogRec`
- `CreateInsertLog`
- `CreateDeleteLog`
- `CreateUpdateLog`
- `CreateBeginLog`
- `CreateCommitLog`
- `CreateAbortLog`
- `CheckPoint`
- `RecoveryManager::Init`
- `RecoveryManager::AppendLogRec`
- `RecoveryManager::RedoPhase`
- `RecoveryManager::UndoPhase`
- `RecoveryManager::UndoTxn`

### 相关代码与测试

- 代码：
  - `src/include/recovery/log_rec.h`
  - `src/include/recovery/recovery_manager.h`
  - `src/include/recovery/log_manager.h`
- 测试：
  - `test/recovery/recovery_manager_test.cpp`
  - 可单独运行 `./recovery_manager_test`

### 当前验证范围

- checkpoint 前已有持久化数据能作为恢复起点。
- checkpoint 后的插入、删除、更新日志可 redo。
- commit 事务的修改会保留。
- abort 事务的修改会被回滚。
- 崩溃时未结束的 loser transaction 会在 undo 阶段被回滚。
- `prev_lsn_` 链能正确支持按事务反向回滚。

## 5. 测试与验收要求

### 5.1 官方测试

需要优先通过以下测试：

- `disk_manager_test`
- `lru_replacer_test`
- `buffer_pool_manager_test`
- `tuple_test`
- `table_heap_test`
- `b_plus_tree_test`
- `b_plus_tree_index_test`
- `index_iterator_test`
- `catalog_test`

推荐顺序：

```text
Disk/Buffer -> Record -> Index -> Catalog -> Executor 集成测试
```

### 5.2 自定义测试

建议补充以下测试场景：

- `char(0)`、`char(-1)`、`char(3.14)` 等非法类型声明。
- 表名重复、字段名重复。
- 主键重复。
- unique 字段重复。
- 插入 null 值。
- 查询 `is null`、`not null`。
- 删除空表。
- 删除全部记录。
- 删除后再次插入。
- TableIterator 跳过删除记录。
- B+ 树顺序插入、逆序插入、随机插入。
- B+ 树根节点分裂。
- B+ 树删除触发 merge。
- B+ 树删除触发 redistribute。
- Catalog 重启恢复表和索引。
- 建索引前后同一条件查询耗时对比。

### 5.3 SQL 集成测试脚本

建议准备 `demo.sql`，覆盖以下流程：

```sql
create database demo;
use demo;
show databases;

create table account(
  id int,
  name char(16) unique,
  balance float,
  primary key(id)
);

show tables;
show indexes;

insert into account values(1, "alice", 100.5);
insert into account values(2, "bob", 88.0);
insert into account values(3, "carol", null);

select * from account;
select id, name from account where id = 1;
select * from account where name = "bob";
select * from account where balance > 50 and name not null;

create index idx_balance on account(balance);
show indexes;

delete from account where id = 2;
select * from account;

drop index idx_balance;
drop table account;
drop database demo;
quit;
```

### 5.4 验收关注点

验收时应重点准备：

- 系统能从命令行正常启动。
- SQL 输入、执行、输出流程完整。
- 建库、删库、切库正确。
- 建表、删表、展示表正确。
- 主键和 unique 约束正确。
- 主键和 unique 索引自动创建。
- 手动创建和删除索引正确。
- 查询能使用索引优化。
- 插入和删除后索引保持一致。
- 重启后数据和 Catalog 信息不丢失。
- 大量数据下索引查询明显快于全表扫描。

### 5.5 报告要求

总体设计报告建议包含：

- MiniSQL 实现功能分析。
- 系统总体架构。
- 运行环境。
- 各模块职责。
- 各模块关键接口。
- 系统测试方案和结果。
- 分工说明。
- Bonus 说明。

个人详细设计报告建议包含：

- 负责模块概述。
- 核心数据结构。
- 关键算法。
- 接口说明。
- 关键代码或伪代码。
- 测试用例设计。
- 遇到的问题和解决方案。
- 总结与不足。

## 6. Bonus 汇总

可选 Bonus 应单独记录，不应影响必做功能稳定性。

### 6.1 Buffer Bonus

- 实现新的缓冲区替换算法，例如 Clock Replacer。
- 保留 LRU Replacer 的正确实现，避免影响官方测试。

### 6.2 Record Bonus

- 优化 `float` 类型存储，减少精度损失。
- 优化 `TableHeap` 和 `TablePage` 元信息，提升插入、查找、删除效率。
- 更系统地使用 `MemHeap` 管理反序列化对象生命周期。

### 6.3 Index Bonus

- 实现 Hash Index。
- 支持 `create index ... using hash;`。
- 支持在 Executor 中根据索引类型选择不同 Index 实现。

### 6.4 Catalog Bonus

- 对 Catalog 序列化数据添加 CRC32 或其他校验。
- 重启加载时检查元数据完整性。

### 6.5 其他 Bonus

- 对 MiniSQL 框架提出建设性意见，若被采纳可加分。
- 改进调试输出、测试脚本和性能分析流程。

## 7. 开发顺序建议

推荐单人开发顺序：

1. 搭建 WSL Ubuntu 环境并确认空框架可构建。
2. 完成 Disk Manager 和 Buffer Pool Manager。
3. 完成 Record Manager。
4. 完成 Index Manager。
5. 完成 Catalog Manager。
6. 完成 Executor。
7. 编写 SQL 集成脚本。
8. 做持久化和性能测试。
9. 实现低风险 Bonus。
10. 整理总体报告和个人详细设计报告。

每个阶段完成后都应提交 Git，并记录该阶段通过的测试。
## 8. 项目完成进度登记

登记时间：2026-06-09

源码目录：`F:\database system\miniSQL\minisql-src`

构建环境：Windows + WSL Ubuntu。WSL 中已安装 `cmake 4.2.3`，使用 `build-wsl` 作为调试构建目录。

### 8.1 总体完成状态

当前项目已经完成 MiniSQL 实验主体模块实现，并通过官方聚合测试入口：

```bash
cd /mnt/f/database\ system/miniSQL/minisql-src
cmake --build build-wsl --target minisql_test -j2
cd build-wsl/test
./minisql_test
```

测试结果：

```text
30 tests from 11 test suites ran.
PASSED 30 tests.
```

同时完成主程序 SQL 烟测，覆盖建库、用库、建表、自动索引、插入、查询、手动建索引、删除和退出流程。

### 8.2 模块进度表

| 模块 | 完成状态 | 已实现内容 | 已通过测试 |
| --- | --- | --- | --- |
| Disk Manager | 已完成 | `BitmapPage` 页位图分配/回收/查询；`DiskManager` 逻辑页分配、回收、空闲判断和逻辑页到物理页映射。 | `disk_manager_test` |
| Buffer Pool Manager | 已完成 | LRU replacer；页表、空闲链表、pin/dirty 管理；`FetchPage`、`NewPage`、`UnpinPage`、`FlushPage`、`DeletePage`、`FlushAllPages`。 | `lru_replacer_test`、`buffer_pool_manager_test` |
| Record Manager | 已完成 | `Column`、`Schema`、`Row` 序列化/反序列化；`TableHeap` 插入、更新、删除、读取、迭代；`TableIterator` 前进和结束判断。 | `tuple_test`、`table_heap_test` |
| Index Manager | 已完成 | 实现磁盘页级 B+ 树索引；支持内部页/叶页 split、merge、redistribute、root page id 持久化、唯一键插入、删除、点查、范围迭代和 `IndexIterator` 叶页链表遍历；支持 `BPlusTreeIndex` 对 SQL 执行层提供索引接口。 | `b_plus_tree_test`、`b_plus_tree_index_test`、`index_iterator_test` |
| Catalog Manager | 已完成 | Catalog 元信息持久化；表和索引创建、删除、查询、列映射；重启后恢复表/索引元信息；创建索引时扫描已有表数据。 | `catalog_test` |
| Executor / Planner 集成 | 已完成 | `select`、`insert`、`delete`、`update` 计划执行；管理命令 `create/drop database`、`use`、`show databases/tables/indexes`、`create/drop table`、`create/drop index`、`execfile`、`quit`。 | `executor_test`、主程序 SQL 烟测 |
| SQL Parser | 框架已提供 | 未改动 parser 语法主体；Executor 根据现有 AST 节点解释管理命令。 | 通过主程序烟测间接验证 |
| Concurrency | 已完成官方测试范围 | 实现共享锁、排他锁、锁升级、2PL 状态转换、等待图、环检测和后台死锁检测。 | `lock_manager_test` |
| Recovery | 已完成官方测试范围 | 实现测试用日志记录创建、prev lsn 链接、checkpoint 初始化、redo 和 undo。 | `recovery_manager_test` |

### 8.3 关键实现文件登记

- Disk：`src/page/bitmap_page.cpp`、`src/storage/disk_manager.cpp`
- Buffer：`src/include/buffer/lru_replacer.h`、`src/buffer/lru_replacer.cpp`、`src/buffer/buffer_pool_manager.cpp`
- Record：`src/record/column.cpp`、`src/record/schema.cpp`、`src/record/row.cpp`、`src/storage/table_heap.cpp`、`src/storage/table_iterator.cpp`
- Index：`src/include/index/b_plus_tree.h`、`src/index/b_plus_tree.cpp`、`src/index/b_plus_tree_index.cpp`、`src/include/index/index_iterator.h`、`src/index/index_iterator.cpp`、`src/page/b_plus_tree_page.cpp`、`src/page/b_plus_tree_internal_page.cpp`、`src/page/b_plus_tree_leaf_page.cpp`
- Catalog：`src/catalog/catalog.cpp`、`src/catalog/indexes.cpp`、`src/include/catalog/indexes.h`
- Executor：`src/executor/execute_engine.cpp`、`src/executor/insert_executor.cpp`、`src/executor/delete_executor.cpp`、`src/executor/update_executor.cpp`、`src/executor/seq_scan_executor.cpp`、`src/executor/index_scan_executor.cpp`、`src/executor/values_executor.cpp`
- Concurrency：`src/concurrency/lock_manager.cpp`
- Recovery：`src/include/recovery/log_rec.h`、`src/include/recovery/recovery_manager.h`
- 构建兼容：`src/include/planner/statement/abstract_statement.h`、`src/executor/index_scan_executor.cpp`、`src/index/b_plus_tree_index.cpp`
- 运行产物忽略：`.gitignore`

### 8.4 已验证的官方测试

单独测试已验证：

```bash
./disk_manager_test
./lru_replacer_test
./buffer_pool_manager_test
./tuple_test
./table_heap_test
./b_plus_tree_test
./b_plus_tree_index_test
./index_iterator_test
./catalog_test
./executor_test
./lock_manager_test
./recovery_manager_test
```

聚合测试已验证：

```bash
./minisql_test
```

聚合测试结果为 `30/30 passed`。其中 `disk_manager_test` 的大规模页分配测试耗时较长，属于正常现象。

### 8.5 SQL 烟测覆盖

已使用主程序 `build-wsl/bin/main` 验证下列流程：

```sql
drop database codex_smoke;
create database codex_smoke;
use codex_smoke;
create table student (id int unique, name char(20), score float, primary key(id));
show tables;
show indexes;
insert into student values (1, "alice", 95.5);
insert into student values (2, "bob", 88.0);
select * from student where id >= 1;
create index idx_name on student(name);
show indexes;
delete from student where id = 1;
select id, name from student where id >= 1;
quit;
```

验证结论：

- `create table` 后主键/unique 字段自动生成索引。
- 手动 `create index` 后可在 `show indexes` 中查看。
- 插入、范围查询、删除后再次查询均正常。
- `quit` 返回 `DB_QUIT` 并退出主循环。

### 8.6 当前实现取舍与报告说明

当前版本已将 Index Manager 替换为真正的磁盘页级 B+ 树实现：

- `BPlusTreePage`、`BPlusTreeInternalPage`、`BPlusTreeLeafPage` 的页级辅助方法已补齐，key/value 直接存储在 buffer pool page data 中。
- `BPlusTree` 通过 `IndexRootsPage` 持久化并恢复 `root_page_id_`，不再依赖内存 vector 或进程级缓存。
- 插入支持叶页和内部页 split；删除支持 leaf/internal merge、redistribute 和 root 收缩。
- `IndexIterator` 已切换为叶页链表遍历。
- Catalog 重启测试中，直接插入到 index 的数据可以通过磁盘页 B+ 树恢复。

报告中建议表述为：当前版本完成了磁盘页级 B+ 树索引、Catalog 持久恢复和 Executor 索引集成；未实现并发 B+ 树 latch crabbing，符合当前单用户 MiniSQL 实验范围。

### 8.7 后续托管与提交建议

当前源码工作区存在未提交改动，建议在确认远程仓库权限后提交：

```bash
cd /mnt/f/database\ system/miniSQL/minisql-src
git status
git add .
git commit -m "Complete MiniSQL core modules"
```

远程仓库当前指向官方地址：

```text
origin https://git.zju.edu.cn/zjucsdb/minisql.git
```

如果需要托管到个人或课程项目仓库，应先修改 remote，再 push：

```bash
git remote set-url origin <your-zju-git-repo-url>
git push -u origin main
```

## 9. 项目实现详细记录

本节记录当前项目中各模块的实际实现方式。前文偏“实验要求是什么”，本节偏“本项目如何完成这些要求”，可直接用于报告的模块实现说明和答辩问答准备。

### 9.1 Disk Manager 实现记录

相关文件：

- `src/include/page/bitmap_page.h`
- `src/page/bitmap_page.cpp`
- `src/include/storage/disk_manager.h`
- `src/storage/disk_manager.cpp`
- `src/include/page/disk_file_meta_page.h`

实现思路：

Disk Manager 把数据库文件组织成页式存储。第 0 页是磁盘文件元信息页，后续包含 Bitmap 页和真正的数据页。上层模块使用逻辑页号，Disk Manager 负责把逻辑页号映射到文件中的物理页号，从而屏蔽 Bitmap 页和元信息页造成的物理不连续。

核心实现：

- `BitmapPage` 使用 bit 标记一个 extent 内的数据页是否已分配。
- `AllocatePage` 扫描 Bitmap，找到空闲 bit 后置位，并返回逻辑页号。
- `DeAllocatePage` 把对应 bit 清零，使页面后续可以复用。
- `IsPageFree` 读取 Bitmap bit 判断页面是否空闲。
- `ReadPage` 和 `WritePage` 根据映射后的物理偏移访问数据库文件。
- 数据库文件不存在时自动创建，目录不存在时也会创建父目录。

与其他模块的关系：

- Buffer Pool Manager 通过 `DiskManager` 读写页。
- Table、Index、Catalog 不直接操作文件，只通过 Buffer Pool 间接落盘。

验证：

- `disk_manager_test` 验证 Bitmap 页分配、回收、复用和大规模页分配。

### 9.2 Buffer Pool Manager 实现记录

相关文件：

- `src/include/buffer/buffer_pool_manager.h`
- `src/buffer/buffer_pool_manager.cpp`
- `src/include/buffer/lru_replacer.h`
- `src/buffer/lru_replacer.cpp`
- `src/include/page/page.h`

实现思路：

Buffer Pool Manager 维护固定数量的内存 frame。每个 `Page` 是内存容器，可以在不同时刻承载不同磁盘页。模块通过 page table 记录 `page_id -> frame_id` 映射，通过 free list 和 LRU replacer 找可用 frame。

核心实现：

- `FetchPage(page_id)` 先查 page table，命中则增加 `pin_count_` 并返回；未命中则从 free list 或 LRU 中选择 frame，必要时先 flush 脏页，再从磁盘读入目标页。
- `NewPage(&page_id)` 调用 Disk Manager 分配新逻辑页，再把新页装入 buffer frame。
- `UnpinPage(page_id, is_dirty)` 降低 pin count，并在 pin count 归零后把 frame 放入 LRU 可替换集合。
- `FlushPage(page_id)` 把当前内存页写回磁盘，即使页面仍被 pin 也可以 flush。
- `DeletePage(page_id)` 只有在页面未被 pin 时才能删除，并同步清理 page table、replacer 和磁盘页分配状态。
- `FlushAllPages()` 遍历 page table，把所有有效页面写回磁盘。

LRU 实现：

- `LRUReplacer` 使用链表和哈希表维护可替换 frame。
- `Victim` 选择最久未使用的 frame。
- `Pin` 从可替换集合移除 frame。
- `Unpin` 把可替换 frame 放回 LRU 队列。

与其他模块的关系：

- Record、Index、Catalog 全部通过 Buffer Pool 获取页。
- Disk Manager 是 Buffer Pool 的底层读写后端。

验证：

- `lru_replacer_test` 验证 LRU 顺序和可替换集合大小。
- `buffer_pool_manager_test` 验证二进制页读写、pin/unpin、脏页刷盘和替换行为。

### 9.3 Record Manager 实现记录

相关文件：

- `src/include/record/column.h`、`src/record/column.cpp`
- `src/include/record/schema.h`、`src/record/schema.cpp`
- `src/include/record/row.h`、`src/record/row.cpp`
- `src/include/record/field.h`
- `src/record/types.cpp`
- `src/include/storage/table_heap.h`、`src/storage/table_heap.cpp`
- `src/include/storage/table_iterator.h`、`src/storage/table_iterator.cpp`
- `src/include/page/table_page.h`、`src/page/table_page.cpp`

实现思路：

Record Manager 把表数据组织成 `TableHeap`。`TableHeap` 是多个 `TablePage` 构成的链表，每条记录用 `RowId(page_id, slot_id)` 定位。页内通过 slot 数组记录 tuple 的偏移和长度。

核心实现：

- `Column` 描述字段名、类型、长度、列下标、nullable 和 unique 属性，并支持序列化。
- `Schema` 保存列集合，并支持根据列名查找列下标。
- `Field` 保存具体字段值，支持 `int`、`float`、`char` 和 `null`。
- `Row` 保存一行字段值，序列化时记录 null bitmap 和字段内容。
- `Row::GetKeyFromRow` 根据索引 Schema 从完整 Row 中抽取索引 key。
- `TablePage` 负责单页内 tuple 的插入、更新、标记删除、物理删除和读取。
- `TableHeap::InsertTuple` 从当前页开始找空间，不够则申请新页并链接到表堆尾部。
- `TableHeap::MarkDelete` 标记删除记录，`ApplyDelete` 物理清理记录。
- `TableIterator` 按页和 slot 顺序遍历，并跳过无效或已删除记录。

与其他模块的关系：

- Catalog 创建表时会创建 `TableHeap` 并记录首页 page id。
- Executor 插入、查询、删除、更新时通过 `TableInfo` 访问 `TableHeap`。
- Index Manager 的 value 是 `RowId`，最终仍要回表读取 Row。

验证：

- `tuple_test` 验证 `Field` 和 `Row` 序列化。
- `table_heap_test` 验证插入、读取、更新、删除和迭代。
- SQL 主程序验证 `insert`、`select`、`delete`、`update`。

### 9.4 Index Manager 实现记录

相关文件：

- `src/include/index/b_plus_tree.h`
- `src/index/b_plus_tree.cpp`
- `src/include/index/b_plus_tree_index.h`
- `src/index/b_plus_tree_index.cpp`
- `src/include/index/index_iterator.h`
- `src/index/index_iterator.cpp`
- `src/include/page/b_plus_tree_page.h`
- `src/page/b_plus_tree_page.cpp`
- `src/include/page/b_plus_tree_internal_page.h`
- `src/page/b_plus_tree_internal_page.cpp`
- `src/include/page/b_plus_tree_leaf_page.h`
- `src/page/b_plus_tree_leaf_page.cpp`
- `src/include/page/index_roots_page.h`
- `src/page/index_roots_page.cpp`

实现思路：

Index Manager 使用磁盘页级 B+ 树。树中每个节点都是一个 Buffer Pool 管理的 page。内部页保存 key 和 child page id，叶页保存 key 和 `RowId`，叶页之间通过 next 指针连接，支持顺序和范围扫描。

核心实现：

- `BPlusTreePage` 保存页类型、当前 size、max size、父页 id 和当前页 id。
- `BPlusTreeInternalPage` 实现内部页查找、插入、分裂时移动元素、父子关系维护。
- `BPlusTreeLeafPage` 实现叶页有序插入、删除、查找和 next page 维护。
- `BPlusTree::GetValue` 从 root 开始向下查找叶页，再在叶页中查找 key。
- `BPlusTree::Insert` 在叶页插入 key/value；若超出容量，则 split，并把分隔 key 插入父节点。
- 内部页 split 会递归向上插入分隔 key；root split 时创建新 root。
- `BPlusTree::Remove` 删除 key 后检查 underflow，必要时向兄弟借元素或合并节点。
- root 收缩时更新根页；空树时 root page id 变为无效。
- `IndexRootsPage` 保存 `index_id -> root_page_id`，确保重启后 B+ 树根页可恢复。
- `IndexIterator` 持有当前叶页和槽位，到页尾后沿 next 指针切换到下一个叶页。
- `BPlusTreeIndex` 封装底层 B+ 树，对 Executor 提供统一的 `InsertEntry`、`DeleteEntry`、`ScanKey` 接口。

与其他模块的关系：

- Catalog 创建索引时初始化 `IndexInfo` 和 `BPlusTreeIndex`。
- Executor 插入/删除/更新记录时同步维护所有相关索引。
- Planner 查询时发现 where 条件命中索引列，会生成 `IndexScanPlan`。

验证：

- `b_plus_tree_test` 验证插入、删除、点查和树结构变化。
- `b_plus_tree_index_test` 验证索引封装。
- `index_iterator_test` 验证叶页迭代器。
- 100000 条数据验证中，`idx_name` 和主键自动索引均可查询。

### 9.5 Catalog Manager 实现记录

相关文件：

- `src/include/catalog/catalog.h`
- `src/catalog/catalog.cpp`
- `src/include/catalog/table.h`
- `src/catalog/table.cpp`
- `src/include/catalog/indexes.h`
- `src/catalog/indexes.cpp`

实现思路：

Catalog Manager 是元数据中心，负责记录数据库中有哪些表、每张表的 Schema、每个索引的名称和字段映射。Catalog 元信息写入固定页和独立元数据页，数据库重启后可恢复。

核心实现：

- `CatalogMeta` 持久化 `table_id -> table_meta_page_id` 和 `index_id -> index_meta_page_id`。
- `CatalogManager` 初始化时，如果是新数据库，则创建新的 `CatalogMeta`；如果是已有数据库，则从固定页反序列化 CatalogMeta，并逐个加载表和索引。
- `CreateTable` 检查表名重复，分配 table id，创建 `TableHeap`，创建 `TableMetadata`，分配元信息页并序列化写入。
- `GetTable` 根据表名或 table id 返回 `TableInfo`。
- `GetTables` 返回当前数据库所有表。
- `CreateIndex` 检查表和索引名，构造索引 key map，创建 `IndexMetadata` 和 `IndexInfo`，并扫描已有表记录构建索引。
- `GetTableIndexes` 返回某张表上的所有索引。
- `DropIndex` 删除索引数据结构、索引内存对象和 Catalog 中的索引元信息。
- `DropTable` 先删除表上的所有索引，再释放 `TableHeap`，删除表元信息并 flush Catalog。
- `FlushCatalogMetaPage` 把 CatalogMeta 序列化到固定页并刷盘。

与其他模块的关系：

- Executor 不直接保存表结构，所有表和索引信息都从 Catalog 获取。
- Record Manager 的 `TableHeap` 首页由 Catalog 记录。
- Index Manager 的索引定义、root page 信息由 Catalog/IndexRootsPage 配合恢复。

验证：

- `catalog_test` 验证建表、建索引、查询元信息和重启恢复。
- SQL 脚本 `verify_phase2.sql` 验证重启后表、索引和数据仍存在。

### 9.6 Executor 与 Planner 实现记录

相关文件：

- `src/main.cpp`
- `src/include/executor/execute_engine.h`
- `src/executor/execute_engine.cpp`
- `src/planner/planner.cpp`
- `src/include/planner/statement/*.h`
- `src/executor/seq_scan_executor.cpp`
- `src/executor/index_scan_executor.cpp`
- `src/executor/values_executor.cpp`
- `src/executor/insert_executor.cpp`
- `src/executor/delete_executor.cpp`
- `src/executor/update_executor.cpp`

实现思路：

Executor 是 SQL 执行链路的协调者。`main.cpp` 负责读取 SQL、调用 Parser 并把 AST 交给 `ExecuteEngine`。`ExecuteEngine` 对数据库、表、索引、execfile、quit 等管理命令直接执行；对 `select/insert/delete/update` 则交给 Planner 生成执行计划，再由具体执行器执行。

核心实现：

- `ExecuteEngine::Execute` 根据 AST 节点类型分发。
- `ExecuteCreateDatabase` 创建 `DBStorageEngine`，并在 `./databases/` 下生成数据库文件。
- `ExecuteUseDatabase` 切换 `current_db_`，必要时从磁盘打开已有数据库。
- `ExecuteCreateTable` 从 AST 中提取字段、类型、primary key 和 unique 信息，构造 `Schema`，调用 Catalog 建表，并为主键/unique 字段自动建索引。
- `ExecuteShowTables` 和 `ExecuteShowIndexes` 通过 Catalog 获取元信息并格式化输出。
- `ExecuteCreateIndex` 调用 Catalog 创建索引，并扫描已有数据构建索引。
- `ExecuteExecfile` 读取 SQL 文件内容并逐条执行。
- Planner 把 AST 转成 `InsertPlan`、`SeqScanPlan`、`IndexScanPlan`、`DeletePlan`、`UpdatePlan` 等。
- `SeqScanExecutor` 遍历 `TableHeap` 并执行 where 表达式过滤。
- `IndexScanExecutor` 使用索引获取候选 `RowId`，再回表读取 Row 并过滤剩余条件。
- `InsertExecutor` 先用索引检查主键/unique 重复，再插入 TableHeap，最后写入所有索引。
- `DeleteExecutor` 删除记录前先从所有索引删除 key -> RowId。
- `UpdateExecutor` 更新记录并重建相关索引项。

与其他模块的关系：

- Parser 只负责语法，Executor 负责语义和执行。
- Catalog 提供元信息。
- Record 负责实际行存储。
- Index 负责快速定位。
- Buffer/Disk 负责底层页读写。

验证：

- `executor_test` 验证执行器基础行为。
- `verify_phase1.sql`、`verify_phase2.sql`、`verify_execfile_driver.sql` 验证主程序 SQL 链路。
- 100000 条数据验证证明大规模插入和索引查询可用。

### 9.7 SQL Parser 实现记录

相关文件：

- `src/include/parser/minisql.l`
- `src/include/parser/minisql.y`
- `src/include/parser/parser.h`
- `src/include/parser/syntax_tree.h`
- `src/parser/minisql_lex.c`
- `src/parser/minisql_yacc.c`
- `src/parser/parser.c`
- `src/parser/syntax_tree.c`
- `src/parser/syntax_tree_printer.cpp`

实现思路：

Parser 由项目框架提供，负责词法分析、语法分析和 AST 构建。本项目主要在 Executor 和 Planner 中解释现有 AST，没有大幅修改 Parser 语法。

核心实现：

- `minisql.l` 定义关键字、标识符、字符串、数字等 token。
- `minisql.y` 定义 SQL 语法规则，例如建库、建表、插入、查询、删除、索引、execfile、quit。
- `syntax_tree.c` 创建、链接和释放 AST 节点。
- `syntax_tree_printer.cpp` 可把 AST 输出为 `syntax_tree_*.txt`，便于调试。
- `main.cpp` 按分号读取完整 SQL 后调用 parser。

注意事项：

- 每条 SQL 必须以分号结尾，否则交互式界面会继续等待输入。
- `execfile` 的文件路径语法是字符串，所以必须写成 `execfile "path.sql";`。
- 当前 Parser 对 Windows CRLF 中的 `\r` 较敏感，大批量脚本建议使用 Linux LF 换行。

验证：

- 所有 SQL 脚本能被正常解析。
- `verify_execfile_driver.sql` 验证 `execfile` 语法。

### 9.8 Lock Manager 实现记录

相关文件：

- `src/include/concurrency/lock_manager.h`
- `src/concurrency/lock_manager.cpp`
- `src/include/concurrency/txn.h`
- `src/include/concurrency/txn_manager.h`
- `src/concurrency/txn_manager.cpp`

实现思路：

Lock Manager 以 `RowId` 为粒度维护锁表。每个 RowId 对应一个锁请求队列，队列中保存请求事务、锁模式和是否授予。模块用条件变量阻塞等待事务，用 waits-for graph 检测死锁。

核心实现：

- `LockShared` 检查隔离级别和事务状态，若没有写者或升级者则授予共享锁，否则进入等待。
- `LockExclusive` 在没有其他共享锁和排他锁时授予排他锁，否则等待。
- `LockUpgrade` 把已有共享锁升级为排他锁，同一 RowId 只允许一个升级者。
- `Unlock` 释放共享锁或排他锁，更新事务锁集合，必要时让事务进入 shrinking 阶段，并唤醒等待队列。
- `AddEdge`、`RemoveEdge` 和 `HasCycle` 维护等待图并判断是否存在环。
- `RunCycleDetection` 后台周期性重建等待图，发现死锁后选择事务 id 最大的事务 abort。
- 被 abort 的等待事务唤醒后会抛出 `TxnAbortException`，并清理自身锁请求。

与其他模块的关系：

- 当前 SQL 主程序以单用户执行为主，不把事务并发作为演示主线。
- `TxnManager` 在事务提交或回滚时统一释放锁。
- Record/Index 层保留事务参数，便于和锁管理扩展集成。

验证：

- `lock_manager_test` 验证共享锁、排他锁、锁升级、2PL、等待图和后台死锁检测。

### 9.9 Recovery Manager 实现记录

相关文件：

- `src/include/recovery/log_rec.h`
- `src/include/recovery/recovery_manager.h`
- `src/include/recovery/log_manager.h`

实现思路：

Recovery Manager 是课程测试范围内的简化恢复模块，使用内存 key-value 数据模拟日志恢复。它重点展示 redo/undo 思路，而不是完整的磁盘页 WAL/ARIES 系统。

核心实现：

- `LogRec` 保存日志类型、事务 id、LSN、prev LSN、before-image 和 after-image。
- `CreateInsertLog`、`CreateDeleteLog`、`CreateUpdateLog`、`CreateBeginLog`、`CreateCommitLog`、`CreateAbortLog` 创建不同类型日志。
- `LogRec::prev_lsn_map_` 维护每个事务最新 LSN，使同一事务日志通过 `prev_lsn_` 串联。
- `CheckPoint` 保存 checkpoint LSN、活跃事务表和已经持久化的数据快照。
- `RecoveryManager::Init` 用 checkpoint 初始化当前数据、持久化 LSN 和活跃事务表。
- `AppendLogRec` 把日志按 LSN 加入日志表。
- `RedoPhase` 从 checkpoint 后开始按 LSN 重放日志；commit 事务从活跃表移除，abort 事务触发 undo。
- `UndoPhase` 找出 redo 后仍活跃的 loser transaction，并沿 prev LSN 反向撤销。
- `UndoTxn` 对 Insert/Delete/Update 分别执行反向操作。

与其他模块的关系：

- 当前 SQL 层的事务命令可识别，但提示事务未启用。
- 正常验收中的“持久化恢复”主要依赖 Catalog、Record、Index 的页式落盘和重启加载。
- Recovery Manager 作为并发/恢复模块的单元测试补充证明。

验证：

- `recovery_manager_test` 验证 checkpoint 后 redo、abort undo、未完成事务 undo 和提交事务保留。

### 9.10 项目整体执行链路实现记录

完整 SQL 执行链路：

```text
用户输入 SQL
  -> main.cpp 按分号读取完整 SQL
  -> Parser 生成 AST
  -> ExecuteEngine 根据 AST 分发
  -> 管理命令直接调用 Catalog / DBStorageEngine
  -> DML 命令由 Planner 生成 Plan
  -> 对应 Executor 执行 Plan
  -> Catalog 提供 TableInfo / IndexInfo
  -> Record Manager 读写 TableHeap
  -> Index Manager 读写 B+ 树
  -> Buffer Pool Manager 获取和刷写页
  -> Disk Manager 读写数据库文件
```

本项目已验证的端到端能力：

- 数据库创建、删除、切换和展示。
- 表创建、删除和展示。
- 主键和 unique 字段自动索引。
- 手动索引创建、展示、删除。
- 插入、查询、投影、条件过滤、删除和更新。
- `execfile` 批量执行。
- 退出后重启恢复 Catalog、表数据和索引。
- 100000 条数据批量插入和索引抽查查询。

### 9.11 每个模块答辩一句话

| 模块 | 答辩概括 |
| --- | --- |
| Disk Manager | 负责页式文件读写，用 Bitmap 管理空闲页，并把逻辑页号映射到物理文件偏移。 |
| Buffer Pool Manager | 负责缓存磁盘页，用 page table、pin count、dirty bit 和 LRU 实现页替换和刷盘。 |
| Record Manager | 用 TableHeap 和 TablePage 存储记录，用 RowId 定位记录，并支持行、列、Schema 序列化。 |
| Index Manager | 实现磁盘页级 B+ 树，叶页保存 key 到 RowId 的映射，并支持 split、merge、范围遍历和根页持久化。 |
| Catalog Manager | 持久化表和索引元信息，重启后恢复 TableInfo 和 IndexInfo。 |
| Executor / Planner | 解析 AST 语义，生成执行计划，协调 Catalog、Record 和 Index 完成 SQL 执行。 |
| SQL Parser | 把 SQL 字符串转成 AST，供 Executor 和 Planner 解释执行。 |
| Lock Manager | 以 RowId 为粒度实现 S/X 锁、锁升级、2PL 和等待图死锁检测。 |
| Recovery Manager | 用逻辑日志、checkpoint、redo 和 undo 模拟恢复流程，并通过单元测试验证。 |
