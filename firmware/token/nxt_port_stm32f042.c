/* Port NX-KEY token su STM32F042F6P6 (progetto in stm32f042/: USB device CDC su PA11/PA12 rimappati,
 * HSI48 + CRS, PB1 = SDA GPIO open-drain (pull-up R3), PA7 = SCL GPIO push-pull, PA5 = LED).
 * I2C via software: sul TSSOP-20 l'I2C hardware e' solo su PF0/PF1 o PA9/PA10 (usati dall'USB).
 * Compilato dal Makefile di stm32f042/ insieme a nxt_core.c, nxt_atecc.c, i file di common e uECC.c. */
#include <string.h>
#include "main.h"
#include "usbd_cdc_if.h"
#include "nxt_core.h"
#include "nxt_port.h"
#include "nxt_atecc.h"

/* ultima pagina di flash (1 KB) riservata ai dati del token */
#define NXT_FLASH_ADDR   (FLASH_BASE + 31u * FLASH_PAGE_SIZE)

int nxt_port_load(nxt_store_t *s) { memcpy(s, (const void *)NXT_FLASH_ADDR, sizeof *s); return 0; }

int nxt_port_save(const nxt_store_t *s)
{
    FLASH_EraseInitTypeDef e = { .TypeErase = FLASH_TYPEERASE_PAGES, .PageAddress = NXT_FLASH_ADDR, .NbPages = 1 };
    uint32_t err, i;
    uint16_t hw;
    HAL_FLASH_Unlock();
    if (HAL_FLASHEx_Erase(&e, &err) != HAL_OK) { HAL_FLASH_Lock(); return -1; }
    for (i = 0; i < sizeof *s; i += 2) {
        hw = 0xFFFFu;
        memcpy(&hw, (const uint8_t *)s + i, (sizeof *s - i) < 2 ? 1 : 2);
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, NXT_FLASH_ADDR + i, hw) != HAL_OK) { HAL_FLASH_Lock(); return -1; }
    }
    HAL_FLASH_Lock();
    return 0;
}

/* ---- I2C software ~100 kHz: unico master e l'ATECC non allunga il clock, quindi SCL push-pull senza pull-up ---- */
#define SDA_H()  (GPIOB->BSRR = GPIO_PIN_1)
#define SDA_L()  (GPIOB->BRR  = GPIO_PIN_1)
#define SDA_IN() ((GPIOB->IDR & GPIO_PIN_1) != 0u)
#define SCL_H()  (GPIOA->BSRR = GPIO_PIN_7)
#define SCL_L()  (GPIOA->BRR  = GPIO_PIN_7)

static void dly(void) { for (volatile uint32_t i = 0; i < 20u; i++) {} }   /* ~5 us a 48 MHz */

static void i2c_start(void) { SDA_H(); SCL_H(); dly(); SDA_L(); dly(); SCL_L(); dly(); }
static void i2c_stop(void)  { SDA_L(); dly(); SCL_H(); dly(); SDA_H(); dly(); }

static int i2c_tx(uint8_t b)                    /* 0 = ACK */
{
    int nack;
    for (uint8_t m = 0x80u; m; m >>= 1) {
        if (b & m) SDA_H(); else SDA_L();
        dly(); SCL_H(); dly(); SCL_L();
    }
    SDA_H(); dly(); SCL_H(); dly();
    nack = SDA_IN();
    SCL_L(); dly();
    return nack;
}

static uint8_t i2c_rx(int ack)
{
    uint8_t b = 0;
    SDA_H();
    for (int i = 0; i < 8; i++) {
        dly(); SCL_H(); dly();
        b = (uint8_t)((b << 1) | (SDA_IN() ? 1u : 0u));
        SCL_L();
    }
    if (ack) SDA_L();
    dly(); SCL_H(); dly(); SCL_L(); SDA_H(); dly();
    return b;
}

