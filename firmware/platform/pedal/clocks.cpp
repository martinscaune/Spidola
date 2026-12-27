// SPDX-License-Identifier: GPL-3.0-or-later
// Clock tree, from the 16 MHz crystal. PLL1 and PLL2 see 16 / 3 = 5.333 MHz, PLL3 16 / 2 = 8 MHz;
// all use the wide VCO (192-960 MHz).
#include "board.h"
#include "stm32h7xx_hal.h"

namespace {
constexpr std::uint32_t PLL_M = 3;
// PLL1: 5.333 × 180 = 960 MHz; / 2 = 480 MHz CPU (the chip's maximum), / 20 = 48 MHz for USB and
// SPI1.
constexpr std::uint32_t CPU_N = 180, CPU_P = 2, CPU_Q = 20;
// PLL2: 5.333 × 75 = 400 MHz; / 2 = 200 MHz for the SDRAM controller (it halves it to the pins' 100
// MHz limit) and the QSPI.
constexpr std::uint32_t MEM_N = 75, MEM_R = 2;
// PLL3: 8 × (49 + 1245 / 8192) = 393.216 MHz; / 8 = 49.152 MHz = 1024 × 48 kHz, 0.5 ppm off. The
// datasheet specifies the fractional mode only from 8 MHz up (table 137).
constexpr std::uint32_t AUDIO_M = 2, AUDIO_N = 49, AUDIO_FRAC = 1245, AUDIO_P = 8;
} // namespace

/// Starts the crystal and the PLLs and moves the CPU and buses to them.
bool board::init_clocks() noexcept {
    if (HAL_GetREVID() < REV_ID_B) return false; // revisions Y and older stop at 400 MHz (ES0392)
    if (HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY) != HAL_OK) return false;
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE0) != HAL_OK)
        return false; // 480 MHz needs the highest core voltage

    if (__HAL_RCC_GET_FLAG(
            RCC_FLAG_BORRST)) { // after power-on the backup registers can be random (ES0392 2.2.32)
        HAL_PWR_EnableBkUpAccess();
        RCC->BDCR = RCC_BDCR_BDRST;
        (void)RCC->BDCR;
        RCC->BDCR = 0;
    }
    __HAL_RCC_CLEAR_RESET_FLAGS();

    RCC_OscInitTypeDef osc{};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_CSI;
    osc.HSEState = RCC_HSE_ON;
    osc.CSIState = RCC_CSI_ON; // the I/O compensation cell runs on it
    osc.CSICalibrationValue = RCC_CSICALIBRATION_DEFAULT;
    osc.PLL = {RCC_PLL_ON, RCC_PLLSOURCE_HSE,  PLL_M,           CPU_N, CPU_P, CPU_Q,
               2,          RCC_PLL1VCIRANGE_2, RCC_PLL1VCOWIDE, 0};
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) return false;

    RCC_ClkInitTypeDef bus{}; // CPU 480, AHB and AXI 240, every APB 120 MHz: each at its maximum
    bus.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_D1PCLK1 |
                    RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_D3PCLK1;
    bus.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    bus.SYSCLKDivider = RCC_SYSCLK_DIV1;
    bus.AHBCLKDivider = RCC_HCLK_DIV2;
    bus.APB3CLKDivider = RCC_APB3_DIV2;
    bus.APB1CLKDivider = RCC_APB1_DIV2;
    bus.APB2CLKDivider = RCC_APB2_DIV2;
    bus.APB4CLKDivider = RCC_APB4_DIV2;
    if (HAL_RCC_ClockConfig(&bus, FLASH_LATENCY_4) != HAL_OK)
        return false; // 4 wait states: 240 MHz at VOS0

    RCC_PeriphCLKInitTypeDef per{};
    per.PeriphClockSelection =
        RCC_PERIPHCLK_FMC | RCC_PERIPHCLK_QSPI | RCC_PERIPHCLK_SAI1 | RCC_PERIPHCLK_USB;
    per.PLL2 = {PLL_M, MEM_N, 2, 2, MEM_R, RCC_PLL2VCIRANGE_2, RCC_PLL2VCOWIDE, 0};
    per.PLL3 = {AUDIO_M, AUDIO_N, AUDIO_P, 8, 8, RCC_PLL3VCIRANGE_3, RCC_PLL3VCOWIDE, AUDIO_FRAC};
    per.FmcClockSelection = RCC_FMCCLKSOURCE_PLL2;
    per.QspiClockSelection = RCC_QSPICLKSOURCE_PLL2; // not the AHB clock (ES0392 2.7.6)
    per.Sai1ClockSelection = RCC_SAI1CLKSOURCE_PLL3;
    per.UsbClockSelection =
        RCC_USBCLKSOURCE_PLL; // the crystal: HSI48 cannot sync to USB (ES0392 2.2.3)
    if (HAL_RCCEx_PeriphCLKConfig(&per) != HAL_OK) return false;

    HAL_EnableCompensationCell(); // steady edges on the fast SDRAM and QSPI pins
    return true;
}
