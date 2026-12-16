#pragma once

#include "key_value_store.h"

#include <filesystem>

// Replace the log with one SET record for each current key.
// The caller must cloae its writer before calling this function.
// The destination must not be a symbolic link or a multiply linked file.
// Only one process may access this database at a time.
void compact_log_file(
    const std::filesystem::path& path,
    const KeyValueStore& store);
