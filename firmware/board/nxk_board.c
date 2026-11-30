/* NX-KEY lato scheda.
 * Nella scheda c'e' solo la chiave PUBBLICA Nexus: leggere la flash non permette di creare token.
 * Il cliente della scheda (CID) e le revoche sono scritti in memoria OTP (mai cancellabile). */
#include <string.h>
#include "nxk_board.h"
#include "nxk_port.h"
#include "../common/nxk_proto.h"
#include "../common/nxk_sha256.h"
#include "uECC/uECC.h"

#define E_BIND   'B'
#define E_REVOKE 'R'
#define AUTH_EVERY 10u      /* nuova sfida ogni 10 chiamate di NxKey_Poll (~10 s) */

static struct {
    nxk_state_t  st;
    nxk_reason_t why;
    uint8_t      cert[NXK_CERT_LEN];
    uint32_t     serial, cid;
    uint8_t      flags, tries;
    char         name[25], company[25];
    uint32_t     board_cid;
    uint32_t     polls;
} k;

/* ------------------------------------------------------------------ trasporto */
static int cmd(uint8_t c, const uint8_t *in, uint16_t n, uint8_t *out, uint16_t max, uint16_t *olen, uint8_t *status, uint32_t tmo)
{
    static uint8_t tx[NXK_MAX_PAYLOAD + 6], rx[NXK_INFO_LEN + 8];
    uint32_t rl = 0;
    if (n > NXK_MAX_PAYLOAD) return -1;
    tx[0] = NXK_SOF_REQ; tx[1] = c; nxk_wr16(tx + 2, n);
    if (n) memcpy(tx + 4, in, n);
    nxk_wr16(tx + 4 + n, nxk_crc16(tx + 1, 3u + n));
    if (nxk_port_xfer(tx, 6u + n, rx, sizeof rx, &rl, tmo)) return -1;
    if (rl < 6 || rx[0] != NXK_SOF_RSP) return -1;
    uint16_t pl = nxk_rd16(rx + 2);
    if (rl != 6u + pl || pl > max || nxk_rd16(rx + 4 + pl) != nxk_crc16(rx + 1, 3u + pl)) return -1;
    *status = rx[1];
    if (pl) memcpy(out, rx + 4, pl);
    if (olen) *olen = pl;
    return 0;
}

/* ------------------------------------------------------------------ OTP */
static int entry_ok(const uint8_t e[16])
{
    return (e[0] == E_BIND || e[0] == E_REVOKE) && nxk_rd16(e + 2) == nxk_crc16(e + 4, 12);
}
static int entry_empty(const uint8_t e[16])
{
    for (int i = 0; i < 16; i++) if (e[i] != 0xFF) return 0;
    return 1;
}
static nxk_reason_t store_add(uint8_t type, uint32_t value, uint32_t by)
{
    uint8_t e[16];
    uint32_t day, sec;
    for (uint32_t i = 0; i < nxk_port_store_slots(); i++) {
        if (nxk_port_store_read(i, e)) continue;
        if (!entry_empty(e)) continue;          /* voci usate o rovinate non si riscrivono mai */
        nxk_port_now(&day, &sec);
        memset(e, 0, sizeof e);
        e[0] = type;
        nxk_wr32(e + 4, value); nxk_wr32(e + 8, day); nxk_wr32(e + 12, by);
        nxk_wr16(e + 2, nxk_crc16(e + 4, 12));
        if (nxk_port_store_write(i, e)) continue;
        return NXK_R_OK;
    }
    return NXK_R_STORE_FULL;
}
static uint32_t store_find_cid(void)
{
    uint8_t e[16];
    for (uint32_t i = 0; i < nxk_port_store_slots(); i++)
        if (!nxk_port_store_read(i, e) && entry_ok(e) && e[0] == E_BIND) return nxk_rd32(e + 4);
    return 0;
}
int NxKey_IsRevoked(uint32_t serial)
{
    uint8_t e[16];
    for (uint32_t i = 0; i < nxk_port_store_slots(); i++)
        if (!nxk_port_store_read(i, e) && entry_ok(e) && e[0] == E_REVOKE && nxk_rd32(e + 4) == serial) return 1;
    return 0;
}

/* ------------------------------------------------------------------ verifiche */
static int verify(const uint8_t pub[64], const uint8_t *msg, uint32_t n, const uint8_t sig[64])
{
    uint8_t h[32];
    nxk_sha256(msg, n, h);
    return uECC_verify(pub, h, 32, sig, uECC_secp256r1());
}

