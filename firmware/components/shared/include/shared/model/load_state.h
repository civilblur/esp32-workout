#pragma once
// Where a list that SL fills stands (GLOSSARY "Load state"): the stop search, the line choice and the transfer
// choice. Pure: the screens turn it into a spinner, the list, a "nothing found" line or "SL svarar inte".
namespace shared {

enum class LoadState {
  loading,  // asked, no answer yet
  ready,    // answered, with something to show
  empty,    // answered with nothing
  failed,   // no answer (SL not answering, no Wi-Fi)
};

}  // namespace shared
