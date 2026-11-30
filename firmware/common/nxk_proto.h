/* NX-KEY - protocollo comune token <-> scheda e formato del certificato.
 * Tutti gli interi sono little endian; chiavi e firme ECDSA P-256 in formato grezzo big endian (X|Y, r|s). */
#ifndef NXK_PROTO_H
#define NXK_PROTO_H
#include <stdint.h>

#define NXK_PROTO_VER      1u

/* ---- certificato del token (firmato dalla chiave radice Nexus) ---- */
#define NXK_CERT_MAGIC     0x314B584Eu      /* "NXK1" */
#define NXK_CERT_BODY_LEN  144u
#define NXK_CERT_LEN       (NXK_CERT_BODY_LEN + 64u)
/* offset nel corpo */
#define NXK_C_MAGIC     0    /* u32 */
#define NXK_C_VER       4    /* u8  = 1 */
#define NXK_C_FLAGS     5    /* u8  NXK_F_* */
#define NXK_C_SERIAL    8    /* u32 numero del token (inciso sulla PCB: NXK-00123) */
#define NXK_C_CID       12   /* u32 codice cliente */
#define NXK_C_ISSUED    16   /* u32 giorni dal 01/01/2000 */
#define NXK_C_EXPIRES   20   /* u32 giorni dal 01/01/2000, 0 = senza scadenza */
#define NXK_C_NAME      24   /* char[24] tecnico */
#define NXK_C_COMPANY   48   /* char[24] cliente */
#define NXK_C_PUB       72   /* u8[64] chiave pubblica dell'ATECC608B del token */
#define NXK_C_SIG       144  /* u8[64] firma Nexus su SHA-256(corpo) */

#define NXK_F_REVOKE   0x01u  /* puo' revocare altri token sulla scheda */
#define NXK_F_TEST     0x02u  /* token di collaudo Nexus: solo su schede non associate, non associa */

/* ---- trama USB (CDC) ----
 * richiesta : 0xA5 cmd len(u16) payload crc16
 * risposta  : 0x5A status len(u16) payload crc16      crc16 CCITT-FALSE da cmd/status a fine payload */
#define NXK_SOF_REQ   0xA5u
#define NXK_SOF_RSP   0x5Au
#define NXK_MAX_PAYLOAD 256u

enum {
    NXK_CMD_INFO       = 0x01, /* -> nxk_info: stato, tentativi PIN, seriale ATECC, certificato */
    NXK_CMD_PIN        = 0x02, /* pin ascii 4..8   -> u8 tentativi rimasti */
    NXK_CMD_AUTH       = 0x03, /* sfida[32]       -> firma[64] (solo dopo PIN corretto) */
    NXK_CMD_SETPIN     = 0x04, /* lenOld pinOld lenNew pinNew */
    NXK_CMD_FACT_INIT  = 0x10, /* (fabbrica, token vuoto) -> seriale ATECC[9] + chiave pubblica[64] */
    NXK_CMD_FACT_CERT  = 0x11, /* certificato[208] + sale[16] + hash PIN[32] */
    NXK_CMD_FACT_RESET = 0x12, /* autorizzazione Nexus firmata[64]: rimette il token vuoto (nuova chiave) */
    NXK_CMD_DEV_DFU    = 0x7E, /* solo firmware di sviluppo del token: riavvio nel bootloader USB */
};

enum {
    NXK_ST_OK = 0, NXK_ST_BAD_FRAME, NXK_ST_BAD_CMD, NXK_ST_BAD_PIN, NXK_ST_PIN_LOCKED,
    NXK_ST_NEED_PIN, NXK_ST_NOT_PROVISIONED, NXK_ST_ALREADY_PROVISIONED, NXK_ST_BAD_CERT,
    NXK_ST_SE_ERROR, NXK_ST_BAD_AUTH,
};

/* stato del token nella risposta INFO */
enum { NXK_TOK_BLANK = 0, NXK_TOK_READY = 1, NXK_TOK_PIN_LOCKED = 2 };
#define NXK_INFO_LEN  (4u + 9u + 3u + NXK_CERT_LEN)  /* ver, stato, tentativi, rsv | seriale ATECC | rsv | cert */

#define NXK_PIN_TRIES  5u
#define NXK_PIN_MIN    4u
#define NXK_PIN_MAX    8u

/* ---- messaggi firmati ---- */
#define NXK_AUTH_TAG    "NXK-AUTH"     /* SHA-256(tag8 | sfida32 | seriale u32 | cid u32) firmato dal token */
#define NXK_RESET_TAG   "NXK-RSET"     /* SHA-256(tag8 | seriale ATECC 9) firmato da Nexus */

/* ---- file di revoca Nexus (sulla chiavetta di aggiornamento) ---- */
#define NXK_REV_MAGIC   0x524B584Eu    /* "NXKR" */
/* magic u32 | ver u8 | rsv u8 | count u16 | cid u32 | seq u32 | seriali u32[count] | firma[64] su SHA-256(tutto prima) */
#define NXK_REV_HDR     16u
#define NXK_REV_MAX     200u

static inline uint32_t nxk_rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint16_t nxk_rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline void nxk_wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static inline void nxk_wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

uint16_t nxk_crc16(const uint8_t *d, uint32_t n);
#endif
