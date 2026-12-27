// SPDX-License-Identifier: GPL-3.0-or-later
// Settings ST's HAL reads: the modules we use and the board's oscillators.
#pragma once
#define HAL_MODULE_ENABLED
#define HAL_CORTEX_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_MDMA_MODULE_ENABLED // the QSPI driver's types need it
#define HAL_PWR_MODULE_ENABLED
#define HAL_QSPI_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_SAI_MODULE_ENABLED
#define HAL_SDRAM_MODULE_ENABLED

#define HSE_VALUE 16000000UL            // Hz: the board's crystal
#define HSE_STARTUP_TIMEOUT 100UL       // ms: ST's default
#define CSI_VALUE 4000000UL             // Hz: fixed by the chip
#define HSI_VALUE 64000000UL            // Hz: fixed by the chip
#define LSI_VALUE 32000UL               // Hz: fixed by the chip
#define LSE_VALUE 32768UL               // Hz: not fitted
#define LSE_STARTUP_TIMEOUT 5000UL      // ms: not fitted
#define EXTERNAL_CLOCK_VALUE 12288000UL // Hz: I2S_CKIN, not used
#define VDD_VALUE 3300UL                // mV
#define TICK_INT_PRIORITY 15UL          // lowest: the 1 ms tick never delays the audio
#define USE_RTOS 0
#define USE_SPI_CRC 0U
#define assert_param(expr) ((void)0U)

#include "stm32h7xx_hal_cortex.h"
#include "stm32h7xx_hal_dma.h"
#include "stm32h7xx_hal_flash.h"
#include "stm32h7xx_hal_gpio.h"
#include "stm32h7xx_hal_mdma.h"
#include "stm32h7xx_hal_pwr.h"
#include "stm32h7xx_hal_qspi.h"
#include "stm32h7xx_hal_rcc.h"
#include "stm32h7xx_hal_sai.h"
#include "stm32h7xx_hal_sdram.h"
