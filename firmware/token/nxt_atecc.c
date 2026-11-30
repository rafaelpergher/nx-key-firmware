/* Driver minimo ATECC608B per NX-KEY: Read, Write config, Lock, GenKey, Nonce (passthrough), Sign (esterno).
 * Slot 0 = chiave privata P-256: SlotConfig 0x2087 (segreta, firma esterna, GenKey consentito), KeyConfig 0x0033.
 * DA VALIDARE SU HARDWARE con il datasheet completo ATECC608B (configurazione e tempi). */
#include <string.h>
#include "nxt_atecc.h"
#include "nxt_port.h"

#define OP_READ 0x02
#define OP_WRITE 0x12
#define OP_LOCK 0x17
#define OP_GENKEY 0x40
#define OP_NONCE 0x16
#define OP_SIGN 0x41

static uint16_t acrc(const uint8_t *d, uint8_t n)
{
    uint16_t crc = 0;
    for (uint8_t i = 0; i < n; i++)
        for (uint8_t s = 1; s; s <<= 1) {
            uint8_t db = (d[i] & s) ? 1 : 0, cb = (uint8_t)(crc >> 15);
            crc <<= 1;
            if (db != cb) crc ^= 0x8005;
        }
    return crc;
}

static int wake(void)
{
    uint8_t r[4];
    atca_wake_pulse();
    atca_delay_ms(2);
    if (atca_i2c_read(ATCA_ADDR, r, 4)) return -1;
    return (r[0] == 0x04 && r[1] == 0x11) ? 0 : -1;
}
static void sleep_dev(void) { uint8_t w = 0x01; atca_i2c_write(ATCA_ADDR, &w, 1); }

/* invia un comando e legge la risposta (polling fino a max_ms) */
static int exec(uint8_t op, uint8_t p1, uint16_t p2, const uint8_t *data, uint8_t dl, uint8_t *resp, uint8_t rl, uint32_t max_ms)
{
    uint8_t pk[8 + 80], r[80];
    uint8_t cnt = (uint8_t)(7 + dl);
    pk[0] = 0x03; pk[1] = cnt; pk[2] = op; pk[3] = p1; pk[4] = (uint8_t)p2; pk[5] = (uint8_t)(p2 >> 8);
    if (dl) memcpy(pk + 6, data, dl);
    uint16_t c = acrc(pk + 1, (uint8_t)(cnt - 2));
    pk[6 + dl] = (uint8_t)c; pk[7 + dl] = (uint8_t)(c >> 8);
    if (atca_i2c_write(ATCA_ADDR, pk, (uint16_t)(cnt + 1))) return -1;
    uint8_t want = (uint8_t)(rl ? rl + 3 : 4);
    for (uint32_t t = 0; t <= max_ms; t += 2) {
        atca_delay_ms(2);
        if (atca_i2c_read(ATCA_ADDR, r, want) == 0) {
            if (r[0] == 4 && want != 4) return -2;                 /* codice di errore dal chip */
            if (r[0] != want) return -3;
            c = acrc(r, (uint8_t)(want - 2));
            if (r[want - 2] != (uint8_t)c || r[want - 1] != (uint8_t)(c >> 8)) return -4;
            if (!rl) return r[1] ? -5 : 0;                          /* risposta a 1 byte: 0 = successo */
            memcpy(resp, r + 1, rl);
            return 0;
        }
    }
    return -6;
}

static int read_config32(uint8_t blk, uint8_t out[32]) { return exec(OP_READ, 0x80, (uint16_t)(blk << 3), 0, 0, out, 32, 10); }

int se_serial(uint8_t sn[9])
{
    uint8_t c[32];
    if (wake()) return -1;
    int r = read_config32(0, c);
    sleep_dev();
    if (r) return -1;
    memcpy(sn, c, 4); memcpy(sn + 4, c + 8, 5);
    return 0;
}

static int configure_once(void)
{
    uint8_t c[32], w[4];
    if (read_config32(2, c)) return -1;                 /* byte 64..95: LockValue = 86, LockConfig = 87 */
    if (c[87 - 64] == 0x55) {                           /* configurazione ancora aperta */
        if (exec(OP_READ, 0x00, 5, 0, 0, w, 4, 10)) return -1;     /* word 5 = byte 20..23 (SlotConfig 0 e 1) */
        w[0] = 0x87; w[1] = 0x20;
        if (exec(OP_WRITE, 0x00, 5, w, 4, 0, 0, 30)) return -1;
        if (exec(OP_READ, 0x00, 24, 0, 0, w, 4, 10)) return -1;    /* word 24 = byte 96..99 (KeyConfig 0 e 1) */
        w[0] = 0x33; w[1] = 0x00;
        if (exec(OP_WRITE, 0x00, 24, w, 4, 0, 0, 30)) return -1;
        if (exec(OP_LOCK, 0x80, 0, 0, 0, 0, 0, 40)) return -1;     /* blocco zona configurazione */
    }
    if (read_config32(2, c)) return -1;
    return c[86 - 64] == 0x55 ? 1 : 0;                  /* 1 = zona dati ancora da bloccare */
}

int se_new_key(uint8_t pub[64])
{
    if (wake()) return -1;
    int need_lock = configure_once();
    int r = need_lock < 0 ? -1 : exec(OP_GENKEY, 0x04, 0, 0, 0, pub, 64, 250);     /* nuova chiave privata nello slot 0 */
    if (!r && need_lock == 1) r = exec(OP_LOCK, 0x81, 0, 0, 0, 0, 0, 40);           /* blocco zona dati/OTP */
    sleep_dev();
    return r;
}

int se_pub_key(uint8_t pub[64])
{
    if (wake()) return -1;
    int r = exec(OP_GENKEY, 0x00, 0, 0, 0, pub, 64, 250);                          /* calcola la pubblica dalla privata */
    sleep_dev();
    return r;
}

int se_sign(const uint8_t digest[32], uint8_t sig[64])
{
    if (wake()) return -1;
    int r = exec(OP_NONCE, 0x03, 0, digest, 32, 0, 0, 10);                          /* TempKey = digest (passthrough) */
    if (!r) r = exec(OP_SIGN, 0x80, 0, 0, 0, sig, 64, 120);                          /* firma esterna con lo slot 0 */
    sleep_dev();
    return r;
}
