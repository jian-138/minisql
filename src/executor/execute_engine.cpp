#include "executor/execute_engine.h"

#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#endif
#include <sys/stat.h>
#include <sys/types.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

#include "common/result_writer.h"
#include "executor/executors/delete_executor.h"
#include "executor/executors/index_scan_executor.h"
#include "executor/executors/insert_executor.h"
#include "executor/executors/seq_scan_executor.h"
#include "executor/executors/update_executor.h"
#include "executor/executors/values_executor.h"
#include "glog/logging.h"
#include "planner/planner.h"
#include "utils/utils.h"

extern "C" {
int yyparse(void);
#include "parser/minisql_lex.h"
}

namespace {
bool HasSelectedDatabase(const std::string &current_db) {
  if (current_db.empty()) {
    std::cout << "No database selected" << std::endl;
    return false;
  }
  return true;
}

std::vector<std::string> CollectIdentifierList(pSyntaxNode node) {
  std::vector<std::string> result;
  for (auto item = node; item != nullptr; item = item->next_) {
    if (item->type_ == kNodeIdentifier && item->val_ != nullptr) {
      result.emplace_back(item->val_);
    }
  }
  return result;
}

std::string AutoIndexName(const std::string &table_name, const std::string &column_name) {
  return "__auto_" + table_name + "_" + column_name;
}

std::set<std::string> ListDatabaseFiles() {
  std::set<std::string> names;
  DIR *dir = opendir("./databases");
  if (dir == nullptr) {
    return names;
  }
  struct dirent *entry;
  while ((entry = readdir(dir)) != nullptr) {
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0 || entry->d_name[0] == '.') {
      continue;
    }
    names.emplace(entry->d_name);
  }
  closedir(dir);
  return names;
}
}  // namespace

ExecuteEngine::ExecuteEngine() {
  char path[] = "./databases";
  DIR *dir;
  if ((dir = opendir(path)) == nullptr) {
#ifdef _WIN32
    _mkdir("./databases");
#else
    mkdir("./databases", 0777);
#endif
    dir = opendir(path);
  }
  closedir(dir);
}

std::unique_ptr<AbstractExecutor> ExecuteEngine::CreateExecutor(ExecuteContext *exec_ctx,
                                                                const AbstractPlanNodeRef &plan) {
  switch (plan->GetType()) {
    // Create a new sequential scan executor
    case PlanType::SeqScan: {
      return std::make_unique<SeqScanExecutor>(exec_ctx, dynamic_cast<const SeqScanPlanNode *>(plan.get()));
    }
    // Create a new index scan executor
    case PlanType::IndexScan: {
      return std::make_unique<IndexScanExecutor>(exec_ctx, dynamic_cast<const IndexScanPlanNode *>(plan.get()));
    }
    // Create a new update executor
    case PlanType::Update: {
      auto update_plan = dynamic_cast<const UpdatePlanNode *>(plan.get());
      auto child_executor = CreateExecutor(exec_ctx, update_plan->GetChildPlan());
      return std::make_unique<UpdateExecutor>(exec_ctx, update_plan, std::move(child_executor));
    }
      // Create a new delete executor
    case PlanType::Delete: {
      auto delete_plan = dynamic_cast<const DeletePlanNode *>(plan.get());
      auto child_executor = CreateExecutor(exec_ctx, delete_plan->GetChildPlan());
      return std::make_unique<DeleteExecutor>(exec_ctx, delete_plan, std::move(child_executor));
    }
    case PlanType::Insert: {
      auto insert_plan = dynamic_cast<const InsertPlanNode *>(plan.get());
      auto child_executor = CreateExecutor(exec_ctx, insert_plan->GetChildPlan());
      return std::make_unique<InsertExecutor>(exec_ctx, insert_plan, std::move(child_executor));
    }
    case PlanType::Values: {
      return std::make_unique<ValuesExecutor>(exec_ctx, dynamic_cast<const ValuesPlanNode *>(plan.get()));
    }
    default:
      throw std::logic_error("Unsupported plan type.");
  }
}

