#pragma once

#include "log_record.h"

#include <filesystem>

class LogWriter {
public:
    explicit LogWriter(const std::filesystem::path& path);
    ~LogWriter() noexcept;

    LogWriter(const LogWriter&) = delete;
    LogWriter& operator=(const LogWriter&) = delete;

    void append(const LogRecord& record);

private:
    int fd_ = -1;
    bool failed_ = false;
};
