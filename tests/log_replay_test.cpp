#include "log_record.h"
#include "log_replay.h"

#include <exception>
#include <iostream>
#include <sstream>
#include <string>
#include <stdexcept>

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    try {
        // An empty log is valid.
        {
            KeyValueStore store;
            std::istringstream input("");

            const auto result = replay_log(input, store);

            require(result.valid_bytes == 0,
                    "Empty log should contain zero valid bytes");

            require(result.records_applied == 0,
                    "Empty log should apply no records");

            require(!result.incomplete_tail,
                    "Empty log should not count as incomplete");
        }

        const std::string first = encode_record({
            LogOperation::Set, "name", "Jerry"
        });

        const std::string overwrite = encode_record({
            LogOperation::Set, "name", "Mathew"
        });

        const std::string city = encode_record({
            LogOperation::Set, "city", "Buffalo"
        });

        const std::string deletion = encode_record({
            LogOperation::Delete, "city", ""
        });

        // Replay must respect order, overwrites, and deletions.
        {
            const std::string log =
                first + overwrite + city + deletion;

            KeyValueStore store;
            std::istringstream input(log);

            const auto result = replay_log(input, store);

            require(store.get("name") == std::string("Mathew"),
                    "Later SET should replace the earlier value");

            require(!store.get("city"),
                    "DEL should remove the stored key");

            require(result.records_applied == 4,
                    "All four records should be applied");

            require(result.valid_bytes == log.size(),
                    "Complete log should report its full size");

            require(!result.incomplete_tail,
                    "Complete log should not report an incomplete tail");
        }

        // Every nonempty, incomplete prefix of the second record
        // must leave the first record intact.
        for (std::size_t length = 1;
             length < overwrite.size();
             ++length) {

            const std::string log =
                first + overwrite.substr(0, length);

            KeyValueStore store;
            std::istringstream input(log);

            const auto result = replay_log(input, store);

            require(result.incomplete_tail,
                    "Truncated final record should be reported");

            require(result.records_applied == 1,
                    "Incomplete record must not be applied");

            require(result.valid_bytes == first.size(),
                    "Valid byte count should stop before the partial record");

            require(store.get("name") == std::string("Jerry"),
                    "Incomplete overwrite must preserve the earlier value");
        }

        // A complete corrupted record must produce an error.
        {
            std::string corrupted = overwrite;
            corrupted[log_format::header_size] = 'X';

            KeyValueStore store;
            std::istringstream input(first + corrupted);

            bool rejected = false;

            try {
                replay_log(input, store);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(rejected,
                    "Corrupted complete record should cause replay to fail");
        }

        // Malformed headers must not be treated as clean EOF.
        {
            std::string malformed = first;
            malformed[0] = 'X';

            KeyValueStore store;
            std::istringstream input(malformed);

            bool rejected = false;

            try {
                replay_log(input, store);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(rejected,
                    "Invalid header should cause replay to fail");
        }

        // Input failure is different from an ordinary EOF.
        {
            KeyValueStore store;
            std::istringstream input;
            input.setstate(std::ios::badbit);

            bool rejected = false;

            try {
                replay_log(input, store);
            } catch (const std::runtime_error&) {
                rejected = true;
            }

            require(rejected,
                    "Input error should cause replay to fail");
        }

        std::cout << "All log replay tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
