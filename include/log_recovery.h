#pragma once

#include "log_replay.h"

#include <filesystem>

// Replay the file into an initially empty store.
//
// A missing file represents a new database; this function does not create it.
//
// If replay reports an incomplete tail, remove that tail and synchronize
// the truncation before returning.
//
// On failure, discard the store: some records may already have been applied.
ReplayResult recover_log_file(
    const std::filesystem::path& path,
    KeyValueStore& store);
