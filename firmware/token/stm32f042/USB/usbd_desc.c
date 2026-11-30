/* Descrittori USB del token: porta seriale virtuale (CDC), numero di serie dall'UID del micro */
#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_ctlreq.h"

#define USBD_VID         0x0483
#define USBD_PID         0x5740
#define USBD_LANGID      0x0409
#define STR_MFC          "Nexus Lifts"
#define STR_PRODUCT      "NX-KEY"
#define STR_CONFIG       "CDC"
#define STR_INTERFACE    "NX-KEY CDC"

static uint8_t *dev_desc(USBD_SpeedTypeDef s, uint16_t *len);
static uint8_t *langid_desc(USBD_SpeedTypeDef s, uint16_t *len);
static uint8_t *mfc_desc(USBD_SpeedTypeDef s, uint16_t *len);
static uint8_t *product_desc(USBD_SpeedTypeDef s, uint16_t *len);
static uint8_t *serial_desc(USBD_SpeedTypeDef s, uint16_t *len);
static uint8_t *config_desc(USBD_SpeedTypeDef s, uint16_t *len);
static uint8_t *itf_desc(USBD_SpeedTypeDef s, uint16_t *len);

USBD_DescriptorsTypeDef FS_Desc = { dev_desc, langid_desc, mfc_desc, product_desc, serial_desc, config_desc, itf_desc };

__ALIGN_BEGIN static uint8_t DevDesc[USB_LEN_DEV_DESC] __ALIGN_END = {
    0x12, USB_DESC_TYPE_DEVICE, 0x00, 0x02,
    0x02, 0x02, 0x00,                       /* classe CDC */
    USB_MAX_EP0_SIZE,
    LOBYTE(USBD_VID), HIBYTE(USBD_VID), LOBYTE(USBD_PID), HIBYTE(USBD_PID),
    0x00, 0x01,                             /* bcdDevice 1.00 */
    USBD_IDX_MFC_STR, USBD_IDX_PRODUCT_STR, USBD_IDX_SERIAL_STR,
    USBD_MAX_NUM_CONFIGURATION
};
__ALIGN_BEGIN static uint8_t LangID[4] __ALIGN_END = { 4, USB_DESC_TYPE_STRING, LOBYTE(USBD_LANGID), HIBYTE(USBD_LANGID) };
__ALIGN_BEGIN static uint8_t StrDesc[USBD_MAX_STR_DESC_SIZ] __ALIGN_END;
__ALIGN_BEGIN static uint8_t SerialStr[2 + 24 * 2] __ALIGN_END;

static uint8_t *dev_desc(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; *len = sizeof DevDesc; return DevDesc; }
static uint8_t *langid_desc(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; *len = sizeof LangID; return LangID; }
static uint8_t *str(const char *t, uint16_t *len) { USBD_GetString((uint8_t *)t, StrDesc, len); return StrDesc; }
static uint8_t *mfc_desc(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return str(STR_MFC, len); }
static uint8_t *product_desc(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return str(STR_PRODUCT, len); }
static uint8_t *config_desc(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return str(STR_CONFIG, len); }
static uint8_t *itf_desc(USBD_SpeedTypeDef s, uint16_t *len) { (void)s; return str(STR_INTERFACE, len); }

static uint8_t *serial_desc(USBD_SpeedTypeDef s, uint16_t *len)
{
    static const char hex[] = "0123456789ABCDEF";
    const uint32_t uid[3] = { HAL_GetUIDw0(), HAL_GetUIDw1(), HAL_GetUIDw2() };
    (void)s;
    SerialStr[0] = sizeof SerialStr; SerialStr[1] = USB_DESC_TYPE_STRING;
    for (int i = 0; i < 24; i++) {
        SerialStr[2 + 2 * i] = (uint8_t)hex[(uid[i / 8] >> (28 - 4 * (i % 8))) & 0xFu];
        SerialStr[3 + 2 * i] = 0;
    }
    *len = sizeof SerialStr;
    return SerialStr;
}
