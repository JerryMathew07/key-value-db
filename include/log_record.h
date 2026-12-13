#pragma once

#include <optional>
#include <string>
#include <cstdint>

enum class LogOperation {
    Set = 1,
    Delete = 2
};

struct LogRecord {
    LogOperation operation;
    std::string key;
    std::string value;
};

std::string encode_record(const LogRecord& record);

std::optional<LogRecord> decode_record(const std::string& bytes);

// Accepts exactly the 13-byte header.
// Returns the complete record size, including the checksum.
std::optional<std::uint64_t> record_size_from_header(
    const std::string& header);
