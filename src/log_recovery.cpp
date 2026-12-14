#include "log_recovery.h"

#include <cerrno>
#include <cstdint>
#include <fcntl.h>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <unistd.h>

namespace {

void truncate_and_sync(
    const std::filesystem::path& path,
    std::uint64_t valid_bytes) {

    const auto maximum_offset =
        static_cast<std::uint64_t>(
            std::numeric_limits<off_t>::max());

    if (valid_bytes > maximum_offset) {
        throw std::runtime_error(
            "Recovered log size exceeeds the supported file size");
    }

    // Do not crete the file here: replay already opened an existing log.
    const int fd = ::open(
        path.c_str(),
        O_WRONLY | O_CLOEXEC);

    if(fd == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Could not open log for recovery");
    }

    try {
        const auto length = static_cast<off_t>(valid_bytes);

        while (::ftruncate(fd, length) == -1) {
            if (errno == EINTR) {
                continue;
            }

            throw std::system_error(
                errno,
                std::generic_category(),
                "Could not truncate incomplete log tail");
        }

        while (::fsync(fd) == -1) {
            if (errno == EINTR) {
                continue;
            }

            throw std::system_error(
                errno,
                std::generic_category(),
                "Could not synchronize recovered log");
        }
    } catch (...) {
        ::close(fd);
        throw;
    }

    ::close(fd);
}

} // namespace

ReplayResult recover_log_file(
    const std::filesystem::path& path,
    KeyValueStore& store) {

    std::ifstream input (path, std::ios::binary);

    if (!input.is_open()) {
        std::error_code error;
        const bool exists = std::filesystem::exists(path, error);

        if (error) {
            throw std::system_error(
                error,
                "Could not inspect log file");
        }

        if (!exists) {
            return {};
        }

        throw std::runtime_error(
            "Could not open existing log for replay");
    }

    // if replay throws, no truncation is attempted.
    const auto result = replay_log(input, store);

    input.close();

    if (result.incomplete_tail) {
        truncate_and_sync(path, result.valid_bytes);
    }

    return result;
}
