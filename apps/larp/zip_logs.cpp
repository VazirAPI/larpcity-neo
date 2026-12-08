#include "zip_logs.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace larp::app {
namespace {
namespace fs = std::filesystem;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
constexpr std::uintmax_t kFileLimit = 64 * 1024 * 1024;
constexpr std::uintmax_t kTotalLimit = 256 * 1024 * 1024;

std::string utf8(const fs::path& path) {
  const auto s = path.generic_u8string();
  return {s.begin(), s.end()};
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }
bool equal_fold(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
      [](char x, char y) { return lower(x) == lower(y); });
}

std::string sanitize(std::string text, std::string_view username) {
  if (username.size() < 2) return text;
  for (const std::string prefix : {std::string("c:\\users\\"), std::string("c:/users/")}) {
    const auto pattern = prefix + std::string(username);
    for (std::size_t pos = 0; pos + pattern.size() <= text.size();) {
      const auto end = pos + pattern.size();
      // Do not redact a different user's longer name (Alice2).
      if (equal_fold(std::string_view(text).substr(pos, pattern.size()), pattern) &&
          (end == text.size() || std::string_view("\\/\"' \r\n\t),;:]}>").find(text[end]) != std::string_view::npos)) {
        text.replace(pos + prefix.size(), username.size(), "<user>");
        pos += prefix.size() + 6;
      } else {
        ++pos;
      }
    }
  }
  return text;
}

