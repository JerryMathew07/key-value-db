#include "log_record.h"
#include "checksum.h"

#include <stdexcept>

namespace {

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

std::optional<std::uint64_t> record_size_from_header(
    const std::string& header) {

    if (header.size() != log_format::header_size ||
        header.compare(0, 4, "KVD2") != 0) {
        return std::nullopt;
    }

    const auto saved_checksum =
        read_u32(header, log_format::header_fields_size);

    const auto calculated_checksum =
        crc32(header.substr(0, log_format::header_fields_size));

    // Do not trust the length fields before validating the header.
    if (saved_checksum != calculated_checksum) {
        return std::nullopt;
    }

    const auto operation =
        static_cast<unsigned char>(header[4]);

    if (operation != 1 && operation != 2) {
        return std::nullopt;
    }

    const auto key_length = read_u32(header, 5);
    const auto value_length = read_u32(header, 9);

    if (key_length > log_format::max_key_size ||
        value_length > log_format::max_value_size) {
        return std::nullopt;
    }

    if (operation == 2 && value_length != 0) {
        return std::nullopt;
    }

    return static_cast<std::uint64_t>(log_format::header_size)
        + key_length
        + value_length
        + log_format::checksum_size;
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

    if (record.key.size() > log_format::max_key_size ||
        record.value.size() > log_format::max_value_size) {
        throw std::length_error("Key or value exceeds the record limit");
    }

    std::string output = "KVD2";

    output.push_back(static_cast<char>(record.operation));

    append_u32(output, static_cast<std::uint32_t>(record.key.size()));
    append_u32(output, static_cast<std::uint32_t>(record.value.size()));

    // Protect the header before adding the payload.
    const auto header_checksum = crc32(output);
    append_u32(output, header_checksum);

    output.append(record.key);
    output.append(record.value);

    const auto record_checksum = crc32(output);
    append_u32(output, record_checksum);

    return output;
}

std::optional<LogRecord> decode_record(const std::string& bytes) {
    if (bytes.size() <
        log_format::header_size + log_format::checksum_size) {
        return std::nullopt;
    }

    const auto expected_size =
        record_size_from_header(bytes.substr(0, log_format::header_size));

    if (!expected_size || *expected_size != bytes.size()) {
        return std::nullopt;
    }

    const std::size_t body_size = bytes.size() - log_format::checksum_size;

    const auto saved_checksum = read_u32(bytes, body_size);
    const auto calculated_checksum =
        crc32(bytes.substr(0, body_size));

    if (saved_checksum != calculated_checksum) {
        return std::nullopt;
    }

    const auto operation = static_cast<LogOperation>(
        static_cast<unsigned char>(bytes[4]));

    const auto key_length = read_u32(bytes, 5);
    const auto value_length = read_u32(bytes, 9);

    return LogRecord{
        operation,
        bytes.substr(log_format::header_size, key_length),
        bytes.substr(log_format::header_size + key_length, value_length)
    };
}
