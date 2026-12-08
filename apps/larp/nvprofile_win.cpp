// Load the installed NVIDIA driver only from System32, never the game directory.
#include <windows.h>

#include <cstdio>
#include <iostream>

#include "nvprofile.h"
namespace larp::app::nvprofile {
namespace {
struct Driver {
  HMODULE module = nullptr;
  i32 (*unload)() = nullptr;
  bool initialized = false;
  Driver() = default;
  Driver(const Driver&) = delete;
  Driver& operator=(const Driver&) = delete;
  ~Driver() {
    if (initialized && unload) unload();
    if (module) FreeLibrary(module);
  }
};
}  // namespace
int run(const NvProfileArgs& args, std::string_view own) {
  Driver driver;
  driver.module = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!driver.module) {
    std::fputs("Error: nvapi64.dll is not on this PC: no NVIDIA driver, nothing to do\n", stderr);
    return 1;
  }
  using Query = void* (*)(u32);
  // FARPROC is the Windows loader's generic function pointer; NVIDIA supplies the ABI above.
#pragma warning(push)
#pragma warning(disable : 4191)
  auto query = reinterpret_cast<Query>(GetProcAddress(driver.module, "nvapi_QueryInterface"));
#pragma warning(pop)
  if (!query) {
    std::fputs("Error: nvapi64.dll has no nvapi_QueryInterface\n", stderr);
    return 1;
  }
  auto initialize = reinterpret_cast<i32 (*)()>(query(0x0150E828));
  driver.unload = reinterpret_cast<i32 (*)()>(query(0xD22BDD7E));
  if (!initialize) {
    std::fputs("Error: driver does not give NvAPI_Initialize\n", stderr);
    return 1;
  }
  if (auto code = initialize()) {
    std::fprintf(stderr, "Error: NvAPI_Initialize failed (%d): no NVIDIA card in use?\n", code);
    return 1;
  }
  driver.initialized = true;
  Api api{};
#define DRS(member, id, label)                                                   \
  api.member = reinterpret_cast<decltype(api.member)>(query(id));                \
  if (!api.member) {                                                             \
    std::fprintf(stderr, "Error: this NVIDIA driver does not give %s\n", label); \
    return 1;                                                                    \
  }
  DRS(create_session, 0x0694D52E, "NvAPI_DRS_CreateSession")
  DRS(destroy_session, 0xDAD9CFF8, "NvAPI_DRS_DestroySession")
  DRS(load_settings, 0x375DBD6B, "NvAPI_DRS_LoadSettings")
  DRS(save_settings, 0xFCBC7E14, "NvAPI_DRS_SaveSettings")
  DRS(find_profile, 0x7E4A9A0B, "NvAPI_DRS_FindProfileByName")
  DRS(create_profile, 0xCC176068, "NvAPI_DRS_CreateProfile")
  DRS(delete_profile, 0x17093206, "NvAPI_DRS_DeleteProfile")
  DRS(create_application, 0x4347A9DE, "NvAPI_DRS_CreateApplication")
  DRS(find_application, 0xEEE566B2, "NvAPI_DRS_FindApplicationByName")
  DRS(set_setting, 0x577DD202, "NvAPI_DRS_SetSetting")
  DRS(get_setting, 0x73BF8338, "NvAPI_DRS_GetSetting")
  DRS(get_profile_info, 0x61CD6FD6, "NvAPI_DRS_GetProfileInfo")
#undef DRS
  const auto names = exe_names(own, args.exes);
  const auto result = execute(api, args, names, std::cout);
  if (!result) {
    std::fprintf(stderr, "Error: %s\n", result.error().c_str());
    return 1;
  }
  return 0;
}
}  // namespace larp::app::nvprofile
