/* NX-KEY token - STM32F042F6P6 */
#ifndef MAIN_H
#define MAIN_H
#include "stm32f0xx_hal.h"

/* pin della scheda PCBD000051-01 */
#define LED_PORT  GPIOA
#define LED_PIN   GPIO_PIN_5      /* LED verde, attivo alto (R4 1k) */
#define SCL_PORT  GPIOA
#define SCL_PIN   GPIO_PIN_7      /* ATECC608B SCL, push-pull */
#define SDA_PORT  GPIOB
#define SDA_PIN   GPIO_PIN_1      /* ATECC608B SDA, open-drain con pull-up R3 4k7 */

void Error_Handler(void);
void NXT_Main(void);
void NXT_UsbRx(uint8_t b);
#endif
