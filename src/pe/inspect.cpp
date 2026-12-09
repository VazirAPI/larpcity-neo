#include "larp/pe/inspect.h"

#include <cstring>
#include <format>

#include "larp/core/hash.h"
namespace larp::pe {
namespace {
std::string_view subsystem(u16 value) {
  switch (value) {
    case 2:
      return "windows-gui";
    case 3:
      return "windows-cui";
    case 14:
      return "xbox";
    case 17:
      return "xbox-code-catalog";
    default:
      return "other";
  }
}
}  // namespace
void inspect_summary(const ImageInfo& info, std::span<const u8> bytes, std::string_view label, bool list_imports,
                     bool list_exports, std::ostream& out) {
  out << "file           " << label << "\nblake3         ";
  for (auto byte : blake3_256(bytes)) out << std::format("{:02x}", byte);
  out << '\n';
  if (info.codeview) {
    const auto& cv = *info.codeview;
    u32 d1;
    u16 d2, d3;
    std::memcpy(&d1, cv.guid.data(), 4);
    std::memcpy(&d2, cv.guid.data() + 4, 2);
    std::memcpy(&d3, cv.guid.data() + 6, 2);
    out << "pdb            " << cv.pdb << "  (key " << std::format("{:08X}{:04X}{:04X}", d1, d2, d3);
    for (usize i = 8; i < 16; ++i) out << std::format("{:02X}", cv.guid[i]);
    out << std::format("{:X})\n", cv.age);
  }
  out << "kind           " << (info.is_dll() ? "dll" : "exe") << '\n'
      << std::format(
             "subsystem      {} ({})\nimage base     {:#x}  size {:#x}\nentry rva      {:#x}\n"
             "stack          reserve {:#x} commit {:#x}\ndll flags      {:#06x}",
             info.subsystem, subsystem(info.subsystem), info.image_base, info.size_of_image, info.entry_rva,
             info.stack_reserve, info.stack_commit, info.dll_characteristics);
  std::string flags;
  for (const auto& [bit, name] : {std::pair{0x20, "high-entropy-va"},
                                  {0x40, "dynamic-base"},
                                  {0x80, "force-integrity"},
                                  {0x100, "nx"},
                                  {0x1000, "appcontainer"},
                                  {0x4000, "cfg"}}) {
    if (info.dll_characteristics & bit) {
      if (!flags.empty()) flags += ", ";
      flags += name;
    }
  }
  if (!flags.empty()) out << "  (" << flags << ')';
  const auto yes = [&](DirIndex dir) { return info.dirs[dir].rva && info.dirs[dir].size ? "yes" : "no"; };
  out << "\nrelocations    " << ((info.characteristics & 1) ? "no" : yes(kDirBaseReloc)) << "   exception table "
      << yes(kDirException) << "   load config " << yes(kDirLoadConfig) << '\n';
  if (info.tls) out << "tls            " << info.tls->callback_vas.size() << " callback(s)\n";
  out << "\nsections\n";
  for (const auto& s : info.sections)
    out << std::format("  {:<8} rva {:#010x} vsize {:#010x} raw {:#010x} flags {:#010x}\n", s.name, s.rva,
                       s.virtual_size, s.file_size, s.characteristics);
  usize imports = 0, functions = 0, delayed = 0;
  for (const auto& m : info.imports) {
    if (m.delay)
      ++delayed;
    else {
      ++imports;
      functions += m.entries.size();
    }
  }
  out << "\nimports        " << functions << " functions from " << imports << " DLLs\n";
  const auto module = [&](const ImportModule& m) {
    out << std::format("  {:<48} {:>5}\n", m.dll, m.entries.size());
    if (list_imports)
      for (const auto& e : m.entries) {
        out << "      ";
        if (e.symbol.by_ordinal)
          out << '#' << e.symbol.ordinal;
        else
          out << e.symbol.name;
        out << '\n';
      }
  };
  for (const auto& m : info.imports)
    if (!m.delay) module(m);
  if (delayed) {
    out << "\ndelay-load imports\n";
    for (const auto& m : info.imports)
      if (m.delay) module(m);
  }
  out << "\nexports        " << info.exports.size() << '\n';
  if (list_exports)
    for (const auto& e : info.exports) {
      out << std::format("  {:>5}  {}", e.ordinal, e.name.empty() ? std::string_view("(by ordinal)") : e.name);
      if (!e.forward.empty())
        out << " -> " << e.forward;
      else
        out << std::format("  {:#x}", e.rva);
      out << '\n';
    }
}
}  // namespace larp::pe
