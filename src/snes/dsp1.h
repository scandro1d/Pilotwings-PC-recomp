// DSP-1 math coprocessor (NEC uPD77C25 with Nintendo's DSP-1 program), high-level emulation.
// Commands are computed natively with the fixed-point steps the firmware is known to use, so no
// firmware image is needed. Mapped by cart.c for LoROM DSP-1 carts at $30-$3F/$B0-$BF:8000-FFFF
// (Pilotwings: DR at $3F:8000, SR at $3F:C000).
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "statehandler.h"

void dsp1_reset(void);
uint8_t dsp1_read(uint16_t adr);            // adr < $C000: data register, else status register
void dsp1_write(uint16_t adr, uint8_t val);
void dsp1_handleState(StateHandler* sh);
