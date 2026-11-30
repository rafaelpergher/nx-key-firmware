#ifndef NXT_ATECC_H
#define NXT_ATECC_H
#include <stdint.h>
/* bus I2C (da implementare con HAL): 0 = ok, !0 = NACK/errore */
int  atca_i2c_write(uint8_t addr7, const uint8_t *d, uint16_t n);
int  atca_i2c_read(uint8_t addr7, uint8_t *d, uint16_t n);
void atca_wake_pulse(void);      /* SDA bassa >= 60 us (es. scrittura all'indirizzo 0x00 a 100 kHz) */
void atca_delay_ms(uint32_t ms);
#define ATCA_ADDR 0x60           /* ATECC608B-MAHDA: 0xC0 a 8 bit */
#endif
