// SPDX-License-Identifier: GPL-3.0-or-later
// One MCU pin and what the firmware does with it; pins.h (generated from pinmap.csv) lists them
// all.
#pragma once
#include "stm32h7xx_hal.h"
#include <cstdint>

/// A pin and its setup, in the HAL's constants.
struct Pin {
    char port;           // 'A' to 'H'
    std::uint8_t number; // 0 to 15
    std::uint32_t mode, pull, speed;
    std::uint8_t af; // alternate function number
    bool high;       // an output's level at startup

    /// The port's registers.
    GPIO_TypeDef* regs() const noexcept {
        return reinterpret_cast<GPIO_TypeDef*>(GPIOA_BASE + std::uint32_t(port - 'A') *
                                                                (GPIOB_BASE - GPIOA_BASE));
    }
    /// Drives an output pin.
    void write(bool level) const noexcept { regs()->BSRR = 1u << (level ? number : number + 16); }
    /// Reads the pin's level.
    bool read() const noexcept { return (regs()->IDR >> number & 1u) != 0; }
};

/// Sets up every pin of pins::ALL, outputs at their safe level (relay in bypass, backlight and LEDs
/// off).
void init_pins() noexcept;
