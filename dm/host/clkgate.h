// GANUPI: the quick way for the game's reads of the system counter (mrs cntpct_el0 / cntvct_el0, which the rewriter turned into gate blocks), entry.S dm_gate.
// The gate saves every register, switches stack and asks the kernel's clock: 72 to 108 ns a read on a Snapdragon 8 Elite Gen 5, where the console's instruction takes about 3.
// Unity stamps its graphics commands with this counter: Ori and the Will of the Wisps read it some 20,000 times a frame, 43 % of its graphics thread.
// The device's own counter runs at the console's 19.2 MHz on Qualcomm's chips, so the guest's counter there is that counter less a constant. The gate reads it in place, as the
// console's bare instruction does (no barrier of its own: nn::os::GetSystemTickOrdered brings its dsb and isb with it, and they stay in the game's code).
// Everything else (a frozen clock, DM_DETCLOCK, a Switch 2 game's 31.25 MHz, another counter rate, a gate the table has no room for) goes the long way, hle.c gate_dispatch
#pragma once
#include <stdint.h>

#define CLK_GATE_BITS 12                              // = entry.S CLK_GATE_BITS
#define CLK_GATE_K 0x9E3779B97F4A7C15ull              // = entry.S CLK_GATE_K
#define CLK_GATE_N (1u << CLK_GATE_BITS)
#if defined(__ANDROID__) || defined(__linux__)
#define CLK_HIDDEN __attribute__((visibility("hidden")))   // entry.S reaches both with adrp
#else
#define CLK_HIDDEN
#endif
// One word a clock gate: its return point | the number of the register the instruction writes << 56. A gate stands at its hash or one place on (a game has some 30 to 200, and where
// they fall moves with every start); one that finds both taken goes the long way
extern CLK_HIDDEN uint64_t dm_clk_gates[CLK_GATE_N + 1];
// What the quick way takes off the counter: (offset << 1) | 1, or 0 while the long way answers. One word, so a reader never sees half of a change
extern CLK_HIDDEN _Atomic uint64_t dm_clk_word;

static inline unsigned clk_gate_h(uint64_t ret) { return (unsigned)(((ret >> 2) * CLK_GATE_K) >> (64 - CLK_GATE_BITS)); }
static inline uint64_t clk_gate_word(uint64_t off) { return off << 1 | 1; }   // the offset wraps: its top bit is a sign, and asr #1 brings it back
// 1: the gate at ret, whose instruction writes x<reg>, has the quick way. x18 (the thread slot's), x29, x30 and xzr stay with the long way
static inline int clk_gate_add(uint64_t *tab, uint64_t ret, int reg) {
    if (reg < 0 || reg > 28 || reg == 18 || !ret || ret >> 48) return 0;
    uint64_t *e = &tab[clk_gate_h(ret)];
    if (*e && *++e) return 0;
    *e = ret | (uint64_t)reg << 56; return 1;
}
