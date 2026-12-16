#include "key_value_store.h"
#include "log_record.h"
#include "log_recovery.h"
#include "log_writer.h"
#include "checksum.h"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>
#include <cstdint>
#include <initializer_list>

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
        char pattern[] = "/tmp/kvdb-recovery-test-XXXXXX";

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

void write_file_bytes(
    const fs::path& path,
    const std::string& bytes) {

    std::ofstream output(
        path,
        std::ios::binary | std::ios::trunc);

    if (!output) {
        throw std::runtime_error(
            "Could not open test log for writing");
    }

    output.write(
        bytes.data(),
        static_cast<std::streamsize>(bytes.size()));

    output.close();

    if (!output) {
        throw std::runtime_error(
            "Could not write test log");
    }
}

std::string read_file_bytes(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);

    if(!input) {
        throw std::runtime_error(
            "Could not open test log for reading");
    }

    const std::string bytes{
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()
    };

    if (input.bad()) {
        throw std::runtime_error(
            "Could not read test log");
    }

    return bytes;
}

} // namespace

int main() {
    try {
        TempDirectory directory;
        const auto path = directory.path() / "database.log";

        const std::string first = encode_record({
            LogOperation::Set, "name", "Jerry"
        });

        const std::string overwrite = encode_record({
            LogOperation::Set, "name", "Mathew"
        });

        // A missing log represents a new database.
        {
            KeyValueStore store;

            const auto result = recover_log_file(path, store);

            require(result.valid_bytes == 0,
                    "Missing log should contain zero valid bytes");

            require(result.records_applied == 0,
                    "Missing log should apply no record");

            require(!result.incomplete_tail,
                    "Missing log should not count as incomplete");

            require(!fs::exists(path),
                    "Recovery should not create a missing log");
        }

        // An existing empty log is valid.
        {
            write_file_bytes(path, "");

            KeyValueStore store;
            const auto result = recover_log_file(path, store);

            require(result.records_applied == 0,
                    "Empty log should apply no records");

            require(!result.incomplete_tail,
                    "Empty log should not count as incomplete");

            require(fs::file_size(path) == 0,
                    "Empty log should remain empty");
        }

        // A complete log is replayed without changing its bytes.
        {
            const std::string log = first + overwrite;
            write_file_bytes(path, log);

            KeyValueStore store;
            const auto result = recover_log_file(path,store);

            const auto value = store.get("name");

            require(value && *value == "Mathew",
                    "Recovery should restore the latest value");

            require(result.records_applied == 2,
                    "Recovery should apply both records");

            require(result.valid_bytes == log.size(),
                    "Complete log should contain only valid bytes");

            require(!result.incomplete_tail,
                    "Complete log should not require repair");

            require(read_file_bytes(path) == log,
                    "Recovery should preserve a complete log");
        }

        // Remove partial headers and partial payloads.
        // Then verify that new records can be appended and replayed.
        for(const std::size_t prefix_length :
            {std::size_t(5), log_format::header_size + 1}) {

            write_file_bytes(
                path,
                first + overwrite.substr(0, prefix_length));

            KeyValueStore store;
            const auto result = recover_log_file(path, store);

            require(result.incomplete_tail,
                    "Recovery should report an incomplete tail");

            require(result.records_applied == 1,
                    "Only the complete record should be applied");

            require(result.valid_bytes == first.size(),
                    "Valid bytes should end after the first record");

            const auto recovered = store.get("name");

            require(recovered && *recovered == "Jerry",
                    "Incomplete overwrite should not be applied");

            require(read_file_bytes(path) == first,
                    "Recovery should remove the incomplete tail");

            {
                LogWriter writer(path);

                writer.append({
                    LogOperation::Set, "name", "Mathew"
                });
            }

            require(read_file_bytes(path) == first + overwrite,
                    "New record should follow the valid prefix");

            KeyValueStore reopened_store;

            const auto reopened =
                recover_log_file(path, reopened_store);

            const auto value = reopened_store.get("name");

            require(value && *value == "Mathew",
                    "Reopening should restore the appended value");

            require(reopened.records_applied == 2,
                    "Reopening should apply both complete records");

            require(!reopened.incomplete_tail,
                    "Repaired and appended log should be complete");
        }

        // An incomplete first record is removed completely.
        {
            write_file_bytes(path, first.substr(0, 5));

            KeyValueStore store;
            const auto result = recover_log_file(path, store);

            require(result.incomplete_tail,
                    "Partial first record should require repair");

            require(result.valid_bytes == 0,
                    "Partial first record has no valid prefix");

            require(result.records_applied == 0,
                    "Partial first record should not be applied");

            require(fs::file_size(path) == 0,
                    "Partial first record should be removed");
        }

        // A checksum mismatch must fail without modifying the file.
        {
            std::string corrupted = overwrite;
            corrupted[log_format::header_size] = 'X';

            const std::string log = first + corrupted;
            write_file_bytes(path, log);

            KeyValueStore store;
            bool rejected = false;

            try {
                recover_log_file(path, store);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(rejected,
                    "Recovery should reject a checksum mismatch");

            require(read_file_bytes(path) == log,
                    "Recovery should preserve a corrupted log");
        }

        // An invalid header must also leave the file unchanged.
        {
            std::string invalid = first;
            invalid[0] = 'X';

            write_file_bytes(path, invalid);

            KeyValueStore store;
            bool rejected = false;

            try {
                recover_log_file(path, store);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(rejected,
                    "Recovery should reject an invalid header");

            require(read_file_bytes(path) == invalid,
                    "Invalid header should not trigger truncation");
        }

        // Corrupt a middle record's length while staying below the limits.
        // Neither that record nor the valid following record may be removed.
        for (const std::size_t offset :
             {std::size_t{5}, std::size_t{9}}) {
            auto corrupted = overwrite;

            corrupted[offset] = static_cast<char>(
                static_cast<unsigned char>(corrupted[offset]) ^ 0x40u);

            const std::string original =
                first + corrupted + first;

            write_file_bytes(path, original);

            KeyValueStore store;
            bool rejected = false;

            try {
                recover_log_file(path, store);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(
                rejected,
                "Corrupt middle-record length must stop recovery");

            require(
                read_file_bytes(path) == original,
                "Header corruption must not truncate later records");
        }

        // Even a valid header checksum cannot authorize an oversized payload.
        {
            auto header =
                overwrite.substr(0, log_format::header_size);

            const auto length = static_cast<std::uint32_t>(
                log_format::max_value_size + 1);

            for (unsigned int index = 0; index < 4; ++index) {
                header[9 + index] = static_cast<char>(
                    (length >> (index * 8)) & 0xFFu);
            }

            const auto checksum = crc32(
                header.substr(0, log_format::header_fields_size));

            for (unsigned int index = 0; index < 4; ++index) {
                header[log_format::header_fields_size + index] =
                    static_cast<char>(
                        (checksum >> (index * 8)) & 0xFFu);
            }

            const std::string original = first + header;
            write_file_bytes(path, original);

            KeyValueStore store;
            bool rejected = false;

            try {
                recover_log_file(path, store);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(
                rejected,
                "Oversized header must fail before payload reading");

            require(
                read_file_bytes(path) == original,
                "Oversized header must not trigger tail repair");
        }

        // A valid legacy KVD1 record storing k=v.
        const std::string legacy =
            std::string("KVD1", 4)
            + std::string("\x01", 1)
            + std::string("\x01\x00\x00\x00", 4)
            + std::string("\x01\x00\x00\x00", 4)
            + "kv"
            + std::string("\x27\xDE\xD2\x34", 4);

        // Reject old-format files, mixed logs, and short old-format headers.
        for (const auto& original :
             {legacy, first + legacy, std::string("KVD1")}) {
            write_file_bytes(path, original);

            KeyValueStore store;
            bool rejected = false;

            try {
                recover_log_file(path, store);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(
                rejected,
                "KVD1 logs must be rejected explicitly");

            require(
                read_file_bytes(path) == original,
                "Rejecting KVD1 must preserve the original bytes");
        }

        std::cout << "All log recovery tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
