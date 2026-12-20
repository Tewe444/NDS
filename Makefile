# Quaderland DS - benoetigt devkitARM + libnds (devkitPro)
ifeq ($(strip $(DEVKITARM)),)
$(error "DEVKITARM nicht gesetzt")
endif
export DEVKITPRO ?= /opt/devkitpro
LIBNDS := $(DEVKITPRO)/libnds
CC := $(DEVKITARM)/bin/arm-none-eabi-gcc
TARGET := quaderland
# Quelle suchen (falls Ordnerstruktur im Repo abweicht)
SRC := $(firstword $(wildcard source/main.c main.c q/source/main.c q/main.c))
ifeq ($(SRC),)
$(error "main.c nicht gefunden - Ordner source/ mit main.c und atlas_pack.h ins Repo hochladen")
endif
CFLAGS := -O2 -Wall -march=armv5te -mtune=arm946e-s -fomit-frame-pointer -ffast-math -mthumb -mthumb-interwork -I$(LIBNDS)/include -DARM9
LDFLAGS := -specs=ds_arm9.specs -mthumb -mthumb-interwork -L$(LIBNDS)/lib
LIBS := -lnds9 -lm

all: $(TARGET).nds
$(TARGET).elf: $(SRC) $(dir $(SRC))atlas_pack.h
	$(CC) $(CFLAGS) $< $(LDFLAGS) $(LIBS) -o $@
$(TARGET).nds: $(TARGET).elf
	ndstool -c $@ -7 $(LIBNDS)/default.elf -9 $< -b $(LIBNDS)/icon.bmp "Quaderland DS;Open-Source Block-Sandbox;Homebrew"
clean:
	rm -f $(TARGET).elf $(TARGET).nds