int atca_i2c_write(uint8_t a, const uint8_t *d, uint16_t n)
{
    i2c_start();
    if (i2c_tx((uint8_t)(a << 1))) { i2c_stop(); return 1; }
    while (n--) if (i2c_tx(*d++)) { i2c_stop(); return 1; }
    i2c_stop();
    return 0;
}

int atca_i2c_read(uint8_t a, uint8_t *d, uint16_t n)
{
    i2c_start();
    if (i2c_tx((uint8_t)((a << 1) | 1u))) { i2c_stop(); return 1; }
    while (n) { *d++ = i2c_rx(n > 1u); n--; }
    i2c_stop();
    return 0;
}

void atca_wake_pulse(void) { SDA_L(); for (int i = 0; i < 16; i++) dly(); SDA_H(); }   /* SDA bassa ~80 us */
void atca_delay_ms(uint32_t ms) { HAL_Delay(ms); }

/* ---- USB CDC: NXT_UsbRx() e' chiamata nell'interrupt USB (CDC_Receive_FS): i byte vanno in un buffer
 * circolare e il protocollo gira nel loop principale, perche' l'ATECC usa HAL_Delay (SysTick) ---- */
static uint8_t txbuf[NXK_INFO_LEN + 8];
static uint32_t txlen;
static volatile uint8_t rxq[320];
static volatile uint16_t rxh, rxt;
void NXT_UsbRx(uint8_t b)
{
    uint16_t h = (uint16_t)((rxh + 1u) % sizeof rxq);
    if (h != rxt) { rxq[rxh] = b; rxh = h; }
}

#ifdef NXT_DEV
/* Solo firmware di sviluppo: torna al bootloader USB (DFU) di sistema per riprogrammare senza ST-Link.
 * BOOT0 e' a massa sulla scheda: si cancella la prima pagina (flash "vuota") e si ricaricano le option byte,
 * cosi' al riavvio il micro entra nel bootloader. Gira dalla RAM con le interruzioni disabilitate. */
static volatile uint8_t dfu_req;
void nxt_port_dfu(void) { dfu_req = 1; }

__attribute__((section(".RamFunc"), noinline)) static void enter_dfu(void)
{
    __disable_irq();
    FLASH->KEYR = FLASH_KEY1; FLASH->KEYR = FLASH_KEY2;
    FLASH->OPTKEYR = FLASH_OPTKEY1; FLASH->OPTKEYR = FLASH_OPTKEY2;
    while (FLASH->SR & FLASH_SR_BSY) {}
    FLASH->CR |= FLASH_CR_PER;
    FLASH->AR = FLASH_BASE;
    FLASH->CR |= FLASH_CR_STRT;
    while (FLASH->SR & FLASH_SR_BSY) {}
    FLASH->CR &= ~FLASH_CR_PER;
    FLASH->CR |= FLASH_CR_OBL_LAUNCH;                /* ricarica option byte e riavvia */
    for (;;) {}
}
#endif

/* LED su PA5: lampeggio lento = in attesa del PC, acceso fisso = collegato (porta seriale aperta) */
void NXT_Main(void)
{
    uint32_t t = 0;
    nxt_init();
    for (;;) {
        while (rxt != rxh && txlen == 0u) {
            uint8_t b = rxq[rxt];
            rxt = (uint16_t)((rxt + 1u) % sizeof rxq);
            txlen = nxt_feed(b, txbuf, sizeof txbuf);
        }
        if (txlen) {
            uint32_t t0 = HAL_GetTick();
            while (CDC_Transmit_FS(txbuf, (uint16_t)txlen) == USBD_BUSY && HAL_GetTick() - t0 < 100u) {}
            txlen = 0;
        }
#ifdef NXT_DEV
        if (dfu_req) { HAL_Delay(50); enter_dfu(); }
#endif
        if (CDC_Ready()) HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);
        else if (HAL_GetTick() - t >= 500u) { t = HAL_GetTick(); GPIOA->ODR ^= GPIO_PIN_5; }
    }
}
