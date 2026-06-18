# MiniSQL

一个基于 C++ 实现的轻量级 MiniSQL 数据库系统，支持 SQL 解析执行、表与索引管理、B+ 树索引、缓冲池、磁盘页存储及持久化恢复。

## 功能概览

- SQL 命令：`create/drop database`、`use`、`show databases/tables/indexes`、`create/drop table`、`create/drop index`、`insert`、`select`、`update`、`delete`、`execfile`、`quit`
- 存储引擎：页式磁盘管理、Bitmap 页分配、Buffer Pool、LRU 替换、脏页刷盘
- 记录管理：`Column`、`Schema`、`Field`、`Row` 序列化，`TableHeap`、`TablePage`、`TableIterator`
- 索引管理：磁盘页级 B+ 树、根页持久化、点查、范围迭代、索引与表数据一致性维护
- Catalog：表和索引元信息持久化，支持重启后恢复元信息
- 并发与恢复：Record 级 S/X 锁、锁升级、等待图死锁检测，简化 redo/undo 恢复模型

## 构建与运行

推荐在 Linux / WSL Ubuntu 环境下构建：

```bash
mkdir -p build-wsl
cd build-wsl
cmake ..
make -j2
```

运行全部官方测试：

```bash
cd build-wsl/test
./minisql_test
```

运行主程序：

```bash
cd ..
./build-wsl/bin/main
```

运行 SQL 验证脚本：

```bash
./build-wsl/bin/main < scripts/sql/verify_phase1.sql
./build-wsl/bin/main < scripts/sql/verify_phase2.sql
./build-wsl/bin/main < scripts/sql/verify_execfile_driver.sql
```

## 文档

- [运行指南与功能验证](docs/RUN_AND_VERIFY.md)
- [中文运行指南与功能验证](docs/MiniSQL运行指南与功能验证.md)
- [MiniSQL 模块详细要求与实现记录](docs/MiniSQL模块详细要求.md)
- [LockManager 与 RecoveryManager 原理说明](docs/LOCK_RECOVERY_PRINCIPLES.md)
- [项目结构与文件说明](docs/PROJECT_STRUCTURE.md)

## 项目结构

```text
.
├── docs/          文档
├── scripts/sql/   SQL 验证脚本
├── src/           MiniSQL 源码
├── test/          GoogleTest 测试
└── thirdparty/    googletest 与 glog 第三方依赖
```

构建产物、运行数据库文件和语法树调试输出已在 `.gitignore` 中忽略。
