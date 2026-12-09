#include <windows.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <thread>
#include "check.h"
#include "larp/game/settings.h"
#include "larp/hle/settings.h"
#include "larp/hle/pending.h"
#include "larp/hle/modules/gameinput.h"

using namespace larp;
namespace menu = hle::pending::settings;
namespace settings = hle::settings;
namespace {
std::vector<settings::MenuRow> shown;
int hidden = 0;
std::vector<double> sharpened;
void show(std::span<const settings::MenuRow> rows) { shown.assign(rows.begin(), rows.end()); }
void hide() { ++hidden; shown.clear(); }
void sharpen(double value) { sharpened.push_back(value); }
void pulse(u32 action) { CHECK(menu::input(action, true)); CHECK(menu::input(0, false)); }
std::string screen() {
  std::string text;
  for (const auto& row : shown) text += row.text + '\n';
  return text;
}
void select(std::string_view key) {
  const game::settings::Setting* target = nullptr;
  for (const auto& setting : game::settings::SETTINGS) if (setting.key == key) target = &setting;
  REQUIRE(target);
  if (target->page == game::settings::Page::Untested) pulse(menu::NEXT_PAGE);
  for (const auto& setting : game::settings::SETTINGS) {
    if (&setting == target) break;
    if (setting.page == target->page) pulse(menu::DOWN);
  }
  bool selected = false;
  for (const auto& row : shown) if (row.band == 2 && row.text.find(target->label) != std::string::npos) selected = true;
  CHECK(selected);
}
std::string read(const Path& path) {
  std::ifstream in(path);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
struct Fixture {
  Path dir = std::filesystem::temp_directory_path() / ("larp_menu_" + std::to_string(GetCurrentProcessId()));
  Path path = dir / "settings.ini";
  Fixture() {
    std::filesystem::create_directories(dir);
    for (const auto& option : game::settings::SETTINGS)
      if (option.env) _putenv_s(std::string(*option.env).c_str(), "");
    settings::detail::reset_for_test();
    shown.clear(); hidden = 0;
    settings::Layer layer;
    layer.menu_show = show;
    layer.menu_hide = hide;
    layer.sharpen_ask = sharpen;
    settings::set_layer(layer);
    std::ofstream(path) << "[picture]\nupscaler_sharpening = default\n";
    settings::load(path);
    sharpened.clear();
  }
  ~Fixture() {
    settings::detail::reset_for_test();
    settings::set_layer({});
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
};
}
TEST(settings_menu_without_renderer_leaves_input_to_title) {
  Fixture f;
  settings::detail::reset_for_test();
  settings::set_layer({});
  settings::load(f.path);
  CHECK(!menu::input(menu::TOGGLE, true));
  CHECK(!menu::input(0, false));
  CHECK(!menu::input(menu::BACK, true));
  CHECK(!menu::input(0, false));
  CHECK(shown.empty());
  CHECK(hidden == 0);
}
TEST(settings_menu_show_only_renderer_leaves_input_to_title) {
  Fixture f;
  settings::detail::reset_for_test();
  settings::Layer layer;
  layer.menu_show = show;
  settings::set_layer(layer);
  settings::load(f.path);
  CHECK(!menu::input(menu::TOGGLE, true));
  CHECK(!menu::input(0, false));
  CHECK(!menu::input(menu::BACK, true));
  CHECK(!menu::input(0, false));
  CHECK(shown.empty());
  CHECK(hidden == 0);
}
TEST(settings_menu_hide_only_renderer_leaves_input_to_title) {
  Fixture f;
  settings::detail::reset_for_test();
  settings::Layer layer;
  layer.menu_hide = hide;
  settings::set_layer(layer);
  settings::load(f.path);
  CHECK(!menu::input(menu::TOGGLE, true));
  CHECK(!menu::input(0, false));
  CHECK(!menu::input(menu::BACK, true));
  CHECK(!menu::input(0, false));
  CHECK(shown.empty());
  CHECK(hidden == 0);
}
TEST(settings_menu_missing_callbacks_while_open_do_not_consume_or_call_renderer) {
  Fixture f;
  pulse(menu::TOGGLE);
  REQUIRE(!shown.empty());
  const auto before = screen();
  const settings::Layer empty;
  settings::Layer show_only;
  show_only.menu_show = show;
  settings::Layer hide_only;
  hide_only.menu_hide = hide;
  for (const auto& layer : {empty, show_only, hide_only}) {
    settings::set_layer(layer);
    CHECK(!menu::input(menu::BACK, true));
    CHECK(!menu::input(menu::TOGGLE, true));
    CHECK(!menu::input(0, false));
    CHECK(screen() == before);
    CHECK(hidden == 0);
  }
  settings::Layer restored;
  restored.menu_show = show;
  restored.menu_hide = hide;
  settings::set_layer(restored);
  CHECK(menu::input(menu::BACK, true));
  CHECK(!menu::input(0, false));
  CHECK(hidden == 1);
  CHECK(shown.empty());
}
TEST(settings_menu_layer_choice_is_saved_and_applies_immediately) {
  Fixture f;
  pulse(menu::TOGGLE);
  select("upscaler_sharpening");
  pulse(menu::CONFIRM);
  pulse(menu::RIGHT);
  CHECK(sharpened.empty()); // choosing is a preview until confirmed
  pulse(menu::CONFIRM);
  CHECK(sharpened.size() == 1);
  CHECK(read(f.path).find("upscaler_sharpening = off") != std::string::npos);
  CHECK(screen().find("Saved") != std::string::npos);
  CHECK(menu::input(menu::TOGGLE, true));
  CHECK(!menu::input(0, false));
  CHECK(hidden == 1);
}
TEST(settings_menu_cancel_edit_does_not_save_or_apply) {
  Fixture f;
  const auto before = read(f.path);
  pulse(menu::TOGGLE); select("upscaler_sharpening");
  pulse(menu::CONFIRM); pulse(menu::RIGHT); pulse(menu::BACK);
  CHECK(read(f.path) == before);
  CHECK(sharpened.empty());
}
TEST(settings_menu_environment_fixed_option_cannot_be_edited) {
  Fixture f;
  _putenv_s("LARP_SHARPENING", "0.5");
  settings::load(f.path);
  sharpened.clear();
  const auto before = read(f.path);
  pulse(menu::TOGGLE); select("upscaler_sharpening"); pulse(menu::CONFIRM);
  CHECK(screen().find("Fixed by LARP_SHARPENING") != std::string::npos);
  pulse(menu::RIGHT); pulse(menu::CONFIRM);
  CHECK(read(f.path) == before);
  CHECK(sharpened.empty());
  _putenv_s("LARP_SHARPENING", "");
}
TEST(settings_menu_next_start_resolution_preserves_running_value) {
  Fixture f;
  pulse(menu::TOGGLE); select("resolution");
  pulse(menu::CONFIRM); pulse(menu::RIGHT); pulse(menu::CONFIRM);
  CHECK(read(f.path).find("resolution = 3840x2160") != std::string::npos);
  CHECK(!settings::output_size());
  CHECK(screen().find("applies at next start") != std::string::npos);
  settings::load(f.path);
  REQUIRE(settings::output_size());
  CHECK(settings::output_size()->first == 3840);
}
namespace {
std::vector<u8> given;
u8 set_block(uptr, uptr block) {
  const auto* bytes = reinterpret_cast<const u8*>(block);
  given.assign(bytes, bytes + game::settings::BLOCK_SIZE);
  return 1;
}
}
TEST(settings_menu_live_block_change_waits_for_manager_and_busy_flags) {
  Fixture f;
  game::hooks::SettingsManager metadata{};
  metadata.current_at = 32;
  metadata.pending_flag_at = 8;
  metadata.restart_flag_at = 9;
  metadata.set_slot = 0;
  settings::hooked(metadata, true);
  std::vector<u8> manager(32 + game::settings::BLOCK_SIZE);
  uptr vtable[] = {reinterpret_cast<uptr>(&set_block)};
  const uptr table = reinterpret_cast<uptr>(vtable);
  std::memcpy(manager.data(), &table, sizeof table);
  given.clear();
  pulse(menu::TOGGLE); select("motion_blur");
  pulse(menu::CONFIRM); pulse(menu::RIGHT); pulse(menu::RIGHT); pulse(menu::CONFIRM);
  manager[8] = 1;
  settings::asking(reinterpret_cast<uptr>(manager.data()));
  CHECK(given.empty());
  manager[8] = 0;
  settings::asking(reinterpret_cast<uptr>(manager.data()));
  REQUIRE(given.size() == game::settings::BLOCK_SIZE);
  CHECK(given[0x56c] == 1);
  given.clear();
  settings::asking(reinterpret_cast<uptr>(manager.data()));
  CHECK(given.empty());
}
TEST(settings_menu_failed_save_does_not_change_runtime_setting) {
  Fixture f;
  std::filesystem::remove(f.path);
  std::filesystem::create_directory(f.path); // cannot replace a directory with settings.ini
  pulse(menu::TOGGLE); select("upscaler_sharpening");
  pulse(menu::CONFIRM); pulse(menu::RIGHT); pulse(menu::CONFIRM);
  CHECK(sharpened.empty());
  CHECK(screen().find("Not saved") != std::string::npos);
}
TEST(settings_menu_post_close_timeout_recovers_from_stuck_input) {
  Fixture f;
  pulse(menu::TOGGLE);
  CHECK(menu::input(menu::BACK, true));
  CHECK(menu::input(0, true));
  std::this_thread::sleep_for(std::chrono::milliseconds(2050));
  CHECK(!menu::input(0, true));
}
TEST(settings_menu_pad_chord_opens_and_input_does_not_reach_title) {
  Fixture f;
  namespace gi = hle::gameinput;
  gi::PadState pad;
  pad.buttons = gi::VIEW | gi::MENU;
  CHECK((gi::menu_actions(pad, {}) & menu::TOGGLE) != 0);
  const auto filtered = gi::menu_input(pad, {});
  CHECK(filtered.first.buttons == 0);
  REQUIRE(!shown.empty());
}
TEST(settings_menu_opens_and_swallows_until_release) {
  Fixture fixture;
  CHECK(!menu::input(0, false));
  CHECK(menu::input(menu::TOGGLE, true));
  CHECK(menu::input(0, false));
  CHECK(menu::input(menu::BACK, true));
  CHECK(menu::input(0, true));
  CHECK(!menu::input(0, false));
}
