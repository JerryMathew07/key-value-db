#include "checksum.h"

// CRC-32/ISO-HDLC:
// reflected polynomial 0xEDB88320,
// initial state 0xFFFFFFFF, final XOR 0xFFFFFFFF
// Reference: https://www.zlib.net/crc_vv3.txt

std::uint32_t crc32(const std::string& bytes) {
    std::uint32_t checksum = 0xFFFFFFFFu;

    for (char character : bytes) {
        const auto byte = static_cast<unsigned char>(character);
        checksum ^= byte;

        for (int bit = 0; bit < 8; ++bit) {
            if ((checksum & 1u) != 0) {
                checksum =(checksum >> 1) ^ 0xEDB88320u;
            } else {
                checksum >>= 1;
            }
        }
    }

    return checksum ^ 0xFFFFFFFFu;
}
