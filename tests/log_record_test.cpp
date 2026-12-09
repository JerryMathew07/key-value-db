#include "log_record.h"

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

int main() {
    try {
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
            + "kv";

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

        require(!decode_record(invalid),
                "Invalid format marker should be rejected");

        invalid = encoded;
        invalid[4] = '\x03';

        require(!decode_record(invalid),
                "Unknown operation should be rejected");

        invalid = encoded;
        invalid[5] = '\x05';

        require(!decode_record(invalid),
                "Incorrect key length should be rejected");

        invalid = encoded;
        invalid[9] = '\x05';

        require(!decode_record(invalid),
                "Incorrect value length should be rejected");

        require(!decode_record(encoded + "extra"),
                "Trailing bytes should be rejected");

        invalid = encoded;
        invalid[4] = '\x02';

        require(!decode_record(invalid),
                "Delete record containing a value should be rejected");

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