static nxk_state_t reject(nxk_reason_t r) { k.st = NXK_S_REJECTED; k.why = r; return k.st; }

static nxk_state_t challenge(void)
{
    uint8_t chal[32], sig[64], st, msg[48], h[32];
    uint16_t n;
    nxk_port_random(chal, 32);
    if (cmd(NXK_CMD_AUTH, chal, 32, sig, 64, &n, &st, 1000) || st != NXK_ST_OK || n != 64)
        return reject(st == NXK_ST_NEED_PIN ? NXK_R_BAD_PIN : NXK_R_AUTH);
    memcpy(msg, NXK_AUTH_TAG, 8); memcpy(msg + 8, chal, 32);
    nxk_wr32(msg + 40, k.serial); nxk_wr32(msg + 44, k.cid);
    nxk_sha256(msg, 48, h);
    if (!uECC_verify(k.cert + NXK_C_PUB, h, 32, sig, uECC_secp256r1())) return reject(NXK_R_AUTH);
    return k.st;
}

void NxKey_Init(void)
{
    memset(&k, 0, sizeof k);
    k.board_cid = store_find_cid();
}

nxk_state_t NxKey_Attach(void)
{
    uint8_t info[NXK_INFO_LEN], st;
    uint16_t n;
    uint32_t day, sec;
    uint32_t bcid = k.board_cid;
    memset(&k, 0, sizeof k);
    k.board_cid = bcid;
    if (cmd(NXK_CMD_INFO, 0, 0, info, sizeof info, &n, &st, 500) || st != NXK_ST_OK || n != NXK_INFO_LEN || info[0] != NXK_PROTO_VER)
        return reject(NXK_R_COMM);
    if (info[1] == NXK_TOK_BLANK) return reject(NXK_R_BLANK);
    k.tries = info[2];
    memcpy(k.cert, info + 16, NXK_CERT_LEN);
    const uint8_t *c = k.cert;
    if (nxk_rd32(c + NXK_C_MAGIC) != NXK_CERT_MAGIC || c[NXK_C_VER] != 1) return reject(NXK_R_FORMAT);
    if (!verify(NXK_ROOT_PUB, c, NXK_CERT_BODY_LEN, c + NXK_C_SIG)) return reject(NXK_R_SIGNATURE);
    k.serial = nxk_rd32(c + NXK_C_SERIAL);
    k.cid = nxk_rd32(c + NXK_C_CID);
    k.flags = c[NXK_C_FLAGS];
    memcpy(k.name, c + NXK_C_NAME, 24); memcpy(k.company, c + NXK_C_COMPANY, 24);
    nxk_port_now(&day, &sec);
    uint32_t exp = nxk_rd32(c + NXK_C_EXPIRES);
    if (exp && day && day > exp) return reject(NXK_R_EXPIRED);       /* orologio non impostato: scadenza non controllabile */
    if (NxKey_IsRevoked(k.serial)) return reject(NXK_R_REVOKED);
    if (info[1] == NXK_TOK_PIN_LOCKED || k.tries == 0) return reject(NXK_R_PIN_LOCKED);
    if (k.flags & NXK_F_TEST) {                                       /* collaudo Nexus: solo schede vergini */
        if (k.board_cid) return reject(NXK_R_TEST_ON_BOUND);
        k.st = NXK_S_NEED_PIN; return k.st;
    }
    if (!k.board_cid) { k.st = NXK_S_NEED_BIND; return k.st; }
    if (k.cid != k.board_cid) return reject(NXK_R_CUSTOMER);
    k.st = NXK_S_NEED_PIN;
    return k.st;
}

nxk_state_t NxKey_ConfirmBind(void)
{
    if (k.st != NXK_S_NEED_BIND || k.board_cid) return k.st;
    nxk_reason_t r = store_add(E_BIND, k.cid, k.serial);
    if (r) return reject(r);
    k.board_cid = store_find_cid();
    if (k.board_cid != k.cid) return reject(NXK_R_CUSTOMER);
    k.st = NXK_S_NEED_PIN;
    return k.st;
}

