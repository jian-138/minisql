#include "storage/table_iterator.h"

#include "common/macros.h"
#include "storage/table_heap.h"

/**
 * TODO: Student Implement
 */
TableIterator::TableIterator(TableHeap *table_heap, RowId rid, Txn *txn) : table_heap_(table_heap), row_(rid), txn_(txn) {
  if (table_heap_ != nullptr && rid.Get() != INVALID_ROWID.Get()) {
    table_heap_->GetTuple(&row_, txn_);
  }
}

TableIterator::TableIterator(const TableIterator &other)
    : table_heap_(other.table_heap_), row_(other.row_), txn_(other.txn_) {}

TableIterator::~TableIterator() {}

bool TableIterator::operator==(const TableIterator &itr) const {
  return table_heap_ == itr.table_heap_ && row_.GetRowId() == itr.row_.GetRowId();
}

bool TableIterator::operator!=(const TableIterator &itr) const {
  return !(*this == itr);
}

const Row &TableIterator::operator*() {
  return row_;
}

Row *TableIterator::operator->() {
  return &row_;
}

TableIterator &TableIterator::operator=(const TableIterator &itr) noexcept {
  if (this != &itr) {
    table_heap_ = itr.table_heap_;
    row_ = itr.row_;
    txn_ = itr.txn_;
  }
  return *this;
}

// ++iter
TableIterator &TableIterator::operator++() {
  if (table_heap_ == nullptr || row_.GetRowId().Get() == INVALID_ROWID.Get()) {
    return *this;
  }

  RowId cur_rid = row_.GetRowId();
  auto page = reinterpret_cast<TablePage *>(table_heap_->buffer_pool_manager_->FetchPage(cur_rid.GetPageId()));
  if (page == nullptr) {
    row_ = Row(INVALID_ROWID);
    return *this;
  }

  RowId next_rid;
  bool found = page->GetNextTupleRid(cur_rid, &next_rid);
  page_id_t next_page_id = page->GetNextPageId();
  table_heap_->buffer_pool_manager_->UnpinPage(cur_rid.GetPageId(), false);

  while (!found && next_page_id != INVALID_PAGE_ID) {
    auto next_page = reinterpret_cast<TablePage *>(table_heap_->buffer_pool_manager_->FetchPage(next_page_id));
    if (next_page == nullptr) {
      break;
    }
    found = next_page->GetFirstTupleRid(&next_rid);
    page_id_t following_page_id = next_page->GetNextPageId();
    table_heap_->buffer_pool_manager_->UnpinPage(next_page_id, false);
    if (found) {
      break;
    }
    next_page_id = following_page_id;
  }

  if (found) {
    row_.destroy();
    row_.SetRowId(next_rid);
    table_heap_->GetTuple(&row_, txn_);
  } else {
    row_ = Row(INVALID_ROWID);
  }
  return *this;
}

// iter++
TableIterator TableIterator::operator++(int) {
  TableIterator old(*this);
  ++(*this);
  return old;
}
