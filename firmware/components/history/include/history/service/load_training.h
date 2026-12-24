#pragma once
// The start's one read of the training data.
#include <cstdint>
#include <functional>

#include "history/service/training_store.h"
#include "journal/service/journal.h"
#include "shared/model/error.h"

namespace history {

// The seeds, then the journal opened (Journal::open: once per start) with every record applied, then finish_load.
// On an error the journal stays unavailable and the store holds the seeds and the records read before it.
// make_writer_id: for a journal that has no writer yet. record_count: how many records the journal handed over.
shared::Result<void> load_training(journal::Journal& journal, TrainingStore& store,
                                   const std::function<journal::WriterId()>& make_writer_id,
                                   int32_t* record_count = nullptr);

}  // namespace history
