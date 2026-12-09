// The layer's settings for the title (`game::settings`): the settings file
// beside the saves, and the values it gives put into the title's settings
// blocks at the title's own points (port of larp-hle settings.rs).
//
// How a value reaches the title: at the entry of every
// `frame_settings_mgr_apply` (`applying`), the block the title is about to
// make current gets every value of ours, so the boot apply has them before
// anything reads them. An option that takes effect while the title runs is
// changed the way the title's menu pages change a setting: at the entry of
// the condition of the settings manager's update (`asking`), which the title
// asks every frame, a copy of the current block with the new value goes to
// the manager's set.
//
// The options and what the file takes are the released Rust build's
// (06c7b857), which is newer than the pinned reference: the output size is
// read from the file (`resolution`, its environment variable still wins), an
// option's old key is read as its current one, and the file is decoded as
// `controls.ini` is (UTF-16 by its byte order mark, a leading mark skipped).
// Options of that build whose part of the layer this build does not have
// (language, HUD placement and scale, exposure, NVAPI CVV, first person,
// DittoSR, MVFG, 5x and 6x) are read and kept and have no effect; `load`
// names the ones that are set.
//
// The F10 menu draws through the GPU layer's overlay callbacks, persists
// edits, and queues live changes for the title's settings manager.
#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "larp/core/base.h"
#include "larp/core/platform.h"
#include "larp/game/hooks.h"

namespace larp::hle::settings {

// Borrowed by menu_show only during the call. The renderer copies the text.
struct MenuRow {
  std::string text;
  u8 band = 0; // 0 plain, 1 title, 2 selected, 3 rule
};

// The GPU layer's side of its own options (reflex, the upscalers, frame
// generation, sharpening, texture detail). An empty slot is skipped: a build
// whose layer has no such part.
struct Layer {
  // reflex::set: 0 off, 1 on, 2 on with boost.
  void (*reflex_set)(u8 mode) = nullptr;
  // dlssfg::ask: the pictures made to each of the title's frames.
  u32 (*dlssfg_ask)(u32 count) = nullptr;
  // dlss::ask_upscaler: `has` + `which` stand for the option's value or none.
  void (*dlss_ask_upscaler)(bool has, u32 which) = nullptr;
  void (*dlss_ask_scale)(double scale) = nullptr;
  void (*sharpen_ask)(double strength) = nullptr;
  void (*dlssfg_ask_generator)(bool has, u32 which) = nullptr;
  void (*cardmem_ask_texture_drop)(u32 levels) = nullptr;
  void (*menu_show)(std::span<const MenuRow> rows) = nullptr;
  void (*menu_hide)() = nullptr;
  bool (*upscaler_live)() = nullptr;
};
// Before `load`.
void set_layer(const Layer& layer) noexcept;

// Reads the settings file at `path`, writing it with its defaults first if
// there is none, gives the layer its own options, and says on stdout and in
// the log what it changes. Call before the title runs.
void load(const Path& path);

// The settings file's keys that are the layer's own and no option of the
// menu: read before the title starts (`layer_value`).
inline constexpr std::string_view LAYER_KEYS[] = {"pipeline_cache_dir", "keep_graphics_pipelines"};

// The value of one of the layer's own keys (LAYER_KEYS) in the settings file
// at `settings`, as written (its last line); none without the file or the
// key.
[[nodiscard]] std::optional<std::string> layer_value(const Path& settings, std::string_view key);
// The same of a file's text.
[[nodiscard]] std::optional<std::string> layer_value_in(std::string_view text, std::string_view key);

// The output size this run asks for (the environment's, else the file's);
// none where the title keeps its own saved one. Known from `load` on.
[[nodiscard]] std::optional<std::pair<u32, u32>> output_size();

// `f` is called once with the run's output size, at the title's first
// settings apply: the size whichever way it was chosen (the environment, or
// the title's own saved one), for what must be sized from it before the
// title makes its back buffers. First call wins.
void on_output(void (*f)(u32 width, u32 height));

// The title's settings manager is hooked: its apply always, its update's
// condition if `live` (else every change waits for the next start).
void hooked(const game::hooks::SettingsManager& manager, bool live);

// At the entry of `frame_settings_mgr_apply(manager, block, flag)`: our
// values into `block`, which the title is about to make current; the title's
// own values read from it first where ours are not in it. `block` must be
// the title's settings block, `game::settings::BLOCK_SIZE` bytes, writable,
// and not read by another thread meanwhile.
void applying(u8* block);

// At the entry of `frame_settings_mgr_needs_update(manager)`: a change
// waiting to take effect in this run goes to the manager's set in a copy of
// its current block, unless the manager holds a pending or a restart-pending
// block of its own (then at a later frame). `manager` must be the title's
// settings manager, at the entry of its update's condition.
void asking(uptr manager);

// F10/menu actions from gameinput (pending.h's constants). Takes input while
// open, and until all buttons and keys have been released after closing.
[[nodiscard]] bool menu_input(u32 held, bool anything) noexcept;

namespace detail {
// For the unit tests: forgets what `load` read, the first apply and the run's
// output size (not `on_output`'s function, which is set once).
void reset_for_test();
}  // namespace detail

}  // namespace larp::hle::settings
