/* NX-KEY lato scheda - funzioni da implementare sulla scheda di comando (vedi nxk_port_stm32h5.c). */
#ifndef NXK_PORT_H
#define NXK_PORT_H
#include <stdint.h>

typedef struct {
    uint32_t day;      /* giorni dal 01/01/2000 */
    uint32_t sec;      /* secondi nel giorno */
    uint32_t serial;   /* token che ha fatto la modifica (0 = senza token) */
    uint16_t param;    /* identificativo parametro (es. 0x0412 = menu 4.1.12) */
    int32_t  old_val;
    int32_t  new_val;
} nxk_log_t;

/* trasporto USB (classe CDC host): invia una richiesta e riceve la risposta completa. 0 = ok */
int      nxk_port_xfer(const uint8_t *tx, uint32_t txlen, uint8_t *rx, uint32_t rxmax, uint32_t *rxlen, uint32_t timeout_ms);
/* numeri casuali veri (RNG hardware) */
void     nxk_port_random(uint8_t *buf, uint32_t n);
/* data/ora dell'orologio della scheda; day = 0 se l'orologio non e' impostato */
void     nxk_port_now(uint32_t *day, uint32_t *sec);
/* memoria a scrittura singola (OTP): voci da 16 byte, una voce vuota vale 0xFF..FF. Mai cancellata. */
uint32_t nxk_port_store_slots(void);
int      nxk_port_store_read(uint32_t idx, uint8_t e[16]);
int      nxk_port_store_write(uint32_t idx, const uint8_t e[16]);
/* registro modifiche (memoria eventi della scheda) */
void     nxk_port_log(const nxk_log_t *l);

/* chiave pubblica radice Nexus (generata da nxkey_tool.py init-root) */
extern const uint8_t NXK_ROOT_PUB[64];
#endif
