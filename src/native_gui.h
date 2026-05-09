#pragma once

#include <filesystem>
#include <string>

namespace forge {

// Shows a native folder picker. Returns false if the user cancels.
bool pick_folder(std::filesystem::path& out_path);

// Opens a generated file with the OS default application.
void open_file_with_default_app(const std::filesystem::path& path);

} // namespace forge
