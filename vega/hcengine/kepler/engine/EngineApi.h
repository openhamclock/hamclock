#pragma once

#include <string>
#include <vector>

struct HcEngineApi {
  int (*hamclock_main)(int ac, char *av[]);
  volatile bool *stop_requested;
  void (**restart_hook)(char *argv[]);
  void (**stop_hook)(void);
  const char *const *hc_version;
  bool (*has_stored_callsign)(const std::string &dataDir);
  std::string (*test_seed_callsign)(const std::string &dataDir, const std::string &call);
  std::vector<std::string> (*first_run_presets)(const std::string &dataDir, const std::string &backend);
  void (*cleanup)();
};

extern "C" const HcEngineApi *hcengine_get_api();
