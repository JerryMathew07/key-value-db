#pragma once

#include <optional>
#include <string>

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
