# 项目结构与文件说明

本文按目录说明 MiniSQL 项目的主要文件及职责。`thirdparty/` 为外部依赖，文件数量较多，只说明目录用途，不逐个展开。

## 根目录

| 路径 | 作用 |
| --- | --- |
| `README.md` | 项目简介、构建运行入口和文档索引。 |
| `CMakeLists.txt` | 顶层 CMake 配置，声明项目、编译选项、第三方依赖、源码和测试子目录。 |
| `LICENSE` | 项目许可文件。 |
| `.clang-format` | C/C++ 代码格式化规则。 |
| `.gitignore` | 忽略构建目录、运行数据库、IDE 文件和语法树调试输出。 |

## docs/

| 文件 | 作用 |
| --- | --- |
| `RUN_AND_VERIFY.md` | 构建、运行、测试和 SQL 验证指南。 |
| `LOCK_RECOVERY_PRINCIPLES.md` | LockManager 与 RecoveryManager 的详细原理说明。 |
| `PROJECT_STRUCTURE.md` | 当前文档，说明项目目录和文件职责。 |
| `MiniSQL运行指南与功能验证.md` | 中文验收运行指南，包含功能命令、验证结果、100000 条数据证明和更新/删除流程。 |
| `MiniSQL模块详细要求.md` | 中文模块要求与项目实现记录，覆盖各模块职责、实现方式、测试和答辩要点。 |

## scripts/sql/

| 文件 | 作用 |
| --- | --- |
| `verify_phase1.sql` | SQL 主程序第一阶段验证：建库、建表、自动索引、插入、查询、手动索引、更新。 |
| `verify_phase2.sql` | SQL 主程序第二阶段验证：重启恢复、查询、删除、删除索引/表/库。 |
| `verify_execfile_driver.sql` | `execfile` 验证入口脚本。 |
| `verify_execfile_payload.sql` | 被 `execfile` 执行的脚本，覆盖错误约束和事务语句识别。 |

## src/

| 文件/目录 | 作用 |
| --- | --- |
| `CMakeLists.txt` | 源码编译配置，生成 `zSql` 动态库和 `main` 可执行程序。 |
| `main.cpp` | MiniSQL 命令行入口，读取 SQL、调用 parser、调用 `ExecuteEngine`、处理退出。 |
| `buffer/` | 缓冲池和替换算法实现。 |
| `catalog/` | 表和索引元信息管理。 |
| `common/` | 数据库实例和公共实现。 |
| `concurrency/` | 事务锁管理实现。 |
| `executor/` | SQL 计划执行器实现。 |
| `index/` | B+ 树索引实现。 |
| `page/` | 各类磁盘页和内存页布局实现。 |
| `parser/` | SQL parser 的 C 实现和语法树打印。 |
| `planner/` | AST 到执行计划的转换。 |
| `record/` | 行、列、字段、Schema 和类型实现。 |
| `storage/` | 磁盘管理、表堆和表迭代器实现。 |
| `include/` | 所有模块的头文件。 |

## src/buffer/

| 文件 | 作用 |
| --- | --- |
| `buffer_pool_manager.cpp` | Buffer Pool Manager，实现页获取、新页分配、unpin、flush、delete、flush all 和 frame 替换。 |
| `lru_replacer.cpp` | LRU 替换器，实现 victim 选择、pin/unpin 和可替换 frame 计数。 |

## src/catalog/

| 文件 | 作用 |
| --- | --- |
| `catalog.cpp` | Catalog 元信息序列化/反序列化，表和索引的创建、删除、查询、恢复。 |
| `indexes.cpp` | `IndexMetadata`、`IndexInfo` 和索引初始化逻辑。 |
| `table.cpp` | `TableMetadata`、`TableInfo` 和表元信息持久化逻辑。 |

## src/common/

| 文件 | 作用 |
| --- | --- |
| `instance.cpp` | `DBStorageEngine` 初始化和释放，连接 Disk、Buffer、Catalog 等核心组件。 |

## src/concurrency/

