/* NX-KEY token - funzioni da implementare sul STM32F042 (vedi nxt_port_stm32f042.c). */
#ifndef NXT_PORT_H
#define NXT_PORT_H
#include <stdint.h>
#include "../common/nxk_proto.h"

typedef struct {
    uint32_t magic;                 /* NXT_STORE_MAGIC se valido */
    uint8_t  state;                 /* NXK_TOK_BLANK / READY / PIN_LOCKED */
    uint8_t  tries;                 /* tentativi PIN rimasti */
    uint8_t  rsv[2];
    uint8_t  cert[NXK_CERT_LEN];
    uint8_t  salt[16];
    uint8_t  pin_hash[32];          /* SHA-256(sale | PIN) */
    uint16_t crc;
} nxt_store_t;
#define NXT_STORE_MAGIC 0x4E585453u

int  nxt_port_load(nxt_store_t *s);          /* 0 = ok */
int  nxt_port_save(const nxt_store_t *s);    /* scrittura in flash (pagina dedicata) */

/* elemento sicuro (ATECC608B o emulazione software nei test) */
int  se_serial(uint8_t sn[9]);
int  se_new_key(uint8_t pub[64]);            /* configura e blocca l'ATECC se nuovo, poi genera una nuova chiave privata */
int  se_pub_key(uint8_t pub[64]);            /* chiave pubblica della chiave privata attuale */
int  se_sign(const uint8_t digest[32], uint8_t sig[64]);

extern const uint8_t NXK_ROOT_PUB[64];

#ifdef NXT_DEV
void nxt_port_dfu(void);                     /* solo sviluppo: riavvio nel bootloader USB dopo la risposta */
#endif
#endif
