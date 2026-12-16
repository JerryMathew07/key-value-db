#include "checksum.h"
#include "log_record.h"

#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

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
void refresh_checksum(std::string& bytes) {
    constexpr std::size_t checksum_size = 4;

    require(bytes.size() >= checksum_size,
            "Test record must have space for a checksum");

    const std::size_t body_size = bytes.size() - checksum_size;
    const auto checksum = crc32(bytes.substr(0, body_size));

    for (unsigned int index = 0; index < 4; ++index) {
        bytes[body_size + index] =
            static_cast<char>(
                (checksum >> (index * 8)) & 0xFFu);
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
            std::string("KVD1", 4)
            + std::string("\x01", 1)
            + std::string("\x01\x00\x00\x00", 4)
            + std::string("\x01\x00\x00\x00", 4)
            + "kv"
            + std::string("\x27\xDE\xD2\x34", 4);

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
        refresh_checksum(invalid);

        require(!decode_record(invalid),
                "Invalid format marker should be rejected");

        invalid = encoded;
        invalid[4] = '\x03';
        refresh_checksum(invalid);

        require(!decode_record(invalid),
                "Unknown operation should be rejected");

        invalid = encoded;
        invalid[5] = '\x05';
        refresh_checksum(invalid);

        require(!decode_record(invalid),
                "Incorrect key length should be rejected");

        invalid = encoded;
        invalid[9] = '\x05';
        refresh_checksum(invalid);

        require(!decode_record(invalid),
                "Incorrect value length should be rejected");

        invalid = encoded;
        invalid.insert(invalid.size() - 4, "extra");
        refresh_checksum(invalid);

        require(!decode_record(invalid),
                "Trailing bytes should be rejected");

        invalid = encoded;
        invalid[4] = '\x02';
        refresh_checksum(invalid);

        require(!decode_record(invalid),
                "Delete record containing a value should be rejected");

        // Corruption checks deliberately leave the checksum unchanged.
        invalid = encoded;
        invalid[13] = 'x';

        require(!decode_record(invalid),
                "Corrupt key should be rejected");

        invalid = encoded;
        invalid[14] = 'x';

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

        std::cout << "All log record tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