| 文件 | 作用 |
| --- | --- |
| `lock_manager.cpp` | 记录级 S/X 锁、锁升级、2PL 状态检查、等待图和后台死锁检测。 |
| `txn_manager.cpp` | 事务开始、提交、回滚和释放锁。 |

## src/executor/

| 文件 | 作用 |
| --- | --- |
| `execute_engine.cpp` | SQL AST 顶层分发，数据库/表/索引管理命令，普通 DML 计划执行，`execfile` 和 `quit`。 |
| `seq_scan_executor.cpp` | 顺序扫描表，执行 where 条件过滤和输出列投影。 |
| `index_scan_executor.cpp` | 使用索引扫描候选 RowId，并在需要时回表过滤剩余条件。 |
| `values_executor.cpp` | 把 insert values 构造成行数据。 |
| `insert_executor.cpp` | 插入表记录，并同步维护所有相关索引和唯一约束。 |
| `delete_executor.cpp` | 删除匹配记录，并从相关索引删除 key -> RowId 映射。 |
| `update_executor.cpp` | 更新匹配记录，并重建相关索引项。 |

## src/index/

| 文件 | 作用 |
| --- | --- |
| `b_plus_tree.cpp` | 磁盘页级 B+ 树，支持查找、插入、删除、分裂、合并、重分布、根页维护。 |
| `b_plus_tree_index.cpp` | `Index` 接口的 B+ 树封装，负责 key 序列化和索引操作转发。 |
| `index_iterator.cpp` | B+ 树叶页迭代器，支持顺序和范围扫描。 |

## src/page/

| 文件 | 作用 |
| --- | --- |
| `bitmap_page.cpp` | Bitmap 页，实现数据页分配、回收和空闲判断。 |
| `b_plus_tree_page.cpp` | B+ 树页公共头部字段和辅助方法。 |
| `b_plus_tree_internal_page.cpp` | B+ 树内部页，保存 key 和 child page id，并支持查找、插入、移动。 |
| `b_plus_tree_leaf_page.cpp` | B+ 树叶页，保存 key 和 RowId，并维护叶页链表。 |
| `header_page.cpp` | Header 页辅助实现。 |
| `index_roots_page.cpp` | 保存 `index_id -> root_page_id`，用于索引根页持久化恢复。 |
| `table_page.cpp` | 表数据页，管理 tuple slot、插入、删除、更新、读取和页内迭代。 |

## src/parser/

| 文件 | 作用 |
| --- | --- |
| `minisql_lex.c` | 由 flex 生成或维护的词法分析实现。 |
| `minisql_yacc.c` | 由 bison/yacc 生成或维护的语法分析实现。 |
| `parser.c` | Parser 辅助状态管理。 |
| `syntax_tree.c` | AST 节点创建、释放和基础操作。 |
| `syntax_tree_printer.cpp` | 将 AST 输出到 `syntax_tree_*.txt`，便于调试 SQL 解析。 |

## src/planner/

| 文件 | 作用 |
| --- | --- |
| `planner.cpp` | 将 select/insert/delete/update AST 转换成执行计划，并选择顺序扫描或索引扫描。 |

## src/record/

| 文件 | 作用 |
| --- | --- |
| `column.cpp` | 列定义序列化和反序列化。 |
| `row.cpp` | 行数据序列化、反序列化和索引 key 抽取。 |
| `schema.cpp` | Schema 序列化、反序列化和列查询。 |
| `types.cpp` | 字段类型比较、序列化和字符串输出。 |

## src/storage/

| 文件 | 作用 |
| --- | --- |
| `disk_manager.cpp` | 数据库文件读写、逻辑页分配、回收、bitmap 管理和逻辑页到物理页映射。 |
| `table_heap.cpp` | 表堆入口，串联多个 `TablePage`，提供插入、删除、更新、读取和迭代接口。 |
| `table_iterator.cpp` | 表迭代器，按页和 slot 顺序遍历未删除记录。 |

## src/include/

### include/buffer/

| 文件 | 作用 |
| --- | --- |
| `buffer_pool_manager.h` | Buffer Pool Manager 接口和成员定义。 |
| `lru_replacer.h` | LRU Replacer 接口和数据结构。 |
| `replacer.h` | 替换器抽象基类。 |
| `clock_replacer.h` | Clock Replacer 扩展接口占位。 |

