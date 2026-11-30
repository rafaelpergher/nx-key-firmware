# NX-KEY token - firmware STM32F042F6P6
#   make            firmware di sviluppo (comando per tornare al bootloader USB)  -> build/nx-key.bin
#   make DEV=0      firmware di produzione
#   make flash      programma via USB (DFU) con dfu-util
TARGET  = nx-key
DEV    ?= 1
BUILD   = build
TOK     = ..
FW      = ../..

ROOT_PUB ?= $(firstword $(wildcard $(FW)/tools/nexus_keys/nxk_root_pub.c) Core/Src/nxk_root_pub_vuota.c)

HAL = Drivers/STM32F0xx_HAL_Driver/Src
USBL = Middlewares/ST/STM32_USB_Device_Library

C_SOURCES = \
  Core/Src/main.c Core/Src/stm32f0xx_it.c Core/Src/stm32f0xx_hal_msp.c Core/Src/system_stm32f0xx.c \
  USB/usb_device.c USB/usbd_conf.c USB/usbd_desc.c USB/usbd_cdc_if.c \
  $(HAL)/stm32f0xx_hal.c $(HAL)/stm32f0xx_hal_cortex.c $(HAL)/stm32f0xx_hal_rcc.c $(HAL)/stm32f0xx_hal_rcc_ex.c \
  $(HAL)/stm32f0xx_hal_gpio.c $(HAL)/stm32f0xx_hal_flash.c $(HAL)/stm32f0xx_hal_flash_ex.c \
  $(HAL)/stm32f0xx_hal_pcd.c $(HAL)/stm32f0xx_hal_pcd_ex.c $(HAL)/stm32f0xx_ll_usb.c \
  $(HAL)/stm32f0xx_hal_pwr.c $(HAL)/stm32f0xx_hal_pwr_ex.c \
  $(USBL)/Core/Src/usbd_core.c $(USBL)/Core/Src/usbd_ctlreq.c $(USBL)/Core/Src/usbd_ioreq.c \
  $(USBL)/Class/CDC/Src/usbd_cdc.c \
  $(TOK)/nxt_core.c $(TOK)/nxt_atecc.c $(TOK)/nxt_port_stm32f042.c \
  $(FW)/common/nxk_crc.c $(FW)/common/nxk_sha256.c $(FW)/board/uECC/uECC.c \
  $(ROOT_PUB)
ASM_SOURCES = Core/startup_stm32f042x6.s

PREFIX = arm-none-eabi-
CC = $(PREFIX)gcc
OBJCOPY = $(PREFIX)objcopy
SIZE = $(PREFIX)size

MCU = -mcpu=cortex-m0 -mthumb
DEFS = -DSTM32F042x6 -DUSE_HAL_DRIVER \
  -DuECC_PLATFORM=uECC_arm_thumb -DuECC_OPTIMIZATION_LEVEL=0 -DuECC_SQUARE_FUNC=0 \
  -DuECC_SUPPORTS_secp160r1=0 -DuECC_SUPPORTS_secp192r1=0 -DuECC_SUPPORTS_secp224r1=0 -DuECC_SUPPORTS_secp256k1=0 \
  -DuECC_SUPPORT_COMPRESSED_POINT=0
ifeq ($(DEV),1)
DEFS += -DNXT_DEV
endif
INCS = -ICore/Inc -IUSB -IDrivers/STM32F0xx_HAL_Driver/Inc -IDrivers/CMSIS/Device/ST/STM32F0xx/Include -IDrivers/CMSIS/Include \
  -I$(USBL)/Core/Inc -I$(USBL)/Class/CDC/Inc -I$(TOK) -I$(FW)/common

CFLAGS = $(MCU) $(DEFS) $(INCS) -Os -Wall -ffunction-sections -fdata-sections -std=gnu11
LDFLAGS = $(MCU) -specs=nano.specs -nostartfiles -TSTM32F042F6Px_FLASH.ld -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map -Wl,--print-memory-usage

OBJS = $(addprefix $(BUILD)/,$(notdir $(C_SOURCES:.c=.o))) $(addprefix $(BUILD)/,$(notdir $(ASM_SOURCES:.s=.o)))
vpath %.c $(sort $(dir $(C_SOURCES)))
vpath %.s $(sort $(dir $(ASM_SOURCES)))

all: $(BUILD)/$(TARGET).bin

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	$(CC) -c $(CFLAGS) $< -o $@
$(BUILD)/%.o: %.s Makefile | $(BUILD)
	$(CC) -c $(MCU) -x assembler-with-cpp $< -o $@
$(BUILD)/$(TARGET).elf: $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@
	$(SIZE) $@
$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@
$(BUILD):
	mkdir -p $@

flash: $(BUILD)/$(TARGET).bin
	dfu-util -a 0 -s 0x08000000:leave -D $<

clean:
	rm -rf $(BUILD)
.PHONY: all flash clean
