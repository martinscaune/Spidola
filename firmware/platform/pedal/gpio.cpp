// SPDX-License-Identifier: GPL-3.0-or-later
// Pin setup from the generated table.
#include "pins.h"

/// Sets up every pin of pins::ALL.
void init_pins() noexcept {
    RCC->AHB4ENR |= 0xFFu; // ports A to H
    (void)RCC->AHB4ENR;    // wait until the clocks run
    for (const Pin& p : pins::ALL) {
        if (p.mode == GPIO_MODE_OUTPUT_PP) p.write(p.high); // before the pin turns into an output
        GPIO_InitTypeDef init{1u << p.number, p.mode, p.pull, p.speed, p.af};
        HAL_GPIO_Init(p.regs(), &init);
    }
}
