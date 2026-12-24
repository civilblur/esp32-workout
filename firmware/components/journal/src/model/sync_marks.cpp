#include "journal/model/sync_marks.h"

namespace journal {

bool is_db_id(std::string_view text) {
  return text.size() <= 64 && text.find_first_not_of("0123456789abcdef") == std::string_view::npos;
}

}  // namespace journal
