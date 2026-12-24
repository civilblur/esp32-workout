#include "history/service/load_training.h"

namespace history {

shared::Result<void> load_training(journal::Journal& journal, TrainingStore& store,
                                   const std::function<journal::WriterId()>& make_writer_id, int32_t* record_count) {
  load_seeds(store);
  int32_t count = 0;
  const auto opened = journal.open(make_writer_id, [&](const journal::Record& record) {
    ++count;
    store.apply(record);
  });
  store.finish_load();
  if (record_count != nullptr) *record_count = count;
  return opened;
}

}  // namespace history
