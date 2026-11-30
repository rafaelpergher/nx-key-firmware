/* NX-KEY token: risponde alla scheda di comando.
 * La chiave privata e' nell'ATECC608B e non esce mai; il micro conserva certificato e PIN (flash protetta RDP2). */
#include <string.h>
#include "nxt_core.h"
#include "nxt_port.h"
#include "../common/nxk_sha256.h"
#include "../board/uECC/uECC.h"

static nxt_store_t S;
static uint8_t pin_ok;            /* PIN verificato in questa sessione (si azzera togliendo il token) */

static uint16_t store_crc(const nxt_store_t *s) { return nxk_crc16((const uint8_t *)s, (uint32_t)((const uint8_t *)&s->crc - (const uint8_t *)s)); }
static void save(void) { S.crc = store_crc(&S); nxt_port_save(&S); }

void nxt_init(void)
{
    pin_ok = 0;
    if (nxt_port_load(&S) || S.magic != NXT_STORE_MAGIC || S.crc != store_crc(&S)) {
        memset(&S, 0, sizeof S);
        S.magic = NXT_STORE_MAGIC; S.state = NXK_TOK_BLANK;
    }
}

static int eq_ct(const uint8_t *a, const uint8_t *b, uint32_t n) { uint8_t d = 0; while (n--) d |= *a++ ^ *b++; return d == 0; }

static uint32_t reply(uint8_t st, const uint8_t *p, uint16_t n, uint8_t *tx, uint32_t max)
{
    if (6u + n > max) { st = NXK_ST_BAD_FRAME; n = 0; }
    tx[0] = NXK_SOF_RSP; tx[1] = st; nxk_wr16(tx + 2, n);
    if (n) memcpy(tx + 4, p, n);
    nxk_wr16(tx + 4 + n, nxk_crc16(tx + 1, 3u + n));
    return 6u + n;
}

