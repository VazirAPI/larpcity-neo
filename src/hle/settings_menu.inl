// Included in settings_win.cpp's private namespace: shares its guarded state,
// parsed file and live settings queue. Port of larp-hle/settings/menu.rs.
namespace action = pending::settings;
constexpr usize kVisible = 14;

std::vector<usize> menu_options(const State& s) {
  std::vector<usize> result;
  const auto page = s.menu.page == 0 ? game::settings::Page::Picture : game::settings::Page::Untested;
  for (usize i = 0; i < s.opts.size(); ++i)
    if (s.opts[i].def->page == page) result.push_back(i);
  return result;
}

game::settings::When menu_when(const Opt& opt, bool live) {
  using When = game::settings::When;
  if (!live && opt.def->target.in_block() && opt.def->when.tag != When::Tag::Start)
    return When::start("no hook of the settings manager's update");
  if (opt.def->when.tag == When::Tag::Reset &&
      (opt.def->target.tag == Tag::Upscaler || opt.def->target.tag == Tag::UpscalerScale) &&
      (!g_layer.upscaler_live || !g_layer.upscaler_live()))
    return When::start("no live upscaler/frame reset");
  return opt.def->when;
}

void menu_close(State& s) {
  s.menu.open = false;
  s.menu.swallow = true;
  s.menu.swallow_until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  s.menu.edit.reset();
  s.menu.repeat = 0;
  s.menu.note.clear();
  g_layer.menu_hide();
}

void menu_change(State& s, usize index, Pick pick) {
  Opt& opt = s.opts[index];
  if (opt.wanted == pick) return;
  if (pick && missing_part(opt.def->target, opt.def->choices[*pick].value)) {
    s.menu.note = "This choice is not available in this Neo build.";
    return;
  }
  const auto text = pick ? opt.def->choices[*pick].text : std::string_view("default");
  auto file = s.file;
  file.set(opt.def->key, text, opt.def->page);
  std::string why;
  if (!save(s.path, file.text(), &why)) {
    s.menu.note = "Not saved: " + why;
    return;
  }
  const auto was = opt.text(opt.wanted);
  s.file = std::move(file);
  opt.wanted = pick;
  const auto when = menu_when(opt, s.live);
  if (when.tag != game::settings::When::Tag::Start) {
    if (opt.def->target.in_block()) {
      opt.queued = pick;
      g_queued.store(true, std::memory_order_release);
    } else {
      opt.running = pick;
      ours(opt.def->target, pick ? std::optional<double>(opt.def->choices[*pick].value) : std::nullopt);
    }
  }
  s.menu.note = when.tag == game::settings::When::Tag::Start ? "Saved; applies at next start." : "Saved.";
  say("settings       menu: {} {} -> {}; {}", opt.def->key, was, opt.text(pick), s.menu.note);
}

