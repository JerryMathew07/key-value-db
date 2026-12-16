#include "database.h"
#include "key_value_store.h"
#include "log_compaction.h"
#include "log_record.h"
#include "log_replay.h"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>

namespace {

namespace fs = std::filesystem;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Function>
void require_failure(Function operation, const std::string& message) {
    bool rejected = false;

    try {
        operation();
    } catch (const std::exception&) {
        rejected = true;
    }

    require(rejected, message);
}

class TempDirectory {
public:
    TempDirectory() {
        char pattern[] = "/tmp/kvdb-compaction-test-XXXXXX";
        const char* created = ::mkdtemp(pattern);

        if (created == nullptr) {
            throw std::runtime_error("Could not create test directory");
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

std::string read_file_bytes(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);

    if(!input) {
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

} // namespace

int main() {
    try {
        TempDirectory directory;
        const auto path = directory.path() / "database.kvlog";

        const std::string binary_key("a\0b", 3);
        const std::string binary_value("x\n\0y", 4);

        // Remove obsolete history while preserving current values.
        {
            Database database(path);

            database.set("name", "Jerry");
            database.set("name", "Mathew");
            database.set("city", "Buffalo");

            require(database.remove("city"), "City should exist");

            database.set("", "");
            database.set(binary_key, binary_value);

            const auto size_before = fs::file_size(path);

            const auto expected_size =
                encode_record({
                    LogOperation::Set, "name", "Mathew"
                }).size() +
                encode_record({
                    LogOperation::Set, "", ""
                }).size() +
                encode_record({
                    LogOperation::Set, binary_key, binary_value
                }).size();

            database.compact();

            require(fs::file_size(path) == expected_size,
                    "Compacted log should contain only current values");

            require(fs::file_size(path) < size_before,
                    "Obsolete history should be removed");

            const auto name = database.get("name");
            const auto empty = database.get("");
            const auto binary = database.get(binary_key);

            require(name && *name == "Mathew",
                    "Latest value must remain");

            require(empty && empty->empty(),
                    "Empty value must remain");

            require(binary && *binary == binary_value,
                    "Binary data must remain");

            require(!database.get("city"),
                    "Deleted key must stay absent");

            // Replay the replacement file independently.
            {
                KeyValueStore replayed;
                std::ifstream input(path, std::ios::binary);

                const auto result = replay_log(input, replayed);

                require(result.records_applied == 3,
                        "Compaction should write one record per live key");

                require(!result.incomplete_tail,
                        "Replacement log must contain complete records");

                const auto value = replayed.get(binary_key);

                require(value && *value == binary_value,
                        "Replacement must preserve binary data on disk");
            }

            database.compact();

            require(fs::file_size(path) == expected_size,
                    "Repeated compaction should not grow the log");

            database.set("name", "Updated");

            require(database.remove(binary_key),
                    "Deletion after compaction should succeed");
        }

        // Later writes must reach the replacement file.
        {
            Database database(path);

            const auto name = database.get("name");
            const auto empty = database.get("");

            require(name && *name == "Updated",
                    "Post-compaction overwrite must survive reopening");

            require(!database.get(binary_key),
                    "Post-compaction deletion must survive reopening");

            require(!database.get("city"),
                    "Old deletion must survive");

            require(empty && empty->empty(),
                    "Empty value must survive");

            database.compact();
            database.set("city", "Toronto");
        }

        {
            Database database(path);
            const auto city = database.get("city");

            require(city && *city == "Toronto",
                    "Writing after compaction of a recovered store must work");
        }

        // Test empty databases and databases with only deleted history.
        const auto empty_path = directory.path() / "empty.kvlog";

        {
            Database database(empty_path);
            database.compact();

            require(fs::file_size(empty_path) == 0,
                    "Compacting a new empty database should produce zero bytes");

            database.set("gone", "value");
            database.remove("gone");
            database.compact();

            require(fs::file_size(empty_path) == 0,
                    "Deleting all keys then compacting should empty the log");
        }

        {
            Database database(empty_path);

            require(!database.get("gone"),
                    "Deleted key must not reappeaar");

            database.set("new", "value");
        }

        {
            Database database(empty_path);
            const auto value = database.get("new");

            require(value && *value == "value",
                    "An empty compacted log must accept persistent writes");
        }

        // Force rename failure and verify temporary-file cleanup.
        {
            const auto blocked = directory.path() / "blocked.kvlog";
            fs::create_directory(blocked);

            KeyValueStore store;
            store.set("key", "value");

            require_failure(
                [&] {compact_log_file(blocked, store); },
                "Replacing a directory with a log should fail");

            require(fs::is_directory(blocked),
                    "Failed replacement must preserve the destination");

            for (const auto& entry :
                 fs::directory_iterator (directory.path())) {

                const auto name = entry.path().filename().string();

                require(name.find("blocked.kvlog.compact-") != 0,
                        "Failed compaction should clean up its temporary file");
            }
        }

        // Deliberately hide the parent to force creation failure.
        {
            const auto parent = directory.path() / "parent";
            const auto moved = directory.path() / "moved-parent";

            fs::create_directory(parent);

            const auto failure_path = parent / "database.kvlog";

            {
                Database database(failure_path);
                database.set("safe", "value");

                const auto original = read_file_bytes(failure_path);

                fs::rename(parent, moved);

                require_failure(
                    [&] { database.compact(); },
                    "Missing parent should make compaction fail");

                require(
                    read_file_bytes(moved / "database.kvlog") == original,
                    "Failure before replacement must preserve the old log");

                require_failure(
                    [&] { database.get("safe"); },
                    "Reads must be blocked after compaction failure");

                require_failure(
                    [&] { database.set("other", "value"); },
                    "Writes must be blocked after compaction failure");

                require_failure(
                    [&] { database.remove("safe"); },
                    "Deletes must be blocked after compaction failure");

                require_failure(
                    [&] { database.compact(); },
                    "Compaction must be blocked after compaction failure");
            }

            fs::rename(moved, parent);

            Database recovered(failure_path);
            const auto value = recovered.get("safe");

            require(value && *value == "value",
                    "Original log should remain recoverable after failure");
        }

        std::cout << "All compaction tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
