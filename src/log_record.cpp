#include "log_record.h"
#include "checksum.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace {
    constexpr std::size_t header_size = 13;
    constexpr std::size_t checksum_size = 4;

    void append_u32(std::string& output, std::uint32_t value) {
        for (unsigned int shift = 0; shift < 32; shift += 8) {
            output.push_back(
                static_cast<char>((value >> shift) & 0xFFu));
        }
    }

    std::uint32_t read_u32(
        const std::string& input,
        std::size_t offset) {

        std::uint32_t value = 0;

        for (unsigned int index = 0; index < 4; ++index) {
            const auto byte =
                static_cast<unsigned char>(input[offset + index]);

            value |= static_cast<std::uint32_t>(byte) << (index * 8);
        }

        return value;
    }
}

std::string encode_record(const LogRecord& record) {
    if (record.operation != LogOperation::Set &&
        record.operation != LogOperation::Delete) {
        throw std::invalid_argument("Invalid log operation");
    }

    if (record.operation == LogOperation::Delete &&
        !record.value.empty()) {
        throw std::invalid_argument(
            "A delete record cannot contain a value");
    }

    const auto maximum_length =
        std::numeric_limits<std::uint32_t>::max();

    if (record.key.size() > maximum_length ||
        record.value.size() > maximum_length) {
        throw std::length_error("Key or value exceeds the record limit");
    }

    std::string output = "KVD1";

    output.push_back(static_cast<char>(record.operation));

    append_u32(output, static_cast<std::uint32_t>(record.key.size()));
    append_u32(output, static_cast<std::uint32_t>(record.value.size()));

    output.append(record.key);
    output.append(record.value);

    const auto checksum = crc32(output);
    append_u32(output, checksum);

    return output;
}

std::optional<LogRecord> decode_record(const std::string& bytes) {
    if (bytes.size() < header_size + checksum_size ||
        bytes.compare(0, 4, "KVD1") != 0) {
        return std::nullopt;
    }

    const std::size_t body_size = bytes.size() - checksum_size;

    const auto saved_checksum = read_u32(bytes, body_size);
    const auto calculated_checksum =
        crc32(bytes.substr(0, body_size));

    if (saved_checksum != calculated_checksum) {
        return std::nullopt;
    }

    const auto operation_byte =
        static_cast<unsigned char>(bytes[4]);

    LogOperation operation;

    if (operation_byte == 1) {
        operation = LogOperation::Set;
    } else if (operation_byte == 2) {
        operation = LogOperation::Delete;
    } else {
        return std::nullopt;
    }

    const auto key_length = read_u32(bytes, 5);
    const auto value_length = read_u32(bytes, 9);

    if (operation == LogOperation::Delete && value_length != 0) {
        return std::nullopt;
    }

    const std::size_t payload_size = body_size - header_size;

    if (key_length > payload_size) {
        return std::nullopt;
    }

    if (value_length != payload_size - key_length) {
        return std::nullopt;
    }

    return LogRecord{
        operation,
        bytes.substr(header_size, key_length),
        bytes.substr(header_size + key_length, value_length)
    };
}
