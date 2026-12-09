#include "inspect.h"

#include <iostream>

#include "larp/core/platform.h"
#include "larp/pe/inspect.h"
namespace larp::app {
int inspect(const InspectArgs& args) {
  const auto path = Path(std::u8string(args.file.begin(), args.file.end()));
  auto file = MappedFile::open_read(path);
  if (!file) {
    std::cerr << "Error: reading " << args.file << ": " << errc_text(file.error().code) << " (" << file.error().hr
              << ")\n";
    return 1;
  }
  Arena arena;
  auto info = pe::ImageInfo::parse(file->bytes(), arena);
  if (!info) {
    std::cerr << "Error: parsing " << args.file << ": " << errc_text(info.error().code) << '\n';
    return 1;
  }
  pe::inspect_summary(*info, file->bytes(), args.file, args.imports, args.exports, std::cout);
  return 0;
}
}  // namespace larp::app
