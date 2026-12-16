#include "log_writer.h"

#include "file_io.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unistd.h>

namespace {

void sync_parent_directory(const std::filesystem::path& path) {
    const auto parent = path.has_parent_path()
        ? path.parent_path()
        : std::filesystem::path(".");

    file_io::sync_directory(parent);
}
} // namespace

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
        file_io::sync_fd(fd_);
        sync_parent_directory(path);
    } catch (...) {
        ::close(fd_);
        fd_ = -1;
        throw;
    }
}

LogWriter::LogWriter(int owned_fd)
    : fd_(owned_fd) {

    if (fd_ < 0) {
        throw std::invalid_argument(
            "Cannot adopt a negative file descriptor");
    }

    try {
        const int status_flags = ::fcntl(fd_, F_GETFL);

        if (status_flags == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Could not inspect adopted file descriptor");
        }

        if ((status_flags & O_ACCMODE) == O_RDONLY) {
            throw std::invalid_argument(
                "Log writer requires a writable file descriptor");
        }

        if (::fcntl(fd_, F_SETFL, status_flags | O_APPEND) == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Could not enable append mode");
        }

        const int descriptor_flags = ::fcntl(fd_, F_GETFD);

        if (descriptor_flags == -1) {
            throw std::system_error(
                errno,
                std::generic_category(),
                "Could not inspect descriptor flags");
        }

        if (::fcntl(
                fd_,
                F_SETFD,
                descriptor_flags | FD_CLOEXEC) == -1) {

            throw std::system_error(
                errno,
                std::generic_category(),
                "Could not enable close-on-exec");
        }

        // Alse synchronize an empty temporary file.
        file_io::sync_fd(fd_);
    } catch(...) {
        // Ownership transfers on entry, even if construction fails.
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

        file_io::sync_fd(fd_);
    } catch (...) {
        // A partial record may remain, or durability may be uncertain.
        failed_ = true;
        throw;
    }
}
