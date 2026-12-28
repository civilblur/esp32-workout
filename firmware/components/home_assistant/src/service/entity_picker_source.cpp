// EntityPickerSource: see home_assistant/service/entity_picker_source.h.
#include "home_assistant/service/entity_picker_source.h"

#include <algorithm>
#include <utility>

#include "home_assistant/model/entity_domains.h"

namespace home_assistant {
namespace {

bool is_notify(std::span<const std::string_view> domains) {
  return domains.size() == 1 && domains.front() == kNotifyDomain;
}

}  // namespace

void EntityPickerSource::fetch(const PickerSpec& spec, EntityOptionsCallback on_done) {
  const bool is_notify_list = is_notify(spec.domains);
  // The domains are static text (entity_domains.h); the reply may come after the spec has gone.
  std::vector<std::string_view> domains(spec.domains.begin(), spec.domains.end());
  connection_.fetch_resource(
      is_notify_list ? "/api/services" : "/api/states", kStatesMaxBytes,
      [is_notify_list, domains = std::move(domains), keep = spec.keep, to_name = spec.to_name,
       on_done = std::move(on_done)](shared::Result<std::vector<uint8_t>> body) {
        if (!body) {
          on_done(std::unexpected(body.error()));
          return;
        }
        // Parsed in place, once; the body goes when this returns.
        const std::string_view text(reinterpret_cast<const char*>(body->data()), body->size());
        shared::Result<std::vector<EntityOption>> options =
            is_notify_list ? parse_notify_options(text) : parse_entity_options(text, domains);
        body->clear();
        body->shrink_to_fit();
        if (options && keep) {
          std::erase_if(*options, [&keep](const EntityOption& option) { return !keep(option); });
        }
        if (options && to_name) {
          for (EntityOption& option : *options) option.name = to_name(option);
          sort_options_by_name(*options);
        }
        on_done(std::move(options));
      });
}

}  // namespace home_assistant
