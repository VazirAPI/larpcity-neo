#include "larp/pe/inspect.h"

#include <sstream>

#include "../../apps/larp/cli.h"
#include "check.h"
using namespace larp::app;
TEST(inspect_command_available) {
  const std::vector<std::string> args{"inspect", "game.exe"};
  const auto cli = parse(args);
  REQUIRE(cli);
  CHECK(cli->command != Command::NotPorted);
}

using namespace larp;
TEST(inspect_summary_contains_identity_headers_and_flags) {
  pe::ImageInfo info;
  info.image_base = 0x140000000;
  info.size_of_image = 0x2000;
  info.entry_rva = 0x1000;
  info.subsystem = 2;
  info.dll_characteristics = 0x4160;
  info.stack_reserve = 0x100000;
  info.stack_commit = 0x1000;
  std::ostringstream out;
  pe::inspect_summary(info, {}, "fixture.exe", false, false, out);
  CHECK(out.str().find("file           fixture.exe") != std::string::npos);
  CHECK(out.str().find("af1349b9f5f9a1a6a0404dea36dcc9499bcb25c9adc112b7cc9a93cae41f3262") != std::string::npos);
  CHECK(out.str().find("subsystem      2 (windows-gui)") != std::string::npos);
  CHECK(out.str().find("image base     0x140000000  size 0x2000") != std::string::npos);
  CHECK(out.str().find("high-entropy-va, dynamic-base, nx, cfg") != std::string::npos);
}
TEST(inspect_lists_symbols_only_when_requested) {
  pe::ImportEntry entries[] = {{{false, 0, "CreateFileW"}, 0x1000}, {{true, 42, {}}, 0x1008}};
  pe::ImportModule modules[] = {{"kernel32.dll", entries, false}, {"delayed.dll", entries, true}};
  pe::Export exports[] = {{"Exported", 1, 0x1234, {}}, {{}, 2, 0, "other.Target"}};
  pe::ImageInfo info;
  info.imports = modules;
  info.exports = exports;
  std::ostringstream terse;
  pe::inspect_summary(info, {}, "x.dll", false, false, terse);
  CHECK(terse.str().find("CreateFileW") == std::string::npos);
  CHECK(terse.str().find("Exported") == std::string::npos);
  std::ostringstream full;
  pe::inspect_summary(info, {}, "x.dll", true, true, full);
  CHECK(full.str().find("CreateFileW") != std::string::npos);
  CHECK(full.str().find("#42") != std::string::npos);
  CHECK(full.str().find("delay-load imports") != std::string::npos);
  CHECK(full.str().find("Exported  0x1234") != std::string::npos);
  CHECK(full.str().find("(by ordinal) -> other.Target") != std::string::npos);
}
TEST(inspect_parser_validates_options_and_required_file) {
  const auto p = parse(std::vector<std::string>{"inspect", "--exports", "a.dll", "--imports"});
  REQUIRE(p);
  CHECK(p->inspect.file == "a.dll");
  CHECK(p->inspect.imports);
  CHECK(p->inspect.exports);
  CHECK(!parse(std::vector<std::string>{"inspect"}));
  CHECK(!parse(std::vector<std::string>{"inspect", "a.dll", "b.dll"}));
  CHECK(!parse(std::vector<std::string>{"inspect", "a.dll", "--imports=true"}));
  CHECK(parse(std::vector<std::string>{"inspect", "--help"})->command == Command::Help);
  CHECK(parse(std::vector<std::string>{"inspect", "--", "-file.dll"})->inspect.file == "-file.dll");
}
TEST(inspect_stripped_relocations_are_reported_absent) {
  larp::pe::ImageInfo info; info.characteristics = 1;
  info.dirs[larp::pe::kDirBaseReloc] = {0x1000, 12};
  std::ostringstream out; larp::pe::inspect_summary(info, {}, "x.exe", false, false, out);
  CHECK(out.str().find("relocations    no") != std::string::npos);
}
TEST(inspect_pdb_symbol_key_preserves_guid_field_endianness) {
  larp::pe::ImageInfo info;
  larp::pe::CodeView cv{};
  for (larp::u8 i=0;i<16;++i) cv.guid[i]=i;
  cv.age=10; cv.pdb="fixture.pdb"; info.codeview=cv;
  std::ostringstream out; larp::pe::inspect_summary(info,{},"fixture.exe",false,false,out);
  CHECK(out.str().find("pdb            fixture.pdb  (key 030201000504070608090A0B0C0D0E0FA)") != std::string::npos);
}
