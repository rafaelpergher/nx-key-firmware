#include "main.h"
extern PCD_HandleTypeDef hpcd_USB_FS;

void NMI_Handler(void) { }
void HardFault_Handler(void) { for (;;) {} }
void SVC_Handler(void) { }
void PendSV_Handler(void) { }
void SysTick_Handler(void) { HAL_IncTick(); }
void USB_IRQHandler(void) { HAL_PCD_IRQHandler(&hpcd_USB_FS); }

/* richiesto da __libc_init_array senza i file di avvio della libreria C */
void _init(void) { }