uint32_t nxt_handle(const uint8_t *rx, uint32_t rl, uint8_t *tx, uint32_t max)
{
    static uint8_t out[NXK_INFO_LEN];
    uint8_t h[32];
    if (rl < 6 || rx[0] != NXK_SOF_REQ) return 0;
    uint16_t n = nxk_rd16(rx + 2);
    if (rl != 6u + n || nxk_rd16(rx + 4 + n) != nxk_crc16(rx + 1, 3u + n)) return reply(NXK_ST_BAD_FRAME, 0, 0, tx, max);
    const uint8_t *p = rx + 4;

    switch (rx[1]) {
    case NXK_CMD_INFO:
        memset(out, 0, sizeof out);
        out[0] = NXK_PROTO_VER; out[1] = S.state; out[2] = S.tries;
        se_serial(out + 4);
        if (S.state != NXK_TOK_BLANK) memcpy(out + 16, S.cert, NXK_CERT_LEN);
        return reply(NXK_ST_OK, out, NXK_INFO_LEN, tx, max);

    case NXK_CMD_PIN: {
        if (S.state == NXK_TOK_BLANK) return reply(NXK_ST_NOT_PROVISIONED, 0, 0, tx, max);
        if (S.state == NXK_TOK_PIN_LOCKED || S.tries == 0) return reply(NXK_ST_PIN_LOCKED, &S.tries, 1, tx, max);
        if (n < NXK_PIN_MIN || n > NXK_PIN_MAX) return reply(NXK_ST_BAD_PIN, &S.tries, 1, tx, max);
        S.tries--; save();                               /* scalato PRIMA del confronto: togliere il token non aiuta */
        nxk_sha256_t c; nxk_sha256_init(&c); nxk_sha256_update(&c, S.salt, 16); nxk_sha256_update(&c, p, n); nxk_sha256_final(&c, h);
        if (eq_ct(h, S.pin_hash, 32)) { S.tries = NXK_PIN_TRIES; save(); pin_ok = 1; return reply(NXK_ST_OK, &S.tries, 1, tx, max); }
        pin_ok = 0;
        if (S.tries == 0) { S.state = NXK_TOK_PIN_LOCKED; save(); return reply(NXK_ST_PIN_LOCKED, &S.tries, 1, tx, max); }
        return reply(NXK_ST_BAD_PIN, &S.tries, 1, tx, max);
    }

    case NXK_CMD_AUTH: {
        if (S.state != NXK_TOK_READY) return reply(NXK_ST_NOT_PROVISIONED, 0, 0, tx, max);
        if (!pin_ok) return reply(NXK_ST_NEED_PIN, 0, 0, tx, max);
        if (n != 32) return reply(NXK_ST_BAD_FRAME, 0, 0, tx, max);
        uint8_t m[48];
        memcpy(m, NXK_AUTH_TAG, 8); memcpy(m + 8, p, 32);
        memcpy(m + 40, S.cert + NXK_C_SERIAL, 4); memcpy(m + 44, S.cert + NXK_C_CID, 4);
        nxk_sha256(m, 48, h);
        if (se_sign(h, out)) return reply(NXK_ST_SE_ERROR, 0, 0, tx, max);
        return reply(NXK_ST_OK, out, 64, tx, max);
    }

    case NXK_CMD_SETPIN: {
        if (S.state != NXK_TOK_READY || !pin_ok) return reply(NXK_ST_NEED_PIN, 0, 0, tx, max);
        if (n < 2) return reply(NXK_ST_BAD_FRAME, 0, 0, tx, max);
        uint8_t lo = p[0];
        if (1u + lo + 1u > n) return reply(NXK_ST_BAD_FRAME, 0, 0, tx, max);
        uint8_t ln = p[1 + lo];
        if (2u + lo + ln != n || ln < NXK_PIN_MIN || ln > NXK_PIN_MAX) return reply(NXK_ST_BAD_PIN, 0, 0, tx, max);
        nxk_sha256_t c; nxk_sha256_init(&c); nxk_sha256_update(&c, S.salt, 16); nxk_sha256_update(&c, p + 1, lo); nxk_sha256_final(&c, h);
        if (!eq_ct(h, S.pin_hash, 32)) return reply(NXK_ST_BAD_PIN, 0, 0, tx, max);
        nxk_sha256_init(&c); nxk_sha256_update(&c, S.salt, 16); nxk_sha256_update(&c, p + 2 + lo, ln); nxk_sha256_final(&c, S.pin_hash);
        save();
        return reply(NXK_ST_OK, 0, 0, tx, max);
    }

    case NXK_CMD_FACT_INIT:                          /* solo token vuoto: nuova chiave privata nell'ATECC */
        if (S.state != NXK_TOK_BLANK) return reply(NXK_ST_ALREADY_PROVISIONED, 0, 0, tx, max);
        if (se_serial(out) || se_new_key(out + 9)) return reply(NXK_ST_SE_ERROR, 0, 0, tx, max);
        return reply(NXK_ST_OK, out, 9 + 64, tx, max);

    case NXK_CMD_FACT_CERT: {                        /* certificato firmato Nexus + PIN iniziale */
        if (S.state != NXK_TOK_BLANK) return reply(NXK_ST_ALREADY_PROVISIONED, 0, 0, tx, max);
        if (n != NXK_CERT_LEN + 16 + 32) return reply(NXK_ST_BAD_FRAME, 0, 0, tx, max);
        uint8_t pub[64];
        nxk_sha256(p, NXK_CERT_BODY_LEN, h);
        if (nxk_rd32(p + NXK_C_MAGIC) != NXK_CERT_MAGIC || !uECC_verify(NXK_ROOT_PUB, h, 32, p + NXK_C_SIG, uECC_secp256r1()))
            return reply(NXK_ST_BAD_CERT, 0, 0, tx, max);
        if (se_pub_key(pub) || memcmp(pub, p + NXK_C_PUB, 64) != 0) return reply(NXK_ST_BAD_CERT, 0, 0, tx, max);
        memcpy(S.cert, p, NXK_CERT_LEN); memcpy(S.salt, p + NXK_CERT_LEN, 16); memcpy(S.pin_hash, p + NXK_CERT_LEN + 16, 32);
        S.tries = NXK_PIN_TRIES; S.state = NXK_TOK_READY; pin_ok = 0;
        save();
        return reply(NXK_ST_OK, 0, 0, tx, max);
    }

    case NXK_CMD_FACT_RESET: {                       /* riemissione in fabbrica: serve la firma Nexus per questo chip */
        if (n != 64) return reply(NXK_ST_BAD_FRAME, 0, 0, tx, max);
        uint8_t m[17];
        memcpy(m, NXK_RESET_TAG, 8);
        if (se_serial(m + 8)) return reply(NXK_ST_SE_ERROR, 0, 0, tx, max);
        nxk_sha256(m, 17, h);
        if (!uECC_verify(NXK_ROOT_PUB, h, 32, p, uECC_secp256r1())) return reply(NXK_ST_BAD_AUTH, 0, 0, tx, max);
        memset(&S, 0, sizeof S); S.magic = NXT_STORE_MAGIC; S.state = NXK_TOK_BLANK; pin_ok = 0;
        save();
        return reply(NXK_ST_OK, 0, 0, tx, max);
    }
#ifdef NXT_DEV
    case NXK_CMD_DEV_DFU:
        nxt_port_dfu();
        return reply(NXK_ST_OK, 0, 0, tx, max);
#endif
    }
    return reply(NXK_ST_BAD_CMD, 0, 0, tx, max);
}

uint32_t nxt_feed(uint8_t b, uint8_t *tx, uint32_t txmax)
{
    static uint8_t buf[NXK_MAX_PAYLOAD + 6];
    static uint32_t pos;
    if (pos == 0 && b != NXK_SOF_REQ) return 0;
    buf[pos++] = b;
    if (pos >= 4) {
        uint32_t need = 6u + nxk_rd16(buf + 2);
        if (need > sizeof buf) { pos = 0; return 0; }
        if (pos == need) { pos = 0; return nxt_handle(buf, need, tx, txmax); }
    }
    return 0;
}