nxk_state_t NxKey_SubmitPin(const char *pin)
{
    uint8_t st, left = 0;
    uint16_t n, len = (uint16_t)strlen(pin);
    if (k.st != NXK_S_NEED_PIN) return k.st;
    if (len < NXK_PIN_MIN || len > NXK_PIN_MAX) { k.why = NXK_R_BAD_PIN; return k.st; }
    if (cmd(NXK_CMD_PIN, (const uint8_t *)pin, len, &left, 1, &n, &st, 500)) return reject(NXK_R_COMM);
    k.tries = left;
    if (st == NXK_ST_PIN_LOCKED) return reject(NXK_R_PIN_LOCKED);
    if (st != NXK_ST_OK) { k.why = NXK_R_BAD_PIN; return k.st; }        /* resta in attesa PIN */
    k.st = NXK_S_UNLOCKED; k.why = NXK_R_OK; k.polls = 0;
    return challenge();
}

void NxKey_Detach(void)
{
    uint32_t b = k.board_cid;
    memset(&k, 0, sizeof k);
    k.board_cid = b;
}

nxk_state_t NxKey_Poll(void)
{
    uint8_t info[NXK_INFO_LEN], st;
    uint16_t n;
    if (k.st == NXK_S_NONE) return k.st;
    if (cmd(NXK_CMD_INFO, 0, 0, info, sizeof info, &n, &st, 500) || st != NXK_ST_OK || n != NXK_INFO_LEN ||
        memcmp(info + 16, k.cert, NXK_CERT_LEN) != 0) {
        NxKey_Detach();                       /* token tolto o sostituito: blocco immediato */
        return k.st;
    }
    if (k.st == NXK_S_UNLOCKED) {
        if (NxKey_IsRevoked(k.serial)) return reject(NXK_R_REVOKED);
        if (++k.polls >= AUTH_EVERY) { k.polls = 0; return challenge(); }
    }
    return k.st;
}

nxk_state_t  NxKey_State(void)   { return k.st; }
nxk_reason_t NxKey_Reason(void)  { return k.why; }
uint32_t     NxKey_Serial(void)  { return k.serial; }
uint8_t      NxKey_PinTries(void){ return k.tries; }
const char  *NxKey_Name(void)    { return k.name; }
const char  *NxKey_Company(void) { return k.company; }
uint32_t     NxKey_BoardCid(void){ return k.board_cid; }

nxk_reason_t NxKey_Revoke(uint32_t serial)
{
    if (k.st != NXK_S_UNLOCKED || !(k.flags & NXK_F_REVOKE)) return NXK_R_NOT_ALLOWED;
    if (NxKey_IsRevoked(serial)) return NXK_R_OK;
    nxk_reason_t r = store_add(E_REVOKE, serial, k.serial);
    if (!r) NxKey_LogChange(0xFFFF, (int32_t)serial, 0);     /* traccia della revoca nel registro */
    if (!r && serial == k.serial) reject(NXK_R_REVOKED);
    return r;
}

nxk_reason_t NxKey_ApplyRevocationFile(const uint8_t *f, uint32_t len, uint32_t *added)
{
    *added = 0;
    if (len < NXK_REV_HDR + 64) return NXK_R_FORMAT;
    uint16_t cnt = nxk_rd16(f + 6);
    if (nxk_rd32(f) != NXK_REV_MAGIC || f[4] != 1 || cnt > NXK_REV_MAX || len != NXK_REV_HDR + 4u * cnt + 64u) return NXK_R_FORMAT;
    if (!verify(NXK_ROOT_PUB, f, len - 64, f + len - 64)) return NXK_R_SIGNATURE;
    if (!k.board_cid || nxk_rd32(f + 8) != k.board_cid) return NXK_R_CUSTOMER;   /* file di un altro cliente: ignorato */
    for (uint16_t i = 0; i < cnt; i++) {
        uint32_t s = nxk_rd32(f + NXK_REV_HDR + 4u * i);
        if (NxKey_IsRevoked(s)) continue;
        nxk_reason_t r = store_add(E_REVOKE, s, 0);
        if (r) return r;
        (*added)++;
    }
    return NXK_R_OK;
}

void NxKey_LogChange(uint16_t param, int32_t old_val, int32_t new_val)
{
    nxk_log_t l;
    nxk_port_now(&l.day, &l.sec);
    l.serial = (k.st == NXK_S_UNLOCKED) ? k.serial : 0;
    l.param = param; l.old_val = old_val; l.new_val = new_val;
    nxk_port_log(&l);
}
