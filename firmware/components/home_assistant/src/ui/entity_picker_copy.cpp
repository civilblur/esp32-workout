// make_entity_picker_view, to_entity_state_text, to_failed_load: see home_assistant/ui/entity_picker_view.h.
#include <algorithm>
#include <array>
#include <string>

#include "copy/copy.h"
#include "home_assistant/model/entity_filter.h"
#include "home_assistant/ui/entity_picker_view.h"

namespace home_assistant {
namespace {

using copy::CopyId;

std::string get_words(CopyId id) { return std::string(copy::get_copy(id, copy::Language::en)); }

// A domain segment: its word and the domains it lists (BUTTON: both button domains, UX finding 9). A domain not here
// gets no segment of its own; ALL lists it.
struct DomainKind {
  CopyId label;
  std::array<std::string_view, 2> domains;
};
constexpr std::array<DomainKind, 4> kDomainKinds{{
    {CopyId::picker_script, {"script", {}}},
    {CopyId::picker_scene, {"scene", {}}},
    {CopyId::picker_automation, {"automation", {}}},
    {CopyId::picker_button, {"button", "input_button"}},
}};

// The media player picker's segments, in this order (owner, NERV OS).
constexpr std::array<CopyId, 3> kPlayerStateLabels{CopyId::picker_all, CopyId::picker_active,
                                                   CopyId::picker_available};
constexpr std::array<PlayerStateFilter, 3> kPlayerStates{PlayerStateFilter::all, PlayerStateFilter::active,
                                                         PlayerStateFilter::available};

bool is_in_kind(const DomainKind& kind, std::string_view domain) {
  return !domain.empty() && std::ranges::find(kind.domains, domain) != kind.domains.end();
}

const DomainKind* find_kind(std::string_view domain) {
  const auto found = std::ranges::find_if(kDomainKinds, [domain](const DomainKind& kind) { return is_in_kind(kind, domain); });
  return found == kDomainKinds.end() ? nullptr : &*found;
}

// The kinds that have options, in the order of the spec's domains: one segment each after ALL.
std::vector<const DomainKind*> get_present_kinds(const PickerSpec& spec, std::span<const EntityOption> options) {
  std::vector<const DomainKind*> kinds;
  for (std::string_view domain : make_option_domains(options, spec.domains)) {
    const DomainKind* kind = find_kind(domain);
    if (kind != nullptr && std::ranges::find(kinds, kind) == kinds.end()) kinds.push_back(kind);
  }
  return kinds;
}

struct Segments {
  std::vector<std::string> labels;          // empty: no segments
  const DomainKind* kind = nullptr;         // the chosen domain segment; nullptr: ALL
  PlayerStateFilter player = PlayerStateFilter::all;
  size_t selected = 0;
};

Segments make_segments(const PickerSpec& spec, const PickerEntry& entry) {
  Segments segments;
  if (entry.load != PickerLoad::loaded || entry.is_typing || entry.options.empty()) return segments;
  if (spec.has_player_state_filter) {
    for (CopyId label : kPlayerStateLabels) segments.labels.push_back(get_words(label));
    segments.selected = entry.segment < kPlayerStates.size() ? entry.segment : 0;
    segments.player = kPlayerStates[segments.selected];
    return segments;
  }
  const std::vector<const DomainKind*> kinds = get_present_kinds(spec, entry.options);
  if (kinds.size() < 2) return segments;
  segments.labels.push_back(get_words(CopyId::picker_all));
  for (const DomainKind* kind : kinds) segments.labels.push_back(get_words(kind->label));
  segments.selected = entry.segment <= kinds.size() ? entry.segment : 0;
  if (segments.selected > 0) segments.kind = kinds[segments.selected - 1];
  return segments;
}

}  // namespace

std::string_view to_entity_state_text(std::string_view state) {
  struct StateWord {
    std::string_view state;
    CopyId words;
  };
  static constexpr std::array<StateWord, 9> kStateWords{{
      {"on", CopyId::ha_state_on},
      {"off", CopyId::ha_state_off},
      {"playing", CopyId::ha_state_playing},
      {"paused", CopyId::ha_state_paused},
      {"idle", CopyId::ha_state_idle},
      {"standby", CopyId::ha_state_standby},
      {"buffering", CopyId::ha_state_buffering},
      {"unavailable", CopyId::ha_state_unavailable},
      {"unknown", CopyId::ha_state_unknown},
  }};
  const auto found = std::ranges::find(kStateWords, state, &StateWord::state);
  return found == kStateWords.end() ? std::string_view{} : copy::get_copy(found->words, copy::Language::en);
}

PickerLoad to_failed_load(shared::Error error) {
  if (error == shared::Error::auth_rejected) return PickerLoad::logged_out;
  return error == shared::Error::too_large ? PickerLoad::too_large : PickerLoad::failed;
}

EntityPickerView make_entity_picker_view(const PickerSpec& spec, const PickerEntry& entry) {
  EntityPickerView view;
  view.title = spec.title;
  view.intro = spec.intro;
  view.search_placeholder = get_words(CopyId::search);
  view.search_text = entry.search_text;
  if (!entry.search_text.empty()) view.clear_text = get_words(CopyId::picker_clear);
  view.is_multi = spec.is_multi;
  if (spec.pinned_label) {
    view.pinned_label = *spec.pinned_label;
    view.pinned_detail = spec.pinned_detail;
    view.is_pinned_selected = spec.is_multi ? entry.ticked_ids.empty() : !entry.selected_id.has_value();
  }
  const bool is_full = spec.is_multi && spec.max_ticked > 0 && entry.ticked_ids.size() >= spec.max_ticked;
  if (is_full) view.full_line = spec.full_line;

  switch (entry.load) {
    case PickerLoad::loading:
      view.notice = get_words(CopyId::picker_loading);
      return view;
    case PickerLoad::failed:
      view.notice = get_words(CopyId::ha_cant_reach);
      view.is_notice_warn = true;
      view.action = EntityPickerView::Action::try_again;
      view.action_text = get_words(CopyId::try_again);
      return view;
    case PickerLoad::too_large:
      view.has_search = false;  // nothing was loaded to search
      view.notice = get_words(CopyId::picker_too_many);
      view.is_notice_warn = true;
      view.action = EntityPickerView::Action::try_again;
      view.action_text = get_words(CopyId::try_again);
      return view;
    case PickerLoad::logged_out:
      view.has_search = false;
      view.notice = get_words(CopyId::picker_log_in_first);
      view.action = EntityPickerView::Action::log_in;
      view.action_text = get_words(CopyId::ha_log_in);
      return view;
    case PickerLoad::loaded:
      break;
  }
  if (entry.options.empty()) {
    view.has_search = false;
    view.notice = get_words(CopyId::picker_empty);
    return view;
  }

  const Segments segments = make_segments(spec, entry);
  view.segments = segments.labels;
  view.selected_segment = segments.selected;
  const EntityFilter filter{.search_text = entry.search_text, .domain = {}, .player_state = segments.player};
  const auto is_shown = [&](const EntityOption& option) {
    return is_option_matching(option, filter) &&
           (segments.kind == nullptr || is_in_kind(*segments.kind, get_entity_domain(option.entity_id)));
  };
  const auto is_selected = [&](const EntityOption& option) {
    if (spec.is_multi) return std::ranges::find(entry.ticked_ids, std::string_view(option.entity_id)) != entry.ticked_ids.end();
    return entry.selected_id == std::string_view(option.entity_id);
  };
  const auto make_row = [&](size_t index) {
    const EntityOption& option = entry.options[index];
    return PickerRow{.name = std::string(option.name),
                     .entity_id = std::string(option.entity_id),
                     .state_text = !spec.shows_states || (spec.is_state_shown && !spec.is_state_shown(option.entity_id))
                                       ? std::string()
                                   : spec.to_state_text ? spec.to_state_text(option.state)
                                                        : std::string(to_entity_state_text(option.state)),
                     .is_selected = is_selected(option),
                     .is_dim = is_full && !is_selected(option),
                     .option_index = index};
  };
  for (size_t index = 0; index < entry.options.size(); ++index) {
    if (!is_shown(entry.options[index])) continue;
    if (view.rows.size() == kPickerRowsMax) {
      view.more_text = get_words(CopyId::picker_search_for_more);
      // The chosen entity is always shown: past the window, it takes the last row.
      if (!std::ranges::any_of(view.rows, &PickerRow::is_selected)) {
        for (size_t rest = index; rest < entry.options.size(); ++rest) {
          if (is_selected(entry.options[rest]) && is_shown(entry.options[rest])) {
            view.rows.back() = make_row(rest);
            break;
          }
        }
      }
      break;
    }
    view.rows.push_back(make_row(index));
  }
  // The search found the pinned row: that is a match, no "Nothing matches" under it.
  const bool is_pinned_found =
      !view.pinned_label.empty() && !entry.search_text.empty() &&
      is_lead_matching(view.pinned_label, {.search_text = entry.search_text, .domain = {}, .player_state = {}});
  if (view.rows.empty() && !is_pinned_found) view.notice = get_words(CopyId::picker_nothing_matches);
  return view;
}

}  // namespace home_assistant