### include/catalog/

| 文件 | 作用 |
| --- | --- |
| `catalog.h` | Catalog 元信息和 CatalogManager 接口。 |
| `indexes.h` | IndexMetadata、IndexInfo 和索引元信息接口。 |
| `table.h` | TableMetadata、TableInfo 和表元信息接口。 |

### include/common/

| 文件 | 作用 |
| --- | --- |
| `config.h` | 全局常量和类型别名，如 page id、txn id、LSN、页大小。 |
| `dberr.h` | 数据库错误码枚举。 |
| `instance.h` | `DBStorageEngine` 接口。 |
| `macros.h` | 禁止拷贝等通用宏。 |
| `result_writer.h` | SQL 查询结果表格输出工具。 |
| `rowid.h` | RowId 定义，封装 page id 和 slot id。 |
| `rwlatch.h` | 读写锁封装。 |
| `singleton.h` | 单例模板工具。 |

### include/concurrency/

| 文件 | 作用 |
| --- | --- |
| `lock_manager.h` | LockManager、锁请求和等待队列定义。 |
| `txn.h` | 事务状态、隔离级别、abort 原因和事务锁集合。 |
| `txn_manager.h` | TxnManager 接口。 |

### include/executor/

| 文件/目录 | 作用 |
| --- | --- |
| `execute_context.h` | 执行上下文，保存事务、Catalog 和 Buffer Pool。 |
| `execute_engine.h` | ExecuteEngine 接口。 |
| `executors/abstract_executor.h` | 执行器抽象基类。 |
| `executors/seq_scan_executor.h` | 顺序扫描执行器接口。 |
| `executors/index_scan_executor.h` | 索引扫描执行器接口。 |
| `executors/values_executor.h` | Values 执行器接口。 |
| `executors/insert_executor.h` | Insert 执行器接口。 |
| `executors/delete_executor.h` | Delete 执行器接口。 |
| `executors/update_executor.h` | Update 执行器接口。 |
| `plans/abstract_plan.h` | 执行计划抽象基类。 |
| `plans/seq_scan_plan.h` | 顺序扫描计划节点。 |
| `plans/index_scan_plan.h` | 索引扫描计划节点。 |
| `plans/values_plan.h` | Values 计划节点。 |
| `plans/insert_plan.h` | Insert 计划节点。 |
| `plans/delete_plan.h` | Delete 计划节点。 |
| `plans/update_plan.h` | Update 计划节点。 |

### include/index/

| 文件 | 作用 |
| --- | --- |
| `basic_comparator.h` | 基础比较器。 |
| `b_plus_tree.h` | B+ 树模板接口和核心辅助函数声明。 |
| `b_plus_tree_index.h` | B+ 树索引封装接口。 |
| `comparator.h` | GenericKey 比较器。 |
| `generic_key.h` | 固定长度泛型索引 key。 |
| `index.h` | 索引抽象接口。 |
| `index_iterator.h` | B+ 树索引迭代器接口。 |

### include/page/

| 文件 | 作用 |
| --- | --- |
| `bitmap_page.h` | Bitmap 页模板定义。 |
| `b_plus_tree_page.h` | B+ 树页公共定义。 |
| `b_plus_tree_internal_page.h` | B+ 树内部页定义。 |
| `b_plus_tree_leaf_page.h` | B+ 树叶页定义。 |
| `disk_file_meta_page.h` | 磁盘文件元信息页布局。 |
| `header_page.h` | Header 页定义。 |
| `index_roots_page.h` | 索引根页定义。 |
| `page.h` | Buffer Pool 中的内存页对象。 |
| `table_page.h` | 表数据页定义。 |

### include/parser/

| 文件 | 作用 |
| --- | --- |
| `compile.sh` | 重新生成 parser 的辅助脚本。 |
| `minisql.l` | 词法规则。 |
| `minisql.y` | 语法规则。 |
| `minisql_lex.h` | 词法分析头文件。 |
| `minisql_yacc.h` | 语法分析头文件。 |
| `parser.h` | parser 状态接口。 |
| `syntax_tree.h` | AST 节点定义。 |
| `syntax_tree_printer.h` | AST 打印器接口。 |

