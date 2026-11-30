# NX-KEY – firmware

Firmware del token tecnico NX-KEY di Nexus Lifts e libreria lato scheda.

- `firmware/token/` – firmware del token (STM32F042F6P6 + ATECC608B, USB CDC). Compilazione: `make` in `firmware/token/stm32f042/` (arm-none-eabi-gcc), caricamento via USB DFU con `make flash`.
- `firmware/board/` – riconoscimento e verifica del token sulla scheda di manovra (STM32H5).
- `firmware/common/` – protocollo token ↔ scheda (`nxk_proto.h`), CRC, SHA-256.
- `firmware/tools/` – `nxkey_test.py` (prova del token collegato al PC), `nxkey_tool.py` (emissione e revoca).

La chiave radice Nexus non fa parte del repository: `nxk_root_pub_vuota.c` contiene una chiave vuota di esempio.
