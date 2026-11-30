/* Porta seriale virtuale: i byte ricevuti vanno al protocollo del token (NXT_UsbRx) */
#include "usbd_cdc_if.h"
#include "main.h"

#define RX_SIZE 64U
extern USBD_HandleTypeDef hUsbDeviceFS;

static uint8_t RxBuf[RX_SIZE];
static uint8_t LineCoding[7] = { 0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08 };   /* 115200 8N1 (solo informativo) */

static int8_t CDC_Init_FS(void)
{
    USBD_CDC_SetTxBuffer(&hUsbDeviceFS, 0, 0);
    USBD_CDC_SetRxBuffer(&hUsbDeviceFS, RxBuf);
    return USBD_OK;
}

static int8_t CDC_DeInit_FS(void) { return USBD_OK; }

static int8_t CDC_Control_FS(uint8_t cmd, uint8_t *pbuf, uint16_t length)
{
    (void)length;
    if (cmd == CDC_SET_LINE_CODING) memcpy(LineCoding, pbuf, sizeof LineCoding);
    else if (cmd == CDC_GET_LINE_CODING) memcpy(pbuf, LineCoding, sizeof LineCoding);
    return USBD_OK;
}

static int8_t CDC_Receive_FS(uint8_t *Buf, uint32_t *Len)
{
    for (uint32_t i = 0; i < *Len; i++) NXT_UsbRx(Buf[i]);
    USBD_CDC_SetRxBuffer(&hUsbDeviceFS, RxBuf);
    USBD_CDC_ReceivePacket(&hUsbDeviceFS);
    return USBD_OK;
}

static int8_t CDC_TransmitCplt_FS(uint8_t *Buf, uint32_t *Len, uint8_t epnum)
{
    (void)Buf; (void)Len; (void)epnum;
    return USBD_OK;
}

USBD_CDC_ItfTypeDef USBD_Interface_fops_FS = { CDC_Init_FS, CDC_DeInit_FS, CDC_Control_FS, CDC_Receive_FS, CDC_TransmitCplt_FS };

uint8_t CDC_Ready(void) { return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED; }

uint8_t CDC_Transmit_FS(uint8_t *Buf, uint16_t Len)
{
    USBD_CDC_HandleTypeDef *h = (USBD_CDC_HandleTypeDef *)hUsbDeviceFS.pClassData;
    if (!CDC_Ready() || h == 0) return USBD_FAIL;
    if (h->TxState != 0) return USBD_BUSY;
    USBD_CDC_SetTxBuffer(&hUsbDeviceFS, Buf, Len);
    return USBD_CDC_TransmitPacket(&hUsbDeviceFS);
}
