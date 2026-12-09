#include <iostream>

#include "../apps/larp/cli.h"
#include "../apps/larp/inspect.h"
#ifdef _WIN32
#include <windows.h>
#endif
int dispatch(const std::vector<std::string>& args) {
  const auto cli = larp::app::parse(args);
  if (!cli) {
    std::cerr << cli.error();
    return 2;
  }
  if (cli->command == larp::app::Command::Help) {
    std::cout << larp::app::usage();
    return 0;
  }
  if (cli->command != larp::app::Command::Inspect) return 2;
  return larp::app::inspect(cli->inspect);
}
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  std::vector<std::string> args;
  for (int i = 1; i < argc; ++i) {
    const std::wstring_view wide(argv[i]);
    const int size =
        WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string arg(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), arg.data(), size, nullptr, nullptr);
    args.push_back(std::move(arg));
  }
  return dispatch(args);
}
#else
int main(int argc, char** argv) { return dispatch(std::vector<std::string>(argv + 1, argv + argc)); }
#endif
