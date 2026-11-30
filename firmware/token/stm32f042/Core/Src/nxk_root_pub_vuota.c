/* Chiave radice assente: usata solo se manca tools/nexus_keys/nxk_root_pub.c (creata con "nxkey_tool.py init-root").
 * Con questa chiave il token funziona (INFO, PIN, firma) ma rifiuta ogni certificato: non si puo' emettere. */
#include <stdint.h>
const uint8_t NXK_ROOT_PUB[64] = { 0 };