// All fields are explicitly little endian; Store ZIP requires no codec/library.
void word(std::ostream& out, u16 value) {
  out.put(static_cast<char>(value)); out.put(static_cast<char>(value >> 8));
}
void dword(std::ostream& out, u32 value) {
  word(out, static_cast<u16>(value)); word(out, static_cast<u16>(value >> 16));
}
u32 crc32(std::string_view data) {
  u32 crc = 0xffffffff;
  for (unsigned char c : data) {
    crc ^= c;
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
struct Entry {
  std::string name;
  std::string data;
  u32 crc;
  u32 offset = 0;
};
bool regular(const fs::path& path) {
  std::error_code ec;
  return fs::is_regular_file(fs::symlink_status(path, ec));
}
bool directory(const fs::path& path) {
  std::error_code ec;
  return fs::is_directory(fs::symlink_status(path, ec));
}
std::vector<fs::path> children(const fs::path& dir) {
  std::vector<fs::path> paths;
  if (!directory(dir)) return paths;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    paths.push_back(it->path());
  std::sort(paths.begin(), paths.end());
  return paths;
}
}  // namespace

std::expected<fs::path, std::string> zip_logs(const fs::path& bin_dir, const fs::path& data_dir,
                                            std::string_view username, std::ostream& output) {
  const fs::path root = bin_dir.parent_path().empty() ? bin_dir : bin_dir.parent_path();
  std::vector<Entry> entries;
  std::uintmax_t total = 0;
  std::string error;
  const auto add = [&](const std::string& name, const fs::path& path) {
    if (!regular(path) || !error.empty()) return;
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec) { error = "reading " + utf8(path) + ": " + ec.message(); return; }
    if (size > kFileLimit || size + total > kTotalLimit || name.size() > 65535 || entries.size() >= 65535) {
      error = "diagnostic archive size limit exceeded: " + utf8(path); return;
    }
    std::ifstream in(path, std::ios::binary);
    std::string data(static_cast<std::size_t>(size), '\0');
    if (!in.read(data.data(), static_cast<std::streamsize>(size))) {
      error = "reading " + utf8(path); return;
    }
    data = sanitize(std::move(data), username);
    if (data.size() > kFileLimit || data.size() + total > kTotalLimit) {
      error = "diagnostic archive size limit exceeded after redaction: " + utf8(path); return;
    }
    total += data.size();
    const auto crc = crc32(data);
    entries.push_back({name, std::move(data), crc});
  };
  for (const auto& [dir, prefix] : std::vector<std::pair<fs::path, std::string>>{
           {root / "logs", "logs/"}, {bin_dir / "logs", "bin/logs/"}}) {
    for (const auto& path : children(dir))
      if (equal_fold(utf8(path.extension()), ".log")) add(prefix + utf8(path.filename()), path);
  }
  for (const auto name : {"options.ini", "controls.ini"}) add(name, root / name);
  const auto data_root = data_dir.empty() ? root / "data" : data_dir;
  for (const auto& dir : children(data_root)) {
    if (!directory(dir)) continue;
    for (const auto name : {"crashes.log", "settings.ini"})
      add("data/" + utf8(dir.filename()) + "/" + name, dir / name);
  }
  if (!error.empty()) return std::unexpected(error);
  const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
  const auto destination = (directory(root / "logs") ? root / "logs" : root) /
      ("larp-logs-" + std::to_string(stamp) + ".zip");
  std::ofstream out(destination, std::ios::binary | std::ios::out | std::ios::noreplace);
  if (!out) return std::unexpected("creating " + utf8(destination));
  u32 offset = 0;
  for (auto& entry : entries) {
    entry.offset = offset;
    dword(out, 0x04034b50); word(out, 20); word(out, 0x800); word(out, 0);
    word(out, 0); word(out, 33); // 1980-01-01
    dword(out, entry.crc);
    dword(out, static_cast<u32>(entry.data.size())); dword(out, static_cast<u32>(entry.data.size()));
    word(out, static_cast<u16>(entry.name.size())); word(out, 0);
    out.write(entry.name.data(), static_cast<std::streamsize>(entry.name.size()));
    out.write(entry.data.data(), static_cast<std::streamsize>(entry.data.size()));
    offset += static_cast<u32>(30 + entry.name.size() + entry.data.size());
  }
  const auto central_offset = offset;
  for (const auto& entry : entries) {
    dword(out, 0x02014b50); word(out, 20); word(out, 20); word(out, 0x800); word(out, 0);
    word(out, 0); word(out, 33); dword(out, entry.crc);
    dword(out, static_cast<u32>(entry.data.size())); dword(out, static_cast<u32>(entry.data.size()));
    word(out, static_cast<u16>(entry.name.size())); word(out, 0); word(out, 0);
    word(out, 0); word(out, 0); dword(out, 0); dword(out, entry.offset);
    out.write(entry.name.data(), static_cast<std::streamsize>(entry.name.size()));
    offset += static_cast<u32>(46 + entry.name.size());
  }
  dword(out, 0x06054b50); word(out, 0); word(out, 0);
  word(out, static_cast<u16>(entries.size())); word(out, static_cast<u16>(entries.size()));
  dword(out, offset - central_offset); dword(out, central_offset); word(out, 0);
  out.close();
  if (!out) {
    std::error_code ec;
    fs::remove(destination, ec);
    return std::unexpected("writing " + utf8(destination));
  }
  for (const auto& entry : entries) output << "in the zip: " << entry.name << '\n';
  if (entries.empty()) output << "No log files found yet.\n";
  output << "Logs zipped (Windows username stripped): " << utf8(destination) << '\n';
  return destination;
}

int zip_logs_command() {
#ifdef _WIN32
  std::wstring exe(32768, L'\0');
  const auto size = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
  if (size == 0 || size >= exe.size()) { std::cerr << "Error: locating larp.exe\n"; return 1; }
  exe.resize(size);
  const auto env = [](const wchar_t* name) {
    const auto n = GetEnvironmentVariableW(name, nullptr, 0);
    std::wstring value(n, L'\0');
    if (n) {
      const auto actual = GetEnvironmentVariableW(name, value.data(), n);
      if (actual < n) value.resize(actual); else value.clear();
    }
    return value;
  };
  const auto result = zip_logs(fs::path(exe).parent_path(), fs::path(env(L"LARP_DATA_DIR")),
                               utf8(fs::path(env(L"USERNAME"))), std::cout);
  if (!result) { std::cerr << "Error: " << result.error() << '\n'; return 1; }
  return 0;
#else
  std::cerr << "Error: executable discovery is only supported on Windows\n";
  return 1;
#endif
}
}  // namespace larp::app
