#include "../apps/larp/cli.h"
#include "../apps/larp/zip_logs.h"
#include <cstdlib>
#include <iostream>

int main(int argc, char** argv) {
  std::vector<std::string> args(argv + 1, argv + argc);
  const auto cli = larp::app::parse(args);
  if (!cli) { std::cerr << cli.error(); return 2; }
  if (cli->command == larp::app::Command::ZipLogs) {
    const auto env = [](const char* key) { const auto value = std::getenv(key); return value ? value : ""; };
    const auto bin = env("ZIP_TEST_BIN");
    if (!*bin) return larp::app::zip_logs_command();
    const auto result = larp::app::zip_logs(bin, env("LARP_DATA_DIR"), env("USERNAME"), env("USERPROFILE"), std::cout);
    if (!result) { std::cerr << result.error(); return 1; }
  }
  return 0;
}