void menu_show(State& s) {
  std::vector<MenuRow> rows;
  rows.push_back({"LarpCity Neo settings (F10)", 1});
  rows.push_back({s.menu.page == 0 ? "[ Picture ]     Untested" : "  Picture     [ Untested ]"});
  rows.push_back({"", 3});
  const auto list = menu_options(s);
  const auto at = s.menu.cursor[s.menu.page];
  const auto top = s.menu.top[s.menu.page];
  for (usize i = top; i < list.size() && i < top + kVisible; ++i) {
    const Opt& opt = s.opts[list[i]];
    const auto pick = i == at && s.menu.edit ?
        (*s.menu.edit == 0 ? Pick{} : Pick{*s.menu.edit - 1}) : opt.wanted;
    const auto when = menu_when(opt, s.live);
    const auto effect = when.tag == game::settings::When::Tag::Start ? "next start" :
                        when.tag == game::settings::When::Tag::Reset ? "frame reset" : "now";
    auto value = opt.env ? opt.number(opt.env->second) + " (env)" : opt.text(pick);
    if (i == at && s.menu.edit) value = "< " + value + " >";
    rows.push_back({std::format("{:<31} {:<25} {}", opt.def->label.substr(0, 30), value, effect),
                    static_cast<u8>(i == at ? 2 : 0)});
  }
  rows.push_back({"", 3});
  if (!list.empty()) {
    const Opt& opt = s.opts[list[at]];
    // Two description rows, plus the reason for a next-start change.
    std::string_view about = opt.def->about;
    for (int line = 0; line < 2 && !about.empty(); ++line) {
      usize len = std::min<usize>(about.size(), 72);
      if (len < about.size()) {
        const auto space = about.rfind(' ', len);
        if (space != std::string_view::npos && space > 0) len = space;
      }
      rows.push_back({std::string(about.substr(0, len))});
      about.remove_prefix(len);
      while (about.starts_with(' ')) about.remove_prefix(1);
    }
    const auto when = menu_when(opt, s.live);
    if (when.tag == game::settings::When::Tag::Start) rows.push_back({"Next start: " + std::string(when.reason)});
  }
  if (!s.menu.note.empty()) rows.push_back({s.menu.note});
  rows.push_back({"Arrows / D-pad: move   Enter / A: choose   Esc / B: back"});
  rows.push_back({"Tab / shoulders: page   F10: close   Release all input to resume"});
  g_layer.menu_show(rows);
}

bool menu_poll(State& s, u32 held, bool anything) {
  auto& m = s.menu;
  const u32 pressed = held & ~m.held;
  m.held = held;
  if (pressed & action::TOGGLE) {
    if (m.open) menu_close(s);
    else { m.open = true; m.swallow = false; menu_show(s); }
    return true;
  }
  if (!m.open) {
    if (m.swallow && anything && std::chrono::steady_clock::now() < m.swallow_until) return true;
    m.swallow = false;
    return false;
  }
  constexpr auto directions = action::UP | action::DOWN | action::LEFT | action::RIGHT;
  u32 act = pressed;
  const auto now = std::chrono::steady_clock::now();
  if (const auto d = pressed & directions) {
    m.repeat = d & (0u - d);
    m.repeat_at = now + std::chrono::milliseconds(350);
  } else if (!(held & m.repeat)) {
    m.repeat = 0;
  } else if (now >= m.repeat_at) {
    act |= m.repeat;
    m.repeat_at = now + std::chrono::milliseconds(90);
  }
  if (!act) return true;
  const auto list = menu_options(s);
  if (list.empty()) { if (act & action::BACK) menu_close(s); return true; }
  auto& at = m.cursor[m.page];
  at = std::min(at, list.size() - 1);
  m.note.clear();
  if (m.edit) {
    const auto count = s.opts[list[at]].def->choices.size() + 1;
    if (act & (action::UP | action::LEFT)) m.edit = (*m.edit + count - 1) % count;
    else if (act & (action::DOWN | action::RIGHT)) m.edit = (*m.edit + 1) % count;
    else if (act & action::CONFIRM) {
      const auto pick = *m.edit == 0 ? Pick{} : Pick{*m.edit - 1};
      m.edit.reset();
      menu_change(s, list[at], pick);
    } else if (act & action::BACK) m.edit.reset();
  } else if (act & action::UP) at = (at + list.size() - 1) % list.size();
  else if (act & action::DOWN) at = (at + 1) % list.size();
  else if (act & (action::LEFT | action::RIGHT | action::PREV_PAGE | action::NEXT_PAGE)) m.page = 1 - m.page;
  else if (act & action::CONFIRM) {
    const auto& opt = s.opts[list[at]];
    if (opt.env) m.note = "Fixed by " + std::string(opt.def->env.value_or("environment"));
    else m.edit = opt.wanted ? *opt.wanted + 1 : 0;
  } else if (act & action::BACK) { menu_close(s); return true; }
  const auto cursor = m.cursor[m.page];
  auto& top = m.top[m.page];
  if (cursor < top) top = cursor;
  else if (cursor >= top + kVisible) top = cursor + 1 - kVisible;
  menu_show(s);
  return true;
}
