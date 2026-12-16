#pragma once

#include <optional>
#include <string>
#include <cstdint>
#include <cstddef>

namespace log_format {

inline constexpr std::size_t header_fields_size = 13;
inline constexpr std::size_t checksum_size = 4;
inline constexpr std::size_t header_size =
    header_fields_size + checksum_size;

inline constexpr std::size_t max_key_size = 64 * 1024;
inline constexpr std::size_t max_value_size = 16 * 1024 * 1024;

} // namespace log_format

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

// Accepts exactly the 17-byte KVD2 header.
// Validates the header checksum, operation, and size limits.
// Returns the complete record size, including the checksum.
std::optional<std::uint64_t> record_size_from_header(
    const std::string& header);
