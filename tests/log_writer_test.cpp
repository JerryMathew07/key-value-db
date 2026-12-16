#include "log_writer.h"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace fs = std::filesystem;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void require_closed(int fd) {
    errno = 0;

    const int result = ::fcntl(fd, F_GETFD);
    const int error = errno;

    require(result == -1 && error == EBADF,
            "Writer should close the owned descriptor");
}

class TemporaryDirectory {
public:
    TemporaryDirectory() {
        char pattern[] = "/tmp/kvdb-log-test-XXXXXX";

        const char* created = ::mkdtemp(pattern);

        if (created == nullptr) {
            throw std::runtime_error(
                "Could not create temporary test directory");
        }

        path_ = created;
    }

    ~TemporaryDirectory() noexcept {
        std::error_code error;
        fs::remove_all(path_, error);
    }

    TemporaryDirectory(const TemporaryDirectory&) = delete;
    TemporaryDirectory& operator=(const TemporaryDirectory&) = delete;

    const fs::path& path() const {
        return path_;
    }

private:
    fs::path path_;
};

std::string read_bytes(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);

    if(!input) {
        throw std::runtime_error("Could not open test log");
    }

    const std::string bytes{
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()
    };

    if (input.bad()) {
        throw std::runtime_error("Could not read test log");
    }

    return bytes;
}

int main() {
    try {
        TemporaryDirectory directory;
        const auto path = directory.path() / "database.log";

        const LogRecord first{
            LogOperation::Set, "name", "Jerry"
        };

        const LogRecord second{
            LogOperation::Set, "city", "Buffalo"
        };

        const LogRecord deletion{
            LogOperation::Delete, "name", ""
        };

        std::string expected =
            encode_record(first) + encode_record(second);

        {
            LogWriter writer(path);

            require(fs::exists(path),
                    "Opening a new log should create the file");

            require(read_bytes(path).empty(),
                    "A new log should initially be empty");

            writer.append(first);
            writer.append(second);

            require(read_bytes(path) == expected,
                    "Record should be appended in order");
        }

        // Reopening must preserve the existing records.
        {
            LogWriter writer(path);

            require(read_bytes(path) == expected,
                    "Reopening shohuld not truncate the log");

            writer.append(deletion);
        }

        expected += encode_record(deletion);

        require(read_bytes(path) == expected,
                "Append after reopening should preserve earlier records");

        // Invalid input must not change file or disable the writer.
        {
            LogWriter writer(path);
            bool rejected = false;

            try {
                writer.append({
                    LogOperation::Delete, "name", "unexpected"
                });
            } catch (const std::invalid_argument&) {
                rejected = true;
            }

            require(rejected,
                    "Invalid record should be rejected");

            require(read_bytes(path) == expected,
                    "Invalid record should not change the log");

            writer.append(first);
        }

        expected += encode_record(first);

        require(read_bytes(path) == expected,
                "Writer should remain usable after invalid input");

        // Excercise more than one iteration of the write loop.
        const LogRecord large{
            LogOperation::Set,
            "large",
            std::string(1024 * 1024 + 100, 'x')
        };

        {
            LogWriter writer(path);
            writer.append(large);
        }

        expected += encode_record(large);

        require(read_bytes(path) == expected,
                "A large record should be written completely");

        // The writer does not create missing parent directories.
        bool rejected_path = false;

        try {
            LogWriter writer(
                directory.path() / "missing" / "database.log");
        } catch (const std::system_error&) {
            rejected_path = true;
        }

        require(rejected_path,
                "A missing parent directory should produce an error");

        // Test decriptor ownership and append behavior.
        {
            const auto adopted_path = directory.path() / "adopted.log";

            {
                LogWriter seed(adopted_path);
                seed.append(first);
            }

            // Opens at offset zero without append  mode.
            const int adopted_fd = ::open(adopted_path.c_str(), O_WRONLY);

            require(adopted_fd != -1,
                    "Could not open adoptioin test file");

            {
                LogWriter writer(adopted_fd);

                const int status_flags = ::fcntl(adopted_fd, F_GETFL);
                const int descriptor_flags = ::fcntl(adopted_fd, F_GETFD);

                require(
                    status_flags != -1 &&
                    (status_flags & O_APPEND) != 0,
                    "Adopted desccriptor should use append mode");

                require(
                    descriptor_flags != -1 &&
                    (descriptor_flags & FD_CLOEXEC) != 0,
                    "Adopted descriptor should close on exec");

                writer.append(second);
            }

            require_closed(adopted_fd);

            require(
                read_bytes(adopted_path) ==
                    encode_record(first) + encode_record(second),
                "Adopted writer should preserve existing records");

            const int read_only_fd = ::open(adopted_path.c_str(), O_RDONLY);

            require(read_only_fd != -1,
                    "Could not open read-only test descriptor");

            bool rejected_descriptor = false;

            try {
                LogWriter writer(read_only_fd);
            } catch (const std::invalid_argument&) {
                rejected_descriptor = true;
            }

            require(rejected_descriptor,
                    "Read-only descriptor should be rejected");

            require_closed(read_only_fd);

            require(
                read_bytes(adopted_path) ==
                    encode_record(first) + encode_record(second),
                "Failed adoption sshould preserve file contents");
        }

        std::cout << "All log writer tests passes\\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
