// NVIDIA DRS workflow, ported from Darner/Rust nvprofile.rs (GPL-3.0-or-later).
#include "nvprofile.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <format>
namespace larp::app::nvprofile {
namespace {
auto failure(std::string_view call, i32 status) { return std::unexpected(std::format("{} failed ({})", call, status)); }
std::string lower(std::string_view s) {
  std::string out(s);
  for (char& c : out)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
  return out;
}
std::expected<std::u16string, std::string> unicode(std::string_view s) {
  if (s.find('\0') != std::string_view::npos || s.size() > 8192) return std::unexpected("invalid executable name");
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0 || n >= 2048)
    return std::unexpected("executable name must be valid UTF-8 and shorter than 2048 UTF-16 units");
  std::wstring wide(static_cast<usize>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), wide.data(), n);
  return std::u16string(wide.begin(), wide.end());
}
std::string utf8(const Unicode& s) {
  usize n = 0;
  while (n < 2048 && s[n]) ++n;
  auto* wide = reinterpret_cast<const wchar_t*>(s);
  const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide, static_cast<int>(n), nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<usize>(bytes), '\0');
  if (bytes) WideCharToMultiByte(CP_UTF8, 0, wide, static_cast<int>(n), out.data(), bytes, nullptr, nullptr);
  return out;
}
template <class T>
T structure() {
  T out{};
  out.version = sizeof(T) | 0x10000;
  return out;
}
struct Session {
  const Api& api;
  Handle handle;
  ~Session() { api.destroy_session(handle); }
};
}  // namespace
std::vector<std::string> exe_names(std::string_view own, std::span<const std::string> extras) {
  std::vector<std::string> names;
  auto add = [&](std::string_view name) {
    if (auto pos = name.find_last_of("/\\"); pos != std::string_view::npos) name.remove_prefix(pos + 1);
    const auto first = name.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return;
    name = name.substr(first, name.find_last_not_of(" \t\r\n") - first + 1);
    std::string item(name);
    if (!lower(item).ends_with(".exe")) item += ".exe";
    for (const auto& existing : names)
      if (lower(existing) == lower(item)) return;
    names.push_back(std::move(item));
  };
  add("larp.exe");
  add(own);
  for (const auto& extra : extras) add(extra);
  return names;
}
std::expected<void, std::string> execute(const Api& api, const NvProfileArgs& args, std::span<const std::string> names,
                                         std::ostream& out) {
  // Match Rust: removal takes precedence if both options are given.
  if (!args.remove && args.mb && *args.mb != 1024 && *args.mb != 2048) return std::unexpected("--mb: use 1024 or 2048");
  std::vector<std::u16string> encoded;
  if (!args.remove)
    for (const auto& name : names) {
      auto s = unicode(name);
      if (!s) return std::unexpected(s.error());
      encoded.push_back(std::move(*s));
    }
  Handle session{};
  if (auto code = api.create_session(&session)) return failure("NvAPI_DRS_CreateSession", code);
  Session guard{api, session};
  if (auto code = api.load_settings(session)) return failure("NvAPI_DRS_LoadSettings", code);
  auto save = [&]() -> std::expected<void, std::string> {
    auto code = api.save_settings(session);
    if (code == -137)
      return std::unexpected(
          "the driver refused to save: run this from an administrator prompt (Run as administrator)");
    if (code) return failure("NvAPI_DRS_SaveSettings", code);
    return {};
  };
  Handle ours{};
  if (args.remove || args.mb) {
    const auto code = api.find_profile(session, profile_name, &ours);
    if (code != 0 && code != -163) return failure("NvAPI_DRS_FindProfileByName", code);
    if (code == -163) ours = nullptr;
  }
  if (args.remove) {
    if (!ours) {
      out << "there is no profile \"Larp (shader heap)\": nothing to remove\n";
      return {};
    }
    if (auto code = api.delete_profile(session, ours)) return failure("NvAPI_DRS_DeleteProfile", code);
    if (auto result = save(); !result) return result;
    out << "removed the profile \"Larp (shader heap)\"; the driver's own settings apply again\n";
    return {};
  }
  auto set_heap = [&](Handle profile) -> std::expected<void, std::string> {
    auto s = structure<Setting>();
    s.id = shader_heap_setting;
    u32 bytes = *args.mb << 20;
    std::memcpy(s.current, &bytes, 4);
    if (auto code = api.set_setting(session, profile, &s)) return failure("NvAPI_DRS_SetSetting", code);
    return {};
  };
  if (args.mb) {
    // Validate every association before staging any profile or setting change.
    // An unrelated user profile has no restore path through --remove.
    for (const auto& name : encoded) {
      Handle existing{};
      auto application = structure<Application>();
      const auto code = api.find_application(session, name.c_str(), &existing, &application);
      if (code != 0 && code != -166) return failure("NvAPI_DRS_FindApplicationByName", code);
      if (code == 0 && existing != ours)
        return std::unexpected("an executable belongs to another NVIDIA profile; refusing to modify it (no changes saved)");
    }
    if (!ours) {
      auto p = structure<Profile>();
      std::copy(std::begin(profile_name), std::end(profile_name), p.name);
      if (auto code = api.create_profile(session, &p, &ours)) return failure("NvAPI_DRS_CreateProfile", code);
    }
    if (auto result = set_heap(ours); !result) return result;
  }
  for (usize i = 0; i < names.size(); ++i) {
    Handle profile{};
    auto app = structure<Application>();
    const auto code = api.find_application(session, encoded[i].c_str(), &profile, &app);
    if (code != 0 && code != -166) return failure("NvAPI_DRS_FindApplicationByName", code);
    if (code == -166) {
      if (!args.mb) {
        out << names[i] << ": in no profile, shader heap not set (the driver's 512 MiB)\n";
        continue;
      }
      // Failed NvAPI calls do not promise to preserve their output buffers.
      app = structure<Application>();
      std::copy(encoded[i].begin(), encoded[i].end(), app.name);
      std::copy(encoded[i].begin(), encoded[i].end(), app.friendly);
      if (auto error = api.create_application(session, ours, &app))
        return failure("NvAPI_DRS_CreateApplication", error);
      out << names[i] << ": added to \"Larp (shader heap)\"\n";
      continue;
    }
    auto p = structure<Profile>();
    if (auto error = api.get_profile_info(session, profile, &p)) return failure("NvAPI_DRS_GetProfileInfo", error);
    const auto name = utf8(p.name);
    if (args.mb) {
      if (profile == ours)
        out << names[i] << ": already in \"Larp (shader heap)\"\n";
      else {
        return std::unexpected("an executable's NVIDIA profile association changed; no changes saved");
      }
    } else {
      auto s = structure<Setting>();
      const auto error = api.get_setting(session, profile, shader_heap_setting, &s);
      if (error != 0 && error != -160) return failure("NvAPI_DRS_GetSetting", error);
      out << names[i] << ": profile \"" << name << "\", shader heap ";
      if (error == -160)
        out << "not set (the driver's 512 MiB)\n";
      else {
        u32 bytes;
        std::memcpy(&bytes, s.current, 4);
        out << std::format("{} MiB (0x{:08X})\n", bytes >> 20, bytes);
      }
    }
  }
  if (args.mb) {
    if (auto result = save(); !result) return result;
    out << "shader heap set to " << *args.mb
        << " MiB. Start the game again for it to apply; `larp nv-profile --remove` takes it away.\n";
  }
  return {};
}
}  // namespace larp::app::nvprofile