### include/planner/

| 文件/目录 | 作用 |
| --- | --- |
| `planner.h` | Planner 接口。 |
| `expressions/abstract_expression.h` | 表达式抽象基类。 |
| `expressions/column_value_expression.h` | 列值表达式。 |
| `expressions/comparison_expression.h` | 比较表达式。 |
| `expressions/constant_value_expression.h` | 常量表达式。 |
| `expressions/logic_expression.h` | 逻辑表达式。 |
| `statement/abstract_statement.h` | AST 到语义 statement 的通用解析工具。 |
| `statement/select_statement.h` | Select 语句解析。 |
| `statement/insert_statement.h` | Insert 语句解析。 |
| `statement/delete_statement.h` | Delete 语句解析。 |
| `statement/update_statement.h` | Update 语句解析。 |

### include/record/

| 文件 | 作用 |
| --- | --- |
| `column.h` | 列定义。 |
| `field.h` | 字段值定义。 |
| `row.h` | 行定义。 |
| `schema.h` | Schema 定义。 |
| `type_id.h` | 类型枚举。 |
| `types.h` | 类型操作接口。 |

### include/recovery/

| 文件 | 作用 |
| --- | --- |
| `log_manager.h` | 日志管理器占位接口。 |
| `log_rec.h` | 测试用逻辑日志记录和日志构造函数。 |
| `recovery_manager.h` | 简化 redo/undo 恢复管理器。 |

### include/storage/

| 文件 | 作用 |
| --- | --- |
| `disk_manager.h` | DiskManager 接口。 |
| `table_heap.h` | TableHeap 接口。 |
| `table_iterator.h` | TableIterator 接口。 |

### include/utils/

| 文件 | 作用 |
| --- | --- |
| `tree_file_mgr.h` | 为 AST 调试输出生成文件名。 |

## test/

| 文件/目录 | 作用 |
| --- | --- |
| `CMakeLists.txt` | 测试目标配置，生成聚合测试和单模块测试。 |
| `main_test.cpp` | GoogleTest 主入口。 |
| `buffer/lru_replacer_test.cpp` | LRU 替换器测试。 |
| `buffer/buffer_pool_manager_test.cpp` | Buffer Pool 二进制页读写测试。 |
| `catalog/catalog_test.cpp` | Catalog 元信息、表和索引测试。 |
| `concurrency/lock_manager_test.cpp` | S/X 锁、2PL、锁升级、等待图和死锁检测测试。 |
| `execution/executor_test.cpp` | 顺序扫描、插入、删除、更新执行器测试。 |
| `execution/executor_test_util.h` | Executor 测试夹具和表达式构造辅助函数。 |
| `index/b_plus_tree_test.cpp` | B+ 树基本插入、删除和查询测试。 |
| `index/b_plus_tree_index_test.cpp` | B+ 树索引封装测试。 |
| `index/index_iterator_test.cpp` | 索引迭代器测试。 |
| `page/index_roots_page_test.cpp` | 索引根页测试。 |
| `record/tuple_test.cpp` | Field 和 Row 序列化测试。 |
| `recovery/recovery_manager_test.cpp` | 简化恢复 redo/undo 测试。 |
| `storage/disk_manager_test.cpp` | Bitmap 页和 DiskManager 页分配测试。 |
| `storage/table_heap_test.cpp` | TableHeap 插入、读取、更新、删除、迭代测试。 |
| `include/utils/utils.h` | 测试用随机数和随机字符串工具。 |

## thirdparty/

| 目录 | 作用 |
| --- | --- |
| `googletest/` | GoogleTest 测试框架源码。 |
| `glog/` | Google glog 日志库源码。 |

## 已清理的过时/生成文件

以下文件不应进入 Git 仓库，已由 `.gitignore` 忽略，可按需重新生成：

- `build/`
- `build-wsl/`
- `build-mingw/`
- `databases/`
- `syntax_tree_*.txt`
