#ifndef NXT_CORE_H
#define NXT_CORE_H
#include <stdint.h>
void     nxt_init(void);
/* elabora una trama completa ricevuta da USB; scrive la risposta in tx. Ritorna la lunghezza della risposta (0 = nessuna). */
uint32_t nxt_handle(const uint8_t *rx, uint32_t rxlen, uint8_t *tx, uint32_t txmax);
/* ricezione a byte (USB CDC): ritorna la lunghezza della risposta quando una trama e' completa */
uint32_t nxt_feed(uint8_t b, uint8_t *tx, uint32_t txmax);
#endif
