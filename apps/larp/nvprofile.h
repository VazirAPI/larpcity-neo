// NVIDIA DRS ABI, ported from Darner/Rust nvprofile.rs (GPL-3.0-or-later).
#pragma once
#include <ostream>

#include "cli.h"
namespace larp::app::nvprofile {
constexpr u32 shader_heap_setting = 0x001ABC0F;
constexpr char16_t profile_name[] = u"Larp (shader heap)";
using Unicode = char16_t[2048];
using Handle = void*;
struct Profile {
  u32 version;
  Unicode name;
  u32 gpu_support, predefined, apps, settings;
};
struct Application {
  u32 version, predefined;
  Unicode name, friendly, launcher;
};
struct Setting {
  u32 version;
  Unicode name;
  u32 id, kind, location, current_predefined, predefined_valid;
  u8 predefined[4100], current[4100];
};
static_assert(sizeof(Profile) == 4116);
static_assert(sizeof(Application) == 12296);
static_assert(sizeof(Setting) == 12320);
struct Api {
  i32 (*create_session)(Handle*);
  i32 (*destroy_session)(Handle);
  i32 (*load_settings)(Handle);
  i32 (*save_settings)(Handle);
  i32 (*find_profile)(Handle, const char16_t*, Handle*);
  i32 (*create_profile)(Handle, Profile*, Handle*);
  i32 (*delete_profile)(Handle, Handle);
  i32 (*create_application)(Handle, Handle, Application*);
  i32 (*find_application)(Handle, const char16_t*, Handle*, Application*);
  i32 (*set_setting)(Handle, Handle, Setting*);
  i32 (*get_setting)(Handle, Handle, u32, Setting*);
  i32 (*get_profile_info)(Handle, Handle, Profile*);
};
std::vector<std::string> exe_names(std::string_view own, std::span<const std::string> extras);
// Injected DRS entry points allow exercising persistence/error paths without a driver.
std::expected<void, std::string> execute(const Api&, const NvProfileArgs&, std::span<const std::string> names,
                                         std::ostream&);
int run(const NvProfileArgs&, std::string_view own);
}  // namespace larp::app::nvprofile
