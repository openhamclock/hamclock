#include "EngineApi.h"
#include "EngineHost.h"
#include "EEPROM.h"

extern int hamclock_main(int ac, char *av[]);
extern volatile bool hamclock_stop_requested;
extern void (*hamclock_restart_hook)(char *argv[]);
extern void (*hamclock_stop_hook)(void);
extern const char *hc_version;

static void engine_cleanup() { EEPROM.end(); }

extern "C" __attribute__((visibility("default"))) const HcEngineApi *hcengine_get_api() {
  static const HcEngineApi api = {
      hamclock_main,
      &hamclock_stop_requested,
      &hamclock_restart_hook,
      &hamclock_stop_hook,
      &hc_version,
      hcengine::hasStoredCallsign,
      hcengine::testSeedCallsign,
      hcengine::firstRunPresets,
      engine_cleanup,
  };
  return &api;
}
