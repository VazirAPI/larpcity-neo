// See larp/hle/pending.h. The interface lists `QueryApiImpl` asks for under
// these names are the ported modules' own. The fourth batch (net, dsp,
// audio) has no runtime interface and adds nothing. The sixth batch
// (gameinput) forwards input to the settings menu.
#include "larp/hle/pending.h"
#include "larp/hle/settings.h"

#include "larp/hle/modules/display.h"
#include "larp/hle/modules/storage.h"
#include "larp/hle/modules/xgame.h"
#include "larp/hle/modules/xgamesave.h"
#include "larp/hle/modules/xstore.h"
#include "larp/hle/modules/xsystem.h"

namespace larp::hle::pending {

std::span<const xgameruntime::Interface> xsystem_interfaces() noexcept { return xsystem::interfaces(); }
std::span<const xgameruntime::Interface> xgame_interfaces() noexcept { return xgame::interfaces(); }
std::span<const xgameruntime::Interface> storage_interfaces() noexcept { return storage::interfaces(); }
std::span<const xgameruntime::Interface> display_interfaces() noexcept { return display::interfaces(); }
std::span<const xgameruntime::Interface> xgamesave_interfaces() noexcept { return xgamesave::interfaces(); }
std::span<const xgameruntime::Interface> xstore_interfaces() noexcept { return xstore::interfaces(); }

namespace settings {

bool input(u32 held, bool anything) noexcept { return hle::settings::menu_input(held, anything); }

}  // namespace settings

}  // namespace larp::hle::pending
