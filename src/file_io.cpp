#include "file_io.h"

#include <cerrno>
#include <fcntl.h>
#include <system_error>
#include <unistd.h>

namespace file_io {

void sync_fd(int fd) {
    while (::fsync(fd) == -1) {
        if (errno == EINTR) {
            continue;
        }

        throw std::system_error(
            errno,
            std::generic_category(),
            "Could not synchronize file descriptor");
    }
}

void sync_directory(const std::filesystem::path& directory) {
    const int fd = ::open(
        directory.c_str(),
        O_RDONLY | O_DIRECTORY | O_CLOEXEC);

    if (fd == -1) {
        throw std::system_error(
            errno,
            std::generic_category(),
            "Could not open directory for synchronization");
    }

    try {
        sync_fd(fd);
    } catch (...) {
        ::close(fd);
        throw;
    }

    ::close(fd);
}

} // namespace file_io
