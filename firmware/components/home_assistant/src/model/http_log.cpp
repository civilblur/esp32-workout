// get_logged_path: see home_assistant/model/http_log.h.
#include "home_assistant/model/http_log.h"

namespace home_assistant {

std::string get_logged_path(const HttpRequest& request) {
  if (!request.log_path.empty()) return request.log_path;
  const std::string_view url = request.url;
  const size_t scheme_end = url.find("//");
  const size_t path_start = url.find('/', scheme_end == std::string_view::npos ? 0 : scheme_end + 2);
  if (path_start == std::string_view::npos) return {};
  const std::string_view path = url.substr(path_start);
  return std::string(path.substr(0, path.find('?')));
}

}  // namespace home_assistant
