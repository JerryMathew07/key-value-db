#pragma once

#include <filesystem>

namespace file_io {

// Synchronize an open file or directory.
// The caller retains ownership: this function never closes fd.
void sync_fd(int fd);

// Open, synchronize, and close a directory.
void sync_directory(const std::filesystem::path& directory);

} // namespace file_io
