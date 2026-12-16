#pragma once

#include "key_value_store.h"

#include <cstddef>
#include <cstdint>
#include <istream>

struct ReplayResult {
    std::uint64_t valid_bytes = 0;
    std::size_t records_applied = 0;
    bool incomplete_tail = false;
};

// Replay into an initially empty store.
// Throws on malformed records, checksum failures, or input error.
ReplayResult replay_log(
    std::istream& input,
    KeyValueStore& store);


