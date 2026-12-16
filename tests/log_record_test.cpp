#include "checksum.h"
#include "log_record.h"

#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <cstdint>
#include <initializer_list>

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std:: runtime_error(message);
    }
}

void require_round_trip(const LogRecord& original) {
    const auto decoded = decode_record(encode_record(original));

    require(decoded.has_value(), "Encoded record should decode");
    require(decoded->operation == original.operation,
            "Operation should survive a round trip");
    require(decoded->key == original.key,
            "Key should survive a round trip");
    require(decoded->value == original.value,
            "Value should survive a round trip");
}

// Give a deliberately malformed test record a matching checksum,
// so structural validation is tested independently.
void refresh_checksums(std::string& bytes) {

    require(bytes.size() >=
                log_format::header_size + log_format::checksum_size,
            "Test record must have space for both checksums");

    const auto header_checksum =
        crc32(bytes.substr(0, log_format::header_fields_size));

    for (unsigned int index = 0; index < 4; ++index) {
        bytes[log_format::header_fields_size + index] =
            static_cast<char>(
                (header_checksum >>(index * 8)) & 0xFFu);
    }

    const auto body_size =
        bytes.size() - log_format::checksum_size;

    const auto record_checksum =
        crc32(bytes.substr(0, body_size));

    for (unsigned int index = 0; index < 4; ++index) {
        bytes[body_size + index] =
            static_cast<char>(
                (record_checksum >> (index * 8)) & 0xFFu);
    }
}


int main() {
    try {
        // Known results verify the checksum implementation.
        require(crc32("") == 0x00000000u,
                "Incorrect checksum for empty input");

        require(crc32("123456789") == 0xCBF43926u,
                "Incorrect checksum for the standard test vector");

        require_round_trip({
            LogOperation::Set, "name", "Jerry Mathew"
        });

        require_round_trip({
            LogOperation::Delete, "name", ""
        });

        // The store supports empty keys and values.
        require_round_trip({
            LogOperation::Set, "", ""
        });

        require_round_trip({
            LogOperation::Delete, "", ""
        });

        // Explicit lengths preserve embedded null bytes.
        require_round_trip({
            LogOperation::Set,
            std::string("a\0b", 3),
            std::string("x\n\0y", 4)
        });

        // Check the byte layout independently of the decoder.
        const std::string encoded = encode_record({
            LogOperation::Set, "k", "v"
        });

        const std::string expected =
            std::string("KVD2", 4)
            + std::string("\x01", 1)
            + std::string("\x01\x00\x00\x00", 4)
            + std::string("\x01\x00\x00\x00", 4)
            + std::string("\xB6\xDC\x8C\xEF", 4)
            + "kv"
            + std::string("\xC6\xC7\xAD\x8E", 4);

        require(encoded == expected, "Incorrect record byte layout");

        //Exercise a length that needs more than one byte.
        const std::string long_key(256, 'k');
        const auto long_record = encode_record({
            LogOperation::Set, long_key, "value"
        });

        require(static_cast<unsigned char>(long_record[5]) == 0 &&
                    static_cast<unsigned char>(long_record[6]) == 1,
                "Key length should use little-endian order");

        require_round_trip({
            LogOperation::Set, long_key, "value"
        });

        // Every truncated prefix of this record must be rejected.
        for (std::size_t size = 0; size < encoded.size(); ++size) {
            require(!decode_record(encoded.substr(0, size)),
                    "Truncated record should be rejected");
        }

        auto invalid = encoded;
        invalid[0] = 'X';
        refresh_checksums(invalid);

        require(!decode_record(invalid),
                "Invalid format marker should be rejected");

        invalid = encoded;
        invalid[4] = '\x03';
        refresh_checksums(invalid);

        require(!decode_record(invalid),
                "Unknown operation should be rejected");

        invalid = encoded;
        invalid[5] = '\x05';
        refresh_checksums(invalid);

        require(!decode_record(invalid),
                "Incorrect key length should be rejected");

        invalid = encoded;
        invalid[9] = '\x05';
        refresh_checksums(invalid);

        require(!decode_record(invalid),
                "Incorrect value length should be rejected");

        invalid = encoded;
        invalid.insert(invalid.size() - 4, "extra");
        refresh_checksums(invalid);

        require(!decode_record(invalid),
                "Trailing bytes should be rejected");

        invalid = encoded;
        invalid[4] = '\x02';
        refresh_checksums(invalid);

        require(!decode_record(invalid),
                "Delete record containing a value should be rejected");

        // Corruption checks deliberately leave the checksum unchanged.
        invalid = encoded;
        invalid[log_format::header_size] = 'x';

        require(!decode_record(invalid),
                "Corrupt key should be rejected");

        invalid = encoded;
        invalid[log_format::header_size + 1] = 'x';

        require(!decode_record(invalid),
                "Corrupt value should be rejected");

        invalid = encoded;

        const auto last_byte =
            static_cast<unsigned char>(invalid.back());

        invalid.back() = static_cast<char>(last_byte ^ 1u);

        require(!decode_record(invalid),
                "Corrupted checksum should be rejected");

        bool rejected_delete_value = false;

        try {
            encode_record({LogOperation::Delete, "key", "value"});
        } catch (const std::invalid_argument&) {
            rejected_delete_value = true;
        }

        require(rejected_delete_value,
                "Encoder should reject a value in a delete record");

        // Corrupt each header byte without updating either checksum.
        for (std::size_t offset = 0;
             offset < log_format::header_size;
             ++offset) {
            auto damaged = encoded;

            damaged[offset] = static_cast<char>(
                static_cast<unsigned char>(damaged[offset]) ^ 1u);

            require(
                !record_size_from_header(
                    damaged.substr(0, log_format::header_size)),
                "Damaged header must be rejected before reading payload");

            require(
                !decode_record(damaged),
                "Damaged header must invalidate the record");
        }

        require(
            record_size_from_header(
                encoded.substr(0, log_format::header_size)) ==
                    encoded.size(),
            "Valid header must report the complete record size");

        // Recompute both checksums to test size policy independently.
        for (const bool key_limit : {true, false}) {
            auto oversized = encoded;
            const auto offset = key_limit ? 5u : 9u;

            const auto length = static_cast<std::uint32_t>(
                (key_limit ? log_format::max_key_size
                           : log_format::max_value_size) + 1);

            for (unsigned int index = 0; index < 4; ++index) {
                oversized[offset + index] =
                    static_cast<char>(
                        (length >> (index * 8)) & 0xFFu);
            }

            refresh_checksums(oversized);

            require(
                !record_size_from_header(
                    oversized.substr(0, log_format::header_size)),
                "Oversized lengths must be rejected by header validation");

            require(
                !decode_record(oversized),
                "Decoder must reject oversized lengths");
        }

        // Exact limits are allowed.
        require_round_trip({
            LogOperation::Set,
            std::string(log_format::max_key_size, 'k'),
            "value"
        });

        require_round_trip({
            LogOperation::Set,
            "key",
            std::string(log_format::max_value_size, 'v')
        });

        // One byte beyond either limit must fail during encoding.
        for (const bool key_limit : {true, false}) {
            LogRecord oversized{
                LogOperation::Set, "key", "value"
            };

            if (key_limit) {
                oversized.key.assign(
                    log_format::max_key_size + 1, 'k');
            } else {
                oversized.value.assign(
                    log_format::max_value_size + 1, 'v');
            }

            bool rejected = false;

            try {
                encode_record(oversized);
            } catch (const std::length_error&) {
                rejected = true;
            }

            require(
                rejected,
                "Encoder must reject keys or values beyond the limits");
        }

        std::cout << "All log record tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
