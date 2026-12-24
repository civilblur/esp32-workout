#pragma once
// The safe start (GLOSSARY "Safe start"): the one screen after 3 crashes in a row. Nothing is saved or changed; one tap
// on "Starta igen" (or 30 min later) tries again.
#include <functional>

#include "copy/language.h"

namespace app {

struct SafeStartView {
  copy::LanguageMode language;
};

// Builds and loads the safe start screen: an error symbol, the heading "Skärmen startade om flera gånger", "Dina
// inställningar är sparade." under it and the filled button "Starta igen", which calls on_retry.
void open_safe_start(const SafeStartView& view, std::function<void()> on_retry);

}  // namespace app