dberr_t ExecuteEngine::ExecutePlan(const AbstractPlanNodeRef &plan, std::vector<Row> *result_set, Txn *txn,
                                   ExecuteContext *exec_ctx) {
  // Construct the executor for the abstract plan node
  auto executor = CreateExecutor(exec_ctx, plan);

  try {
    executor->Init();
    RowId rid{};
    Row row{};
    while (executor->Next(&row, &rid)) {
      if (result_set != nullptr) {
        result_set->push_back(row);
      }
    }
  } catch (const exception &ex) {
    std::cout << "Error Encountered in Executor Execution: " << ex.what() << std::endl;
    if (result_set != nullptr) {
      result_set->clear();
    }
    return DB_FAILED;
  }
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::Execute(pSyntaxNode ast) {
  if (ast == nullptr) {
    return DB_FAILED;
  }
  auto start_time = std::chrono::system_clock::now();
  unique_ptr<ExecuteContext> context(nullptr);
  if (!current_db_.empty()) context = dbs_[current_db_]->MakeExecuteContext(nullptr);
  switch (ast->type_) {
    case kNodeCreateDB:
      return ExecuteCreateDatabase(ast, context.get());
    case kNodeDropDB:
      return ExecuteDropDatabase(ast, context.get());
    case kNodeShowDB:
      return ExecuteShowDatabases(ast, context.get());
    case kNodeUseDB:
      return ExecuteUseDatabase(ast, context.get());
    case kNodeShowTables:
      return ExecuteShowTables(ast, context.get());
    case kNodeCreateTable:
      return ExecuteCreateTable(ast, context.get());
    case kNodeDropTable:
      return ExecuteDropTable(ast, context.get());
    case kNodeShowIndexes:
      return ExecuteShowIndexes(ast, context.get());
    case kNodeCreateIndex:
      return ExecuteCreateIndex(ast, context.get());
    case kNodeDropIndex:
      return ExecuteDropIndex(ast, context.get());
    case kNodeTrxBegin:
      return ExecuteTrxBegin(ast, context.get());
    case kNodeTrxCommit:
      return ExecuteTrxCommit(ast, context.get());
    case kNodeTrxRollback:
      return ExecuteTrxRollback(ast, context.get());
    case kNodeExecFile:
      return ExecuteExecfile(ast, context.get());
    case kNodeQuit:
      return ExecuteQuit(ast, context.get());
    default:
      break;
  }
  // Plan the query.
  Planner planner(context.get());
  std::vector<Row> result_set{};
  try {
    planner.PlanQuery(ast);
    // Execute the query.
    ExecutePlan(planner.plan_, &result_set, nullptr, context.get());
  } catch (const exception &ex) {
    std::cout << "Error Encountered in Planner: " << ex.what() << std::endl;
    return DB_FAILED;
  }
  auto stop_time = std::chrono::system_clock::now();
  double duration_time =
      double((std::chrono::duration_cast<std::chrono::milliseconds>(stop_time - start_time)).count());
  // Return the result set as string.
  std::stringstream ss;
  ResultWriter writer(ss);

  if (planner.plan_->GetType() == PlanType::SeqScan || planner.plan_->GetType() == PlanType::IndexScan) {
    auto schema = planner.plan_->OutputSchema();
    auto num_of_columns = schema->GetColumnCount();
    if (!result_set.empty()) {
      // find the max width for each column
      vector<int> data_width(num_of_columns, 0);
      for (const auto &row : result_set) {
        for (uint32_t i = 0; i < num_of_columns; i++) {
          data_width[i] = max(data_width[i], int(row.GetField(i)->toString().size()));
        }
      }
      int k = 0;
      for (const auto &column : schema->GetColumns()) {
        data_width[k] = max(data_width[k], int(column->GetName().length()));
        k++;
      }
      // Generate header for the result set.
      writer.Divider(data_width);
      k = 0;
      writer.BeginRow();
      for (const auto &column : schema->GetColumns()) {
        writer.WriteHeaderCell(column->GetName(), data_width[k++]);
      }
      writer.EndRow();
      writer.Divider(data_width);

      // Transforming result set into strings.
      for (const auto &row : result_set) {
        writer.BeginRow();
        for (uint32_t i = 0; i < schema->GetColumnCount(); i++) {
          writer.WriteCell(row.GetField(i)->toString(), data_width[i]);
        }
        writer.EndRow();
      }
      writer.Divider(data_width);
    }
    writer.EndInformation(result_set.size(), duration_time, true);
  } else {
    writer.EndInformation(result_set.size(), duration_time, false);
  }
  std::cout << writer.stream_.rdbuf();
  // todo:: use shared_ptr for schema
  if (ast->type_ == kNodeSelect)
      delete planner.plan_->OutputSchema();
  return DB_SUCCESS;
}

void ExecuteEngine::ExecuteInformation(dberr_t result) {
  switch (result) {
    case DB_ALREADY_EXIST:
      cout << "Database already exists." << endl;
      break;
    case DB_NOT_EXIST:
      cout << "Database not exists." << endl;
      break;
    case DB_TABLE_ALREADY_EXIST:
      cout << "Table already exists." << endl;
      break;
    case DB_TABLE_NOT_EXIST:
      cout << "Table not exists." << endl;
      break;
    case DB_INDEX_ALREADY_EXIST:
      cout << "Index already exists." << endl;
      break;
    case DB_INDEX_NOT_FOUND:
      cout << "Index not exists." << endl;
      break;
    case DB_COLUMN_NAME_NOT_EXIST:
      cout << "Column not exists." << endl;
      break;
    case DB_KEY_NOT_FOUND:
      cout << "Key not exists." << endl;
      break;
    case DB_QUIT:
      cout << "Bye." << endl;
      break;
    default:
      break;
  }
}

dberr_t ExecuteEngine::ExecuteCreateDatabase(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteCreateDatabase" << std::endl;
#endif
  string db_name = ast->child_->val_;
  auto disk_dbs = ListDatabaseFiles();
  if (dbs_.find(db_name) != dbs_.end() || disk_dbs.find(db_name) != disk_dbs.end()) {
    return DB_ALREADY_EXIST;
  }
  dbs_.insert(make_pair(db_name, new DBStorageEngine(db_name, true)));
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteDropDatabase(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteDropDatabase" << std::endl;
#endif
  string db_name = ast->child_->val_;
  auto disk_dbs = ListDatabaseFiles();
  if (dbs_.find(db_name) == dbs_.end() && disk_dbs.find(db_name) == disk_dbs.end()) {
    return DB_NOT_EXIST;
  }
  auto db_it = dbs_.find(db_name);
  if (db_it != dbs_.end()) {
    delete db_it->second;
    dbs_.erase(db_it);
  }
  remove(("./databases/" + db_name).c_str());
  if (db_name == current_db_)
    current_db_ = "";
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteShowDatabases(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteShowDatabases" << std::endl;
#endif
  auto database_names = ListDatabaseFiles();
  for (const auto &db : dbs_) {
    database_names.emplace(db.first);
  }
  if (database_names.empty()) {
    cout << "Empty set (0.00 sec)" << endl;
    return DB_SUCCESS;
  }
  int max_width = 8;
  for (const auto &name : database_names) {
    if (name.length() > max_width) max_width = name.length();
  }
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  cout << "| " << std::left << setfill(' ') << setw(max_width) << "Database"
       << " |" << endl;
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  for (const auto &name : database_names) {
    cout << "| " << std::left << setfill(' ') << setw(max_width) << name << " |" << endl;
  }
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteUseDatabase(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteUseDatabase" << std::endl;
#endif
  string db_name = ast->child_->val_;
  if (dbs_.find(db_name) == dbs_.end()) {
    auto disk_dbs = ListDatabaseFiles();
    if (disk_dbs.find(db_name) == disk_dbs.end()) {
      return DB_NOT_EXIST;
    }
    dbs_[db_name] = new DBStorageEngine(db_name, false);
  }
  if (dbs_.find(db_name) != dbs_.end()) {
    current_db_ = db_name;
    cout << "Database changed" << endl;
    return DB_SUCCESS;
  }
  return DB_NOT_EXIST;
}

dberr_t ExecuteEngine::ExecuteShowTables(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteShowTables" << std::endl;
#endif
  if (current_db_.empty()) {
    cout << "No database selected" << endl;
    return DB_FAILED;
  }
  vector<TableInfo *> tables;
  if (dbs_[current_db_]->catalog_mgr_->GetTables(tables) == DB_FAILED) {
    cout << "Empty set (0.00 sec)" << endl;
    return DB_FAILED;
  }
  string table_in_db("Tables_in_" + current_db_);
  size_t max_width = table_in_db.length();
  for (const auto &itr : tables) {
    if (itr->GetTableName().length() > max_width) max_width = itr->GetTableName().length();
  }
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  cout << "| " << std::left << setfill(' ') << setw(max_width) << table_in_db << " |" << endl;
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  for (const auto &itr : tables) {
    cout << "| " << std::left << setfill(' ') << setw(max_width) << itr->GetTableName() << " |" << endl;
  }
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  return DB_SUCCESS;
}

/**
 * TODO: Student Implement
 */
dberr_t ExecuteEngine::ExecuteCreateTable(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteCreateTable" << std::endl;
#endif
  if (!HasSelectedDatabase(current_db_)) {
    return DB_FAILED;
  }

  auto table_node = ast->child_;
  auto defs_node = table_node == nullptr ? nullptr : table_node->next_;
  if (table_node == nullptr || defs_node == nullptr || defs_node->child_ == nullptr) {
    return DB_FAILED;
  }

  std::vector<std::string> primary_keys;
  for (auto def = defs_node->child_; def != nullptr; def = def->next_) {
    if (def->type_ == kNodeColumnList && def->child_ != nullptr) {
      primary_keys = CollectIdentifierList(def->child_);
      break;
    }
  }
  if (primary_keys.size() > 1) {
    std::cout << "Only single-column primary key is supported." << std::endl;
    return DB_FAILED;
  }
  std::set<std::string> primary_set(primary_keys.begin(), primary_keys.end());

  std::vector<Column *> columns;
  std::set<std::string> column_names;
  for (auto def = defs_node->child_; def != nullptr; def = def->next_) {
    if (def->type_ != kNodeColumnDefinition) {
      continue;
    }
    auto name_node = def->child_;
    auto type_node = name_node == nullptr ? nullptr : name_node->next_;
    if (name_node == nullptr || type_node == nullptr || name_node->val_ == nullptr || type_node->val_ == nullptr) {
      for (auto col : columns) delete col;
      return DB_FAILED;
    }
    std::string column_name = name_node->val_;
    if (!column_names.insert(column_name).second) {
      std::cout << "Duplicate column name: " << column_name << std::endl;
      for (auto col : columns) delete col;
      return DB_FAILED;
    }
    if (columns.size() >= 32) {
      std::cout << "A table can contain at most 32 columns." << std::endl;
      for (auto col : columns) delete col;
      return DB_FAILED;
    }

    bool is_primary = primary_set.find(column_name) != primary_set.end();
    bool unique = (def->val_ != nullptr && std::string(def->val_) == "unique") || is_primary;
    bool nullable = !is_primary;
    TypeId type;
    std::string type_name = type_node->val_;
    if (type_name == "int") {
      type = TypeId::kTypeInt;
      columns.emplace_back(new Column(column_name, type, static_cast<uint32_t>(columns.size()), nullable, unique));
    } else if (type_name == "float") {
      type = TypeId::kTypeFloat;
      columns.emplace_back(new Column(column_name, type, static_cast<uint32_t>(columns.size()), nullable, unique));
    } else if (type_name == "char") {
      auto len_node = type_node->child_;
      if (len_node == nullptr || len_node->val_ == nullptr) {
        for (auto col : columns) delete col;
        return DB_FAILED;
      }
      int len = std::stoi(len_node->val_);
      if (len <= 0 || static_cast<uint32_t>(len) > VARCHAR_MAX_LEN) {
        std::cout << "Invalid char length." << std::endl;
        for (auto col : columns) delete col;
        return DB_FAILED;
      }
      columns.emplace_back(new Column(column_name, TypeId::kTypeChar, static_cast<uint32_t>(len),
                                      static_cast<uint32_t>(columns.size()), nullable, unique));
    } else {
      for (auto col : columns) delete col;
      return DB_FAILED;
    }
  }

  for (const auto &primary_key : primary_keys) {
    if (column_names.find(primary_key) == column_names.end()) {
      std::cout << "Primary key column not exists: " << primary_key << std::endl;
      for (auto col : columns) delete col;
      return DB_COLUMN_NAME_NOT_EXIST;
    }
  }

  Schema schema(columns);
  TableInfo *table_info = nullptr;
  auto result = context->GetCatalog()->CreateTable(table_node->val_, &schema, context->GetTransaction(), table_info);
  if (result != DB_SUCCESS) {
    return result;
  }

  for (const auto &column : columns) {
    if (column->IsUnique()) {
      IndexInfo *index_info = nullptr;
      auto status = context->GetCatalog()->CreateIndex(table_node->val_, AutoIndexName(table_node->val_, column->GetName()),
                                                       {column->GetName()}, context->GetTransaction(), index_info,
                                                       "bptree");
      if (status != DB_SUCCESS && status != DB_INDEX_ALREADY_EXIST) {
        return status;
      }
    }
  }
  return DB_SUCCESS;
}

/**
 * TODO: Student Implement
 */
dberr_t ExecuteEngine::ExecuteDropTable(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteDropTable" << std::endl;
#endif
  if (!HasSelectedDatabase(current_db_)) {
    return DB_FAILED;
  }
  if (ast->child_ == nullptr || ast->child_->val_ == nullptr) {
    return DB_FAILED;
  }
  return context->GetCatalog()->DropTable(ast->child_->val_);
}

/**
 * TODO: Student Implement
 */
dberr_t ExecuteEngine::ExecuteShowIndexes(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteShowIndexes" << std::endl;
#endif
  if (!HasSelectedDatabase(current_db_)) {
    return DB_FAILED;
  }
  vector<TableInfo *> tables;
  context->GetCatalog()->GetTables(tables);
  uint32_t table_width = 5;
  uint32_t index_width = 5;
  std::vector<std::pair<std::string, std::string>> rows;
  for (auto table : tables) {
    std::vector<IndexInfo *> indexes;
    context->GetCatalog()->GetTableIndexes(table->GetTableName(), indexes);
    for (auto index : indexes) {
      rows.emplace_back(table->GetTableName(), index->GetIndexName());
      table_width = std::max(table_width, static_cast<uint32_t>(table->GetTableName().size()));
      index_width = std::max(index_width, static_cast<uint32_t>(index->GetIndexName().size()));
    }
  }
  if (rows.empty()) {
    cout << "Empty set (0.00 sec)" << endl;
    return DB_SUCCESS;
  }
  cout << "+" << setfill('-') << setw(table_width + 2) << ""
       << "+" << setw(index_width + 2) << ""
       << "+" << endl;
  cout << "| " << std::left << setfill(' ') << setw(table_width) << "Table"
       << " | " << setw(index_width) << "Index"
       << " |" << endl;
  cout << "+" << setfill('-') << setw(table_width + 2) << ""
       << "+" << setw(index_width + 2) << ""
       << "+" << endl;
  for (const auto &row : rows) {
    cout << "| " << std::left << setfill(' ') << setw(table_width) << row.first << " | " << setw(index_width)
         << row.second << " |" << endl;
  }
  cout << "+" << setfill('-') << setw(table_width + 2) << ""
       << "+" << setw(index_width + 2) << ""
       << "+" << endl;
  return DB_SUCCESS;
}

/**
 * TODO: Student Implement
 */
dberr_t ExecuteEngine::ExecuteCreateIndex(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteCreateIndex" << std::endl;
#endif
  if (!HasSelectedDatabase(current_db_)) {
    return DB_FAILED;
  }
  auto index_node = ast->child_;
  auto table_node = index_node == nullptr ? nullptr : index_node->next_;
  auto keys_node = table_node == nullptr ? nullptr : table_node->next_;
  auto type_node = keys_node == nullptr ? nullptr : keys_node->next_;
  if (index_node == nullptr || table_node == nullptr || keys_node == nullptr || keys_node->child_ == nullptr) {
    return DB_FAILED;
  }
  std::string index_type = "bptree";
  if (type_node != nullptr && type_node->child_ != nullptr && type_node->child_->val_ != nullptr) {
    index_type = type_node->child_->val_;
  }
  IndexInfo *index_info = nullptr;
  return context->GetCatalog()->CreateIndex(table_node->val_, index_node->val_, CollectIdentifierList(keys_node->child_),
                                            context->GetTransaction(), index_info, index_type);
}

/**
 * TODO: Student Implement
 */
dberr_t ExecuteEngine::ExecuteDropIndex(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteDropIndex" << std::endl;
#endif
  if (!HasSelectedDatabase(current_db_)) {
    return DB_FAILED;
  }
  if (ast->child_ == nullptr || ast->child_->val_ == nullptr) {
    return DB_FAILED;
  }
  vector<TableInfo *> tables;
  context->GetCatalog()->GetTables(tables);
  for (auto table : tables) {
    IndexInfo *index_info = nullptr;
    if (context->GetCatalog()->GetIndex(table->GetTableName(), ast->child_->val_, index_info) == DB_SUCCESS) {
      return context->GetCatalog()->DropIndex(table->GetTableName(), ast->child_->val_);
    }
  }
  return DB_INDEX_NOT_FOUND;
}

dberr_t ExecuteEngine::ExecuteTrxBegin(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteTrxBegin" << std::endl;
#endif
  std::cout << "Transaction is not enabled in this MiniSQL build." << std::endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteTrxCommit(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteTrxCommit" << std::endl;
#endif
  std::cout << "Transaction is not enabled in this MiniSQL build." << std::endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteTrxRollback(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteTrxRollback" << std::endl;
#endif
  std::cout << "Transaction is not enabled in this MiniSQL build." << std::endl;
  return DB_SUCCESS;
}

/**
 * TODO: Student Implement
 */
dberr_t ExecuteEngine::ExecuteExecfile(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteExecfile" << std::endl;
#endif
  if (ast->child_ == nullptr || ast->child_->val_ == nullptr) {
    return DB_FAILED;
  }
  std::ifstream file(ast->child_->val_);
  if (!file.is_open()) {
    std::cout << "Cannot open file: " << ast->child_->val_ << std::endl;
    return DB_FAILED;
  }

  std::stringstream buffer;
  buffer << file.rdbuf();
  std::string sql = buffer.str();
  std::string command;
  dberr_t last_result = DB_SUCCESS;
  for (char ch : sql) {
    command.push_back(ch);
    if (ch != ';') {
      continue;
    }
    YY_BUFFER_STATE bp = yy_scan_string(command.c_str());
    if (bp == nullptr) {
      return DB_FAILED;
    }
    yy_switch_to_buffer(bp);
    MinisqlParserInit();
    yyparse();
    if (MinisqlParserGetError()) {
      std::cout << MinisqlParserGetErrorMessage() << std::endl;
      last_result = DB_FAILED;
    } else {
      last_result = Execute(MinisqlGetParserRootNode());
      ExecuteInformation(last_result);
    }
    MinisqlParserFinish();
    yy_delete_buffer(bp);
    command.clear();
    if (last_result == DB_QUIT) {
      return last_result;
    }
  }
  return last_result;
}

/**
 * TODO: Student Implement
 */
dberr_t ExecuteEngine::ExecuteQuit(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteQuit" << std::endl;
#endif
 return DB_QUIT;
}
