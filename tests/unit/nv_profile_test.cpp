#include <algorithm>
#include <cstring>
#include <map>
#include <sstream>

#include "../../apps/larp/nvprofile.h"
#include "check.h"
using namespace larp;
using namespace larp::app;
using namespace larp::app::nvprofile;
namespace {
struct State {
  bool ours = false, foreign = false, owned_application = false, scribble_missing_app = false;
  int creates = 0, deletes = 0, adds = 0, saves = 0, destroys = 0;
  i32 load_error = 0, save_error = 0, set_error = 0;
  std::map<Handle, u32> heaps;
} state;
Handle ours = reinterpret_cast<Handle>(1), other = reinterpret_cast<Handle>(2);
i32 create(Handle* h) {
  *h = &state;
  return 0;
}
i32 destroy(Handle) {
  ++state.destroys;
  return 0;
}
i32 load(Handle) { return state.load_error; }
i32 save(Handle) {
  ++state.saves;
  return state.save_error;
}
i32 find(Handle, const char16_t* n, Handle* h) {
  CHECK(std::u16string(n) == profile_name);
  *h = ours;
  return state.ours ? 0 : -163;
}
i32 make(Handle, Profile* p, Handle* h) {
  CHECK(p->version == (sizeof(Profile) | 0x10000));
  CHECK(std::u16string(p->name) == profile_name);
  state.ours = true;
  ++state.creates;
  *h = ours;
  return 0;
}
i32 del(Handle, Handle h) {
  CHECK(h == ours);
  state.ours = false;
  ++state.deletes;
  return 0;
}
i32 add(Handle, Handle h, Application* a) {
  CHECK(h == ours);
  CHECK(a->version == (sizeof(Application) | 0x10000));
  CHECK(std::u16string_view(a->name, 8) == u"larp.exe");
  CHECK(a->name[8] == 0);
  CHECK(a->predefined == 0);
  CHECK(a->launcher[0] == 0);
  ++state.adds;
  state.owned_application = true;
  return 0;
}
i32 findapp(Handle, const char16_t*, Handle* h, Application* app) {
  if (state.foreign) {
    *h = other;
    return 0;
  }
  if (state.owned_application) {
    *h = ours;
    return 0;
  }
  if (state.scribble_missing_app) std::memset(app, 0xAB, sizeof(*app));
  return -166;
}
i32 set(Handle, Handle h, Setting* s) {
  CHECK(s->version == (sizeof(Setting) | 0x10000));
  CHECK(s->id == shader_heap_setting);
  CHECK(s->kind == 0);
  if (state.set_error) return state.set_error;
  u32 bytes;
  std::memcpy(&bytes, s->current, 4);
  state.heaps[h] = bytes;
  return 0;
}
i32 get(Handle, Handle h, u32 id, Setting* s) {
  CHECK(id == shader_heap_setting);
  if (!state.heaps.contains(h)) return -160;
  std::memcpy(s->current, &state.heaps[h], 4);
  return 0;
}
i32 info(Handle, Handle, Profile* p) {
  std::copy_n(u"Existing game", 14, p->name);
  return 0;
}
Api api{create, destroy, load, save, find, make, del, add, findapp, set, get, info};
const std::vector<std::string> names{"larp.exe"};
auto invoke(NvProfileArgs a, std::ostringstream& out) { return execute(api, a, names, out); }
auto parse_nv(std::initializer_list<std::string> a) { return parse(std::vector<std::string>(a)); }
}  // namespace
TEST(nv_profile_parser) {
  auto p = parse_nv({"nv-profile", "--mb=2048", "--exe", "foo", "--exe=bar"});
  REQUIRE(p);
  CHECK(p->command == Command::NvProfile);
  CHECK(p->nv_profile.mb == 2048u);
  CHECK(p->nv_profile.exes.size() == 2);
  CHECK(!parse_nv({"nv-profile", "--mb", "512"}));
  CHECK(!parse_nv({"nv-profile", "--mb", "4294967296"}));
  CHECK(!parse_nv({"nv-profile", "--exe"}));
  CHECK(!parse_nv({"nv-profile", "--remove=true"}));
  CHECK(!parse_nv({"nv-profile", "--mb", "1024", "--mb", "2048"}));
  CHECK(parse_nv({"nv-profile", "--help"})->command == Command::Help);
}
TEST(nv_profile_executable_normalization) {
  std::vector<std::string> extra{"C:/games/LARP.EXE", "D:\\games\\game", " game.exe ", "", " / "};
  CHECK((exe_names("neo.exe", extra) == std::vector<std::string>{"larp.exe", "neo.exe", "game.exe"}));
}
TEST(nv_profile_install_persists_shader_heap) {
  state = {};
  std::ostringstream out;
  NvProfileArgs a;
  a.mb = 2048;
  REQUIRE(invoke(a, out));
  CHECK(state.heaps[ours] == 0x80000000u);
  CHECK(state.creates == 1);
  CHECK(state.adds == 1);
  CHECK(state.saves == 1);
  CHECK(state.destroys == 1);
}
TEST(nv_profile_refuses_existing_foreign_profile_without_writing) {
  state = {};
  state.foreign = true;
  state.heaps[other] = 0x20000000;
  std::ostringstream out;
  NvProfileArgs a;
  a.mb = 1024;
  const auto result = invoke(a, out);
  CHECK(!result);
  CHECK(state.heaps.size() == 1);
  CHECK(state.heaps.at(other) == 0x20000000);
  CHECK(state.creates == 0);
  CHECK(state.adds == 0);
  CHECK(state.saves == 0);
}
TEST(nv_profile_status_is_read_only) {
  state = {};
  state.foreign = true;
  state.heaps[other] = 0x80000000u;
  std::ostringstream out;
  REQUIRE(invoke({}, out));
  CHECK(out.str().find("2048 MiB") != std::string::npos);
  CHECK(state.creates == 0);
  CHECK(state.saves == 0);
  CHECK(state.destroys == 1);
}
TEST(nv_profile_remove_only_owned_profile_and_is_idempotent) {
  state = {};
  state.ours = true;
  state.foreign = true;
  std::ostringstream out;
  NvProfileArgs a;
  a.remove = true;
  a.mb = 1024;
  REQUIRE(invoke(a, out));
  CHECK(state.deletes == 1);
  CHECK(state.saves == 1);
  CHECK(state.heaps.empty());
  REQUIRE(invoke(a, out));
  CHECK(state.deletes == 1);
  CHECK(state.saves == 1);
}
TEST(nv_profile_error_paths_release_session_without_saving) {
  state = {};
  state.load_error = -1;
  std::ostringstream out;
  CHECK(!invoke({}, out));
  CHECK(state.destroys == 1);
  CHECK(state.saves == 0);
  state = {};
  state.set_error = -42;
  NvProfileArgs a;
  a.mb = 1024;
  CHECK(!invoke(a, out));
  CHECK(state.destroys == 1);
  CHECK(state.saves == 0);
  state = {};
  state.save_error = -137;
  auto result = invoke(a, out);
  REQUIRE(!result);
  CHECK(result.error().find("administrator") != std::string::npos);
  CHECK(state.destroys == 1);
  state = {};
  a.mb = 512;
  CHECK(!invoke(a, out));
  CHECK(state.creates == 0);
  CHECK(state.destroys == 0);
}

