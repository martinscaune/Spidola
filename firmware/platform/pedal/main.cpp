// SPDX-License-Identifier: GPL-3.0-or-later
// The pedal's start-up and main loop. Any failure puts the relay in bypass and blinks the FS1
// LED: see Fault.
#include "board.h"
#include "core/amp.h"
#include "core/chain_switch.h"
#include "core/looper.h"
#include "core/preset_store.h"
#include "pins.h"
#include <cerrno>

using namespace spidola;

namespace {
constexpr bool SDRAM_TEST = true; // true: test all 64 MB at every start; set false for a faster
                                  // start once boards are proven
constexpr const char* CHAIN[] = {
    "gain"}; // blocks at start: one neutral block, until presets are loaded from the flash
constexpr std::uint32_t CODEC_START_MS =
    100; // ms: silence before the relay switches in; generous, to be measured on the first board
constexpr std::uint32_t BLINK_MS = 250; // ms: LED on and off time of the fault code

/// Blinks of the FS1 LED, repeated after a pause.
enum Fault { BAD_CLOCKS = 1, BAD_SDRAM = 2, BAD_FLASH = 3, BAD_AUDIO = 4, CRASHED = 5 };

[[gnu::section(".bss.sdram")]] alignas(64) std::byte slot_mem[2][MAX_SLOTS * SLOT_MEM];
[[gnu::section(".bss.sdram")]] std::int16_t loop_mem[LOOP_SAMPLES];
[[gnu::section(".bss.sdram")]] float amp_mem[AMP_MEM_FLOATS];

Engine engine_a(slot_mem[0], sizeof slot_mem[0]), engine_b(slot_mem[1], sizeof slot_mem[1]);
ChainSwitch chain(engine_a, engine_b);
Looper looper(loop_mem, LOOP_SAMPLES);
Amp amp(amp_mem, AMP_MEM_FLOATS);
LfsPresets presets(board::flash_config());

/// Waits without the tick interrupt, which may be off or broken: about 3 CPU cycles per turn, so
/// roughly right.
void spin(std::uint32_t ms) {
    for (std::uint32_t i = SystemCoreClock / 3000 * ms; i > 0; --i) __NOP();
}

/// Stops everything, bypasses the pedal and blinks the fault code for ever.
[[noreturn]] void fail(Fault code) {
    __disable_irq();
    pins::RELAY_EN.write(false);
    for (;;) {
        for (int i = 0; i < code; ++i) {
            pins::LED_FS1.write(true);
            spin(BLINK_MS);
            pins::LED_FS1.write(false);
            spin(BLINK_MS);
        }
        spin(4 * BLINK_MS);
    }
}
} // namespace

/// One block of audio: the chain, the amp, then the looper, as in the lab.
void board::audio_block(const float* in, float* out, const float* loop_ret,
                        float* loop_send) noexcept {
    chain.process(in, out, loop_ret, loop_send);
    amp.process(out);
    looper.process(out);
}

/// The audio stopped with an error.
void board::audio_failed() noexcept {
    fail(BAD_AUDIO);
}

/// Starts the board step by step, then the audio.
int main() {
    HAL_Init();
    init_pins();
    // Denormals flush to zero, here and in every interrupt.
    __set_FPSCR(__get_FPSCR() | FPU_FPDSCR_FZ_Msk);
    FPU->FPDSCR |= FPU_FPDSCR_FZ_Msk;

    if (!board::init_clocks()) fail(BAD_CLOCKS);
    if (!board::init_memory() || (SDRAM_TEST && !board::test_sdram())) fail(BAD_SDRAM);
    if (!board::init_flash() || !presets.mount()) fail(BAD_FLASH);
    std::size_t slot = 0;
    for (const char* id : CHAIN) chain.live().set_slot(slot++, *find_effect(id));
    if (!board::start_audio()) fail(BAD_AUDIO);
    HAL_Delay(CODEC_START_MS);
    pins::RELAY_EN.write(true);
    for (;;) __WFI(); // the screen, knobs, footswitches and USB come here
}

extern "C" {
/// The 1 ms tick of the HAL's timeouts.
void SysTick_Handler() {
    HAL_IncTick();
}
/// Shows the crash.
[[noreturn, gnu::used]] void crashed() {
    fail(CRASHED);
}
/// Crashes end here: memory protection, bus and usage faults are not enabled on their own. Starts
/// on a fresh stack, because an overflowed stack is one of the causes.
[[gnu::naked]] void HardFault_Handler() {
    asm("ldr r0, =_estack\n msr msp, r0\n b crashed");
}

extern char _heap_start, _heap_end; // from the linker script
/// Gives the heap the rest of the AXI SRAM (the preset file code uses std::string; the audio never
/// allocates).
void* _sbrk(std::ptrdiff_t bytes) {
    static char* top = &_heap_start;
    if (bytes > &_heap_end - top) {
        errno = ENOMEM;
        return reinterpret_cast<void*>(-1);
    }
    top += bytes;
    return top - bytes;
}
}
