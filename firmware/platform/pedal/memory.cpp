// SPDX-License-Identifier: GPL-3.0-or-later
// Memory protection, caches and the SDRAM (IS42S16320F-7TL: 64 MB, 16 bits wide, at 100 MHz).
#include "board.h"
#include "stm32h7xx_hal.h"

namespace {
constexpr std::uint32_t SDRAM_BASE = 0xC0000000, SDRAM_BYTES = 64u << 20;
constexpr std::uint32_t DMA_BASE = D2_AHBSRAM_BASE; // the linker script's DMA region, 32 KB
// SDRAM timing in 10 ns clocks, at least the datasheet's -7 column.
constexpr FMC_SDRAM_TimingTypeDef TIMING = {
    2, // tMRD 14 ns: mode register to the next command
    7, // tXSR 67 ns: leaving self-refresh
    5, // tRAS 37 ns needs 4; a row stays open at least this long
    6, // tRC 60 ns: between two refreshes or row openings
    2, // tDPL 14 ns: last write to closing the row; must stay <= tRCD and tXSR (ES0392 2.6.6)
    2, // tRP 15 ns: closing a row
    3, // tRCD 15 ns needs 2; 3 keeps a margin over the write recovery (ES0392 2.6.6)
};
constexpr std::uint32_t REFRESH =
    64000 * 100 / 8192 - 20;          // clocks: 8192 rows in 64 ms, minus the RM0433 margin of 20
constexpr std::uint32_t MODE = 0x230; // mode register: CAS latency 3, single writes, burst length 1
                                      // (the controller's own bursts)
constexpr std::uint32_t TIMEOUT = 10; // ms: far above any SDRAM command

/// Sets one memory protection region; `srd` switches off eighths of it.
void region(std::uint8_t number, std::uint32_t base, std::uint8_t size, std::uint8_t access,
            std::uint8_t tex, bool cached, std::uint8_t srd = 0) {
    MPU_Region_InitTypeDef r{};
    r.Enable = MPU_REGION_ENABLE;
    r.Number = number;
    r.BaseAddress = base;
    r.Size = size;
    r.SubRegionDisable = srd;
    r.TypeExtField = tex;
    r.AccessPermission = access;
    r.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    r.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    r.IsCacheable = cached ? MPU_ACCESS_CACHEABLE : MPU_ACCESS_NOT_CACHEABLE;
    r.IsBufferable = cached ? MPU_ACCESS_BUFFERABLE : MPU_ACCESS_NOT_BUFFERABLE;
    HAL_MPU_ConfigRegion(&r);
}

/// Sends one command to the SDRAM; false if the controller stays busy.
bool command(SDRAM_HandleTypeDef& ram, std::uint32_t mode, std::uint32_t refreshes = 1,
             std::uint32_t reg = 0) {
    FMC_SDRAM_CommandTypeDef c{mode, FMC_SDRAM_CMD_TARGET_BANK1, refreshes, reg};
    return HAL_SDRAM_SendCommand(&ram, &c, TIMEOUT) == HAL_OK;
}

/// Starts the SDRAM in the order its datasheet asks for.
bool init_sdram() {
    __HAL_RCC_FMC_CLK_ENABLE();
    SDRAM_HandleTypeDef ram{};
    ram.Instance = FMC_SDRAM_DEVICE;
    ram.Init.SDBank = FMC_SDRAM_BANK1;
    ram.Init.ColumnBitsNumber = FMC_SDRAM_COLUMN_BITS_NUM_10;
    ram.Init.RowBitsNumber = FMC_SDRAM_ROW_BITS_NUM_13;
    ram.Init.MemoryDataWidth = FMC_SDRAM_MEM_BUS_WIDTH_16;
    ram.Init.InternalBankNumber = FMC_SDRAM_INTERN_BANKS_NUM_4;
    ram.Init.CASLatency = FMC_SDRAM_CAS_LATENCY_3; // the -7 part allows 2 up to 133 MHz;
                                                   // 3 also suits slower parts
    ram.Init.WriteProtection = FMC_SDRAM_WRITE_PROTECTION_DISABLE;
    ram.Init.SDClockPeriod = FMC_SDRAM_CLOCK_PERIOD_2; // 200 / 2 = 100 MHz
    ram.Init.ReadBurst = FMC_SDRAM_RBURST_ENABLE;
    ram.Init.ReadPipeDelay = FMC_SDRAM_RPIPE_DELAY_0; // raise if test_sdram() fails on a board
    FMC_SDRAM_TimingTypeDef timing = TIMING;
    if (HAL_SDRAM_Init(&ram, &timing) != HAL_OK) return false;
    if (!command(ram, FMC_SDRAM_CMD_CLK_ENABLE)) return false;
    HAL_Delay(1); // the chip needs 100 µs of clock first
    return command(ram, FMC_SDRAM_CMD_PALL) && command(ram, FMC_SDRAM_CMD_AUTOREFRESH_MODE, 8) &&
           command(ram, FMC_SDRAM_CMD_LOAD_MODE, 1, MODE) &&
           HAL_SDRAM_ProgramRefreshRate(&ram, REFRESH) == HAL_OK;
}
} // namespace

/// Sets the memory protection, starts the SDRAM and the caches.
bool board::init_memory() noexcept {
    __HAL_RCC_D2SRAM1_CLK_ENABLE();
    HAL_MPU_Disable();
    // The CPU reads ahead on its own; keep it out of the external memory space
    // (0x60000000-0xDFFFFFFF) ...
    region(0, 0, MPU_REGION_SIZE_4GB, MPU_REGION_NO_ACCESS, MPU_TEX_LEVEL0, false, 0x87);
    // ... except the SDRAM, cached with write-back; and leave the DMA's buffers uncached.
    region(1, SDRAM_BASE, MPU_REGION_SIZE_64MB, MPU_REGION_FULL_ACCESS, MPU_TEX_LEVEL1, true);
    region(2, DMA_BASE, MPU_REGION_SIZE_32KB, MPU_REGION_FULL_ACCESS, MPU_TEX_LEVEL1, false);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
    if (!init_sdram()) return false;
    SCB_EnableICache();
    SCB_EnableDCache();
    return true;
}

/// Writes single bytes past the cache (the byte mask lines), then fills the SDRAM with each word's
/// own address and its inverse and reads both back; ends with zeros.
bool board::test_sdram() noexcept {
    auto* const ram = reinterpret_cast<volatile std::uint32_t*>(SDRAM_BASE);
    constexpr std::uint32_t WORDS = SDRAM_BYTES / 4;
    SCB_DisableDCache(); // cached writes are whole lines and never use the byte masks
    bool bytes_ok = true;
    for (std::uint32_t i = 0; i < 4; ++i) {
        ram[0] = 0x12345678;
        __DSB(); // keeps the two writes apart
        reinterpret_cast<volatile std::uint8_t*>(SDRAM_BASE)[i] = 0xA5;
        __DSB();
        bytes_ok &= ram[0] == ((0x12345678 & ~(0xFFu << 8 * i)) | 0xA5u << 8 * i);
    }
    SCB_EnableDCache();
    if (!bytes_ok) return false;
    for (std::uint32_t flip = 0, pass = 0; pass < 2; flip = ~0u, ++pass) {
        for (std::uint32_t i = 0; i < WORDS; ++i) ram[i] = i ^ flip;
        for (std::uint32_t i = 0; i < WORDS; ++i)
            if (ram[i] != (i ^ flip)) return false;
    }
    for (std::uint32_t i = 0; i < WORDS; ++i) ram[i] = 0;
    return true;
}
