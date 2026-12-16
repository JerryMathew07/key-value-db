#pragma once

#include "log_record.h"

#include <filesystem>

class LogWriter {
public:
    explicit LogWriter(const std::filesystem::path& path);

    // Take exclusive ownership of an open, writable descriptor.
    // The caller must not close it, even if construction throws.
    // This constructor does not synchronize the parent directory.
    explicit LogWriter(int owned_fd);

    ~LogWriter() noexcept;

    LogWriter(const LogWriter&) = delete;
    LogWriter& operator=(const LogWriter&) = delete;

    void append(const LogRecord& record);

private:
    int fd_ = -1;
    bool failed_ = false;
};