TEST(nv_profile_status_reports_missing_profile_and_setting) {
  state = {};
  std::ostringstream missing;
  REQUIRE(invoke({}, missing));
  CHECK(missing.str().find("in no profile") != std::string::npos);
  CHECK(state.saves == 0);
  state = {};
  state.foreign = true;
  std::ostringstream unset;
  REQUIRE(invoke({}, unset));
  CHECK(unset.str().find("not set (the driver's 512 MiB)") != std::string::npos);
  CHECK(state.heaps.empty());
  CHECK(state.saves == 0);
}
TEST(nv_profile_invalid_names_never_open_driver_session) {
  state = {};
  std::ostringstream out;
  std::vector<std::string> invalid{std::string(2048, 'a')};
  CHECK(!execute(api, {}, invalid, out));
  CHECK(state.destroys == 0);
  invalid = {std::string("bad\0.exe", 8)};
  CHECK(!execute(api, {}, invalid, out));
  CHECK(state.destroys == 0);
  invalid = {std::string(1, static_cast<char>(0xff))};
  CHECK(!execute(api, {}, invalid, out));
  CHECK(state.destroys == 0);
}

TEST(nv_profile_reinstall_updates_own_profile_without_duplicate_applications) {
  state = {};
  std::ostringstream out;
  NvProfileArgs a;
  a.mb = 1024;
  REQUIRE(invoke(a, out));
  a.mb = 2048;
  REQUIRE(invoke(a, out));
  CHECK(state.creates == 1);
  CHECK(state.adds == 1);
  CHECK(state.saves == 2);
  CHECK(state.heaps[ours] == 0x80000000u);
  CHECK(out.str().find("already in") != std::string::npos);
}

TEST(nv_profile_missing_application_output_is_not_reused_for_creation) {
  state = {};
  state.scribble_missing_app = true;
  std::ostringstream out;
  NvProfileArgs a;
  a.mb = 1024;
  REQUIRE(invoke(a, out));
  CHECK(state.adds == 1);
  CHECK(state.saves == 1);
}
