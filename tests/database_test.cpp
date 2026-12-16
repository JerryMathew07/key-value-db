#include "database.h"
#include "log_record.h"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <initializer_list>
#include <iterator>

namespace {

namespace fs = std::filesystem;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

class TempDirectory {
public:
    TempDirectory() {
        char pattern[] = "/tmp/kvdb-database-test-XXXXXX";

        const char* created = ::mkdtemp(pattern);

        if (created == nullptr) {
            throw std::runtime_error(
                "Could not create temporary directory");
        }

        path_ = created;
    }

    ~TempDirectory() noexcept {
        std::error_code error;
        fs::remove_all(path_, error);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const fs::path& path() const {
        return path_;
    }

private:
    fs::path path_;
};

void append_file_bytes(
    const fs::path& path,
    const std::string& bytes) {

    std::ofstream output(
        path,
        std::ios::binary | std::ios::app);

    if (!output) {
        throw std::runtime_error(
            "Could not open test file for appending");
    }

    output.write(
        bytes.data(),
        static_cast<std::streamsize>(bytes.size()));

    output.close();

    if(!output) {
        throw std::runtime_error(
            "Could not append test bytes");
    }
}

std::string read_file_bytes(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);

    if (!input) {
        throw std::runtime_error("Could not open test file");
    }

    const std::string bytes{
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()
    };

    if (input.bad()) {
        throw std::runtime_error("Could not read test file");
    }

    return bytes;
}

void require_database_rejected(const fs::path& path) {
    bool rejected = false;

    try {
        Database database(path);
    } catch (const std::runtime_error&) {
        rejected = true;
    }

    require(
        rejected,
        "Database should reject this path: " + path.string());
}

} // namespace

int main() {
    try {
        TempDirectory directory;
        const auto path = directory.path() / "database.kvlog";

        const std::string binary_value("a\0b", 3);

        // Create a database and write initial values.
        {
            Database database(path);

            require(fs::exists(path),
                    "Opening a new database should create its log");

            require(!database.get("missing"),
                    "Missing key should not have a value");

            database.set("name", "Jerry");
            database.set("city", "Buffalo");
            database.set("binary", binary_value);
            database.set("", "");

            const auto name = database.get("name");

            require(name && *name == "Jerry",
                    "SET should update the current store");
        }

        // Reopen, check persistence, overwrite and delete.
        {
            Database database(path);

            const auto name = database.get("name");
            const auto city = database.get("city");
            const auto binary = database.get("binary");
            const auto empty = database.get("");

            require(name && *name == "Jerry",
                    "Name should survive reopening");

            require(city && *city == "Buffalo",
                    "City should survive reopening");

            require(binary && *binary == binary_value,
                    "Embedded null bytes should survive reopening");

            require(empty && empty->empty(),
                    "Empty key and value should survive reopening");

            database.set("name", "Mathew");

            require(database.remove("city"),
                    "Deleting an existing key should return true");

            require(!database.get("city"),
                    "Deleted key should immediately disappear");

            const auto size_before = fs::file_size(path);

            require(!database.remove("missing"),
                    "Deleting a missing key should return false");

            require(fs::file_size(path) == size_before,
                    "Deleting a missing key should not append a record");
        }

        // Verify that overwrites and deletions are persistent.
        {
            Database database(path);

            const auto name = database.get("name");

            require(name && *name == "Mathew",
                    "Overwrite should survive reopening");

            require(!database.get("city"),
                    "Deletion should survive reopening");
        }

        // Simulate an incomplete final record.
        const auto valid_size = fs::file_size(path);

        const std::string incomplete = encode_record({
            LogOperation::Set, "name", "Incomplete"
        });

        append_file_bytes(path, incomplete.substr(0, 8));

        // Construction must repair the log before opening the writer.
        {
            Database database(path);

            require(fs::file_size(path) == valid_size,
                    "Construction should remove an incomplete tail");

            const auto name = database.get("name");

            require(name && *name == "Mathew",
                    "Incomplete operation should not change the value");

            database.set("city", "Toronto");
        }

        // New writes after recovery must also survive reopening.
        {
            Database database(path);

            const auto city = database.get("city");

            require(city && *city == "Toronto",
                    "Writes after recovery should survive reopening");
        }

        // Complete corruption must prevent construction.
        {
            std::string corrupted = encode_record({
                LogOperation::Set, "name", "Corrupted"
            });

            corrupted[log_format::header_size] = 'X';
            append_file_bytes(path, corrupted);

            const auto size_before = fs::file_size(path);
            bool rejected = false;

            try {
                Database database(path);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(rejected,
                    "Construction should reject checksum corruption");

            require(fs::file_size(path) == size_before,
                    "Corruption should not trigger tail truncation");
        }

        // Linked files must be rejected before replay or tail repair.
        for (const bool incomplete_tail : {false, true}) {
            const std::string label =
                incomplete_tail ? "partial" : "complete";

            const auto target =
                directory.path() / (label + ".kvlog");

            const auto symbolic =
                directory.path() / (label + "-symlink.kvlog");

            const auto hard =
                directory.path() / (label + "-hardlink.kvlog");

            const auto record = encode_record({
                LogOperation::Set, "safe", "value"
            });

            const std::string original =
                record + (incomplete_tail ? record.substr(0, 8) : "");

            append_file_bytes(target, original);

            fs::create_symlink(target.filename(), symbolic);
            require_database_rejected(symbolic);

            require(
                fs::is_symlink(symbolic),
                "Rejection must preserve the symbolic link");

            require(
                read_file_bytes(target) == original,
                "Symbolic-link rejection must not modify the target");

            fs::create_hard_link(target, hard);

            // Both names refer to a file with two hard links.
            require_database_rejected(target);
            require_database_rejected(hard);

            require(
                fs::equivalent(target, hard),
                "Rejection must preserve the hard-link relationship");

            require(
                read_file_bytes(target) == original &&
                    read_file_bytes(hard) == original,
                "Hard-link rejection must not modify either name");

            // Once the extra links are removed, normal recovery must work.
            fs::remove(symbolic);
            fs::remove(hard);

            {
                Database database(target);
                const auto value = database.get("safe");

                require(
                    value && *value == "value",
                    "An ordinary file must still open successfully");

                require(
                    read_file_bytes(target) == record,
                    "Normal recovery should retain only complete records");
            }
        }

        // A dangling symbolic link must not create its target.
        {
            const auto target =
                directory.path() / "missing-target.kvlog";

            const auto symbolic =
                directory.path() / "dangling.kvlog";

            fs::create_symlink(target.filename(), symbolic);

            require_database_rejected(symbolic);

            require(
                fs::is_symlink(symbolic),
                "Rejection must preserve a dangling symbolic link");

            require(
                !fs::exists(target),
                "Rejection must not create the missing target");
        }

        // Existing directories cannot be database files.
        {
            const auto folder = directory.path() / "not-a-log";

            fs::create_directory(folder);
            require_database_rejected(folder);

            require(
                fs::is_directory(folder) && fs::is_empty(folder),
                "Rejection must preserve the directory");
        }

        std::cout << "All database tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
