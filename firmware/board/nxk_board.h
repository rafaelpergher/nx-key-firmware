/* NX-KEY lato scheda: riconoscimento del token del tecnico, associazione al cliente, revoca, registro modifiche. */
#ifndef NXK_BOARD_H
#define NXK_BOARD_H
#include <stdint.h>

typedef enum {
    NXK_S_NONE = 0,     /* nessun token */
    NXK_S_NEED_BIND,    /* scheda non associata: chiedere conferma "Associare a <cliente>?" */
    NXK_S_NEED_PIN,     /* token valido: chiedere il PIN */
    NXK_S_UNLOCKED,     /* tecnico riconosciuto: modifiche abilitate */
    NXK_S_REJECTED,     /* token rifiutato: vedi NxKey_Reason() */
} nxk_state_t;

typedef enum {
    NXK_R_OK = 0, NXK_R_COMM, NXK_R_FORMAT, NXK_R_SIGNATURE, NXK_R_EXPIRED, NXK_R_CUSTOMER,
    NXK_R_REVOKED, NXK_R_BAD_PIN, NXK_R_PIN_LOCKED, NXK_R_AUTH, NXK_R_BLANK, NXK_R_TEST_ON_BOUND,
    NXK_R_STORE_FULL, NXK_R_NOT_ALLOWED,
} nxk_reason_t;

void         NxKey_Init(void);
nxk_state_t  NxKey_Attach(void);                    /* token inserito (USB enumerato) */
nxk_state_t  NxKey_ConfirmBind(void);               /* conferma da menu: associa la scheda al cliente del token */
nxk_state_t  NxKey_SubmitPin(const char *pin);      /* PIN digitato dal tecnico */
void         NxKey_Detach(void);                    /* token tolto */
nxk_state_t  NxKey_Poll(void);                      /* ogni ~1 s: controlla presenza, ogni 10 s nuova sfida */

nxk_state_t  NxKey_State(void);
nxk_reason_t NxKey_Reason(void);
uint32_t     NxKey_Serial(void);                    /* numero del token presente */
uint8_t      NxKey_PinTries(void);
const char  *NxKey_Name(void);                      /* tecnico (24 caratteri max) */
const char  *NxKey_Company(void);                   /* cliente */
uint32_t     NxKey_BoardCid(void);                  /* 0 = scheda non associata */

/* revoca permanente di un token su QUESTA scheda (serve un token sbloccato con permesso di revoca) */
nxk_reason_t NxKey_Revoke(uint32_t serial);
int          NxKey_IsRevoked(uint32_t serial);
/* file di revoca Nexus firmato (dalla chiavetta di aggiornamento): applica i seriali del cliente della scheda */
nxk_reason_t NxKey_ApplyRevocationFile(const uint8_t *f, uint32_t len, uint32_t *added);

/* da chiamare per ogni parametro modificato: registra chi, cosa, prima/dopo */
void         NxKey_LogChange(uint16_t param, int32_t old_val, int32_t new_val);
#endif
