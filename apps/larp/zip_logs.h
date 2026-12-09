#pragma once

#include <expected>
#include <filesystem>
#include <ostream>
#include <string>
#include <string_view>

namespace larp::app {

// Matches the released install layout: bin/larp.exe, ../logs, ../data.
// Only known diagnostic files are collected, never saves or game files.
[[nodiscard]] std::expected<std::filesystem::path, std::string> zip_logs(
    const std::filesystem::path& bin_dir, const std::filesystem::path& data_dir,
    std::string_view username, std::string_view userprofile, std::ostream& output);

// Resolve the executable and environment using native Unicode paths on Windows.
int zip_logs_command();

}  // namespace larp::app
