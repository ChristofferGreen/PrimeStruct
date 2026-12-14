// The AppKit Open panel in a snapshot run, against the real backend with no window: the driver sets
// PRIMESTRUCT_UI_SNAPSHOT, so nobody can click a panel and it must not be shown. With no PRIMESTRUCT_UI_OPEN_PANEL the panel
// cancels at once; with it, the panel answers with that path. A panel that opened would wait for a person, and the test
// watchdog (docs/guides/TestWatchdog.md) would end the probe for its silence.
//
//   native_ui_open_panel_probe
//
// Exit code 0 when every step passed; otherwise the failed step goes to stderr and the code is 1.

#include "primec/support/ProgressBeat.h"
#include "primec/ui/NativeUi.h"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::fprintf(stderr, "open panel probe: FAILED: %s\n", what.c_str());
    ++failures;
  }
}

} // namespace

int main() {
  check(ps_ui_init("OpenPanelProbe"), "ps_ui_init");
  unsetenv("PRIMESTRUCT_UI_OPEN_PANEL");
  primec::emitProgressBeat("native_ui_open_panel_probe: the panel with no answer");
  check(std::string(ps_ui_open_panel("Open")).empty(), "the panel with no answer returns nothing");
  check(!ps_ui_panel_chosen(), "the panel with no answer is cancelled");
  setenv("PRIMESTRUCT_UI_OPEN_PANEL", "/answered/file.txt", 1);
  primec::emitProgressBeat("native_ui_open_panel_probe: the panel with an answer");
  check(std::string(ps_ui_open_panel("Open")) == "/answered/file.txt",
        "the panel returns its answer");
  check(ps_ui_panel_chosen(), "the panel with an answer is chosen");
  return failures == 0 ? 0 : 1;
}
