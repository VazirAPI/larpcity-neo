#pragma once
#include <ostream>

#include "larp/pe/image.h"
namespace larp::pe {
// Format parsed metadata without mapping or executing any part of the image.
void inspect_summary(const ImageInfo&, std::span<const u8> bytes, std::string_view label, bool list_imports,
                     bool list_exports, std::ostream&);
}  // namespace larp::pe
