#include "log_writer.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unistd.h>

namespace {
    void sync_file(int fd) {
        while (::fsync(fd) == -1) {
            if (errno == EINTR) {
                continue;
            }

            throw std::system_error(
                errno,
                std::generic_category(),
                "Could not synchronize log storage");
        }
    }

    void sync_parent_directory(const std::filesystem::path& path) {
        const auto parent = path.has_parent_path()
            ? path.parent_path()
            : std::filesystem::path(".");

        const int directory_fd = ::open(
            parent.c_str(),
            O_RDONLY | O_DIRECTORY | O_CLOEXEC);

        if (directory_fd == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Could not open log directory");
        }

        try {
            sync_file(directory_fd);
        } catch (...) {
            ::close(directory_fd);
            throw;
        }

        ::close(directory_fd);
    }
}

LogWriter::LogWriter(const std::filesystem::path& path) {
    fd_ = ::open(
        path.c_str(),
        O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC,
        0600);

    if (fd_ == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Could not open log file");
    }

    try {
        // Synchronize the file and its directory entry.
        sync_file(fd_);
        sync_parent_directory(path);
    } catch (...) {
        ::close(fd_);
        fd_ = -1;
        throw;
    }
}

LogWriter::~LogWriter() noexcept {
    if (fd_ != -1) {
        ::close(fd_);
    }
}

void LogWriter::append(const LogRecord& record) {
    if (failed_) {
        throw std::runtime_error(
            "Log writer is unusable after an I/O failure");
    }

    // Validate and encode before writing anything.
    const std::string bytes = encode_record(record);

    try {
        std::size_t written = 0;

        // Bound each write request to one MiB.
        constexpr std::size_t maximum_write_size = 1024 * 1024;

        while (written < bytes.size()) {
            const std::size_t count = std::min(
                bytes.size() - written,
                maximum_write_size);

            const auto result = ::write(
                fd_,
                bytes.data() + written,
                count);

            if (result == -1) {
                if (errno == EINTR) {
                    continue;
                }

                throw std::system_error(
                    errno,
                    std::generic_category(),
                    "Could not append log record");
            }

            if (result == 0) {
                throw std::runtime_error(
                    "Log write made no progress");
            }

            written += static_cast<std::size_t>(result);
        }

        sync_file(fd_);
    } catch (...) {
        // A partial record may remain, or durability may be uncertain.
        failed_ = true;
        throw;
    }
}
