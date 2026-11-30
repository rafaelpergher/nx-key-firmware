#include "nxk_proto.h"
/* CRC-16 CCITT-FALSE (poly 0x1021, init 0xFFFF) */
uint16_t nxk_crc16(const uint8_t *d, uint32_t n)
{
    uint16_t c = 0xFFFF;
    while (n--) {
        c ^= (uint16_t)(*d++) << 8;
        for (int i = 0; i < 8; i++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    }
    return c;
}
