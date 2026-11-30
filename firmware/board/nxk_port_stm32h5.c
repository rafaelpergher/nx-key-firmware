/* Port NX-KEY sulla scheda di comando (STM32H563, revisione con presa USB-C host su PA11/PA12).
 * Trasporto: USB host classe CDC (stack USB host ST / USBX). Revoche e cliente: area OTP del STM32H5.
 * Da completare con i nomi reali del progetto (RTC, registro eventi, stack USB). */
#include <string.h>
#include "main.h"
#include "nxk_port.h"

extern RNG_HandleTypeDef hrng;

/* ---------- trasporto: implementato sopra la classe CDC host ---------- */
extern int UsbHostCdc_Write(const uint8_t *d, uint32_t n);                 /* da scrivere con lo stack USB host */
extern int UsbHostCdc_Read(uint8_t *d, uint32_t max, uint32_t timeout_ms); /* ritorna i byte letti */

int nxk_port_xfer(const uint8_t *tx, uint32_t txlen, uint8_t *rx, uint32_t rxmax, uint32_t *rxlen, uint32_t tmo)
{
    uint32_t got = 0, t0 = HAL_GetTick();
    if (UsbHostCdc_Write(tx, txlen)) return -1;
    while (HAL_GetTick() - t0 < tmo) {
        int n = UsbHostCdc_Read(rx + got, rxmax - got, 5);
        if (n > 0) got += (uint32_t)n;
        if (got >= 4 && got >= 6u + (uint32_t)(rx[2] | (rx[3] << 8))) { *rxlen = got; return 0; }
    }
    return -1;
}

void nxk_port_random(uint8_t *b, uint32_t n)
{
    uint32_t r;
    while (n) { HAL_RNG_GenerateRandomNumber(&hrng, &r); uint32_t k = n < 4 ? n : 4; memcpy(b, &r, k); b += k; n -= k; }
}

/* ---------- data/ora: dall'RTC della scheda ---------- */
extern int Rtc_Valid(void);
extern uint32_t Rtc_DaysSince2000(void);
extern uint32_t Rtc_SecondsOfDay(void);
void nxk_port_now(uint32_t *day, uint32_t *sec) { *day = Rtc_Valid() ? Rtc_DaysSince2000() : 0; *sec = Rtc_SecondsOfDay(); }

/* ---------- OTP: voci da 16 byte, scrittura singola ----------
 * STM32H5: area OTP utente in flash (vedi RM0481, "OTP area"). Verificare base, dimensione e granularita'
 * di programmazione sul manuale prima del primo lotto (qui: 2 KB = 128 voci, scrittura a quad-word). */
#define NXK_OTP_BASE   0x08FFF000u
#define NXK_OTP_SLOTS  128u
uint32_t nxk_port_store_slots(void) { return NXK_OTP_SLOTS; }
int nxk_port_store_read(uint32_t i, uint8_t e[16]) { memcpy(e, (const void *)(NXK_OTP_BASE + 16u * i), 16); return 0; }
int nxk_port_store_write(uint32_t i, const uint8_t e[16])
{
    uint32_t q[4];
    memcpy(q, e, 16);
    HAL_FLASH_Unlock();
    HAL_FLASH_OB_Unlock();
    int r = HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD_OTP, NXK_OTP_BASE + 16u * i, (uint32_t)q) != HAL_OK;
    HAL_FLASH_OB_Lock();
    HAL_FLASH_Lock();
    return r;
}

/* ---------- registro modifiche: memoria eventi della scheda (SD / flash) ---------- */
extern void EventLog_Write(const void *rec, uint32_t len);
void nxk_port_log(const nxk_log_t *l) { EventLog_Write(l, sizeof *l); }
