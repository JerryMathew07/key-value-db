#include "log_replay.h"
#include "log_record.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace {
    constexpr std::uint64_t header_size = log_format::header_size;

    // Append up to 'count' bytes to output.
    // Return false if EOF arrives before all requested bytes.
    bool read_bytes(
        std::istream& input,
        std::string& output,
        std::uint64_t count) {

        std::array<char, 8192> buffer{};

        while (count > 0) {
            const auto requested = static_cast<std::streamsize>(
                std::min<std::uint64_t>(count, buffer.size()));

            input.read(buffer.data(), requested);
            const auto received = input.gcount();

            if (input.bad()) {
                throw std::runtime_error("Could not read log");
            }

            if (received > 0) {
                output.append(
                    buffer.data(),
                    static_cast<std::size_t>(received));

                count -= static_cast<std::uint64_t>(received);
            }

            if (received != requested) {
                if (input.eof()) {
                    return false;
                }

                throw std::runtime_error("Could not read log");
            }
        }

        return true;
    }
}

ReplayResult replay_log(
    std::istream& input,
    KeyValueStore& store) {

    ReplayResult result;

    while (true) {
        std::string bytes;

        const bool complete_header =
            read_bytes(input, bytes, header_size);

        // Reject old formats and invalid markers, even in short headers.
        // Fewer than four bytes can only be checked against a KVD@ prefix.
        if (!bytes.empty()) {
            const auto marker_size =
                std::min<std::size_t>(bytes.size(), 4);

            if (bytes.compare(
                    0, marker_size, "KVD2", marker_size) != 0) {
                throw std::runtime_error(
                    "Unsupported or invalid log format; expected KVD2");
            }
        }

        if (!complete_header) {
            // No bytes means EOF occurred between records.
            // Some bytes means an incomplete final header.
            result.incomplete_tail = !bytes.empty();
            return result;
        } 

        const auto record_size = record_size_from_header(bytes);

        if(!record_size) {
            throw std::runtime_error(
                "Invalid log header, header checksum, or record size");
        }

        const auto remaining = *record_size - header_size;

        if (!read_bytes(input, bytes, remaining)) {
            result.incomplete_tail = true;
            return result;
        }

        const auto record = decode_record(bytes);

        if (!record) {
            throw std::runtime_error(
                "Invalid log record or checksum mismatch");
        }

        switch (record->operation) {
            case LogOperation::Set:
                store.set(record->key, record->value);
                break;

            case LogOperation::Delete:
                store.remove(record->key);
                break;
        }

        result.valid_bytes += *record_size;
        ++result.records_applied;
    }
}
