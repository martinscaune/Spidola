// SPDX-License-Identifier: GPL-3.0-or-later
// The 16 MB QSPI flash (W25Q128JVSIQ) as a littlefs device. Commands on one line, data on four;
// polled, never from the audio interrupt.
#include "board.h"
#include "stm32h7xx_hal.h"
#include <cstring>

namespace {
constexpr std::uint32_t PRESCALER = 4; // 200 / 4 = 50 MHz: a safe start; the chip allows 133
constexpr std::uint8_t ID[3] = {0xEF, 0x40, 0x18};                 // Winbond, W25Q-JV, 128 Mbit
constexpr std::uint32_t PAGE = 256, SECTOR = 4096, SECTORS = 4096; // bytes, bytes, count: 16 MB
constexpr std::uint32_t PROGRAM_MS = 10, ERASE_MS = 500,
                        BUS_MS = 100; // timeouts: the chip needs at most 3, 400 and < 1 ms

QSPI_HandleTypeDef qspi;

/// Sends one command, with an address if `address` is not NONE; data, if any, follows on `lines`.
constexpr std::uint32_t NONE = ~0u;
bool command(std::uint8_t code, std::uint32_t address = NONE, std::uint32_t bytes = 0,
             std::uint32_t lines = QSPI_DATA_NONE, std::uint32_t dummy = 0) {
    QSPI_CommandTypeDef c{};
    c.Instruction = code;
    c.InstructionMode = QSPI_INSTRUCTION_1_LINE;
    c.Address = address;
    c.AddressSize = QSPI_ADDRESS_24_BITS;
    c.AddressMode = address == NONE ? QSPI_ADDRESS_NONE : QSPI_ADDRESS_1_LINE;
    c.DataMode = lines;
    c.NbData = bytes;
    c.DummyCycles = dummy;
    return HAL_QSPI_Command(&qspi, &c, BUS_MS) == HAL_OK;
}

/// Waits until the chip has finished writing or erasing (status register 1, bit 0 clears).
bool wait_ready(std::uint32_t ms) {
    const std::uint32_t start = HAL_GetTick();
    std::uint8_t status = 1;
    while (status & 1) {
        if (HAL_GetTick() - start > ms) return false;
        if (!command(0x05, NONE, 1, QSPI_DATA_1_LINE) ||
            HAL_QSPI_Receive(&qspi, &status, BUS_MS) != HAL_OK)
            return false;
    }
    return true;
}

/// littlefs: reads `n` bytes (6Bh: fast read, quad output, 8 dummy clocks).
int read(const lfs_config*, lfs_block_t block, lfs_off_t off, void* dst, lfs_size_t n) {
    const bool ok = command(0x6B, block * SECTOR + off, n, QSPI_DATA_4_LINES, 8) &&
                    HAL_QSPI_Receive(&qspi, static_cast<std::uint8_t*>(dst), BUS_MS) == HAL_OK;
    return ok ? LFS_ERR_OK : LFS_ERR_IO;
}

/// littlefs: writes one page (06h: write enable, 32h: quad page program).
int program(const lfs_config*, lfs_block_t block, lfs_off_t off, const void* src, lfs_size_t n) {
    auto* const data = static_cast<std::uint8_t*>(const_cast<void*>(src)); // the HAL only reads it
    const bool ok = command(0x06) && command(0x32, block * SECTOR + off, n, QSPI_DATA_4_LINES) &&
                    HAL_QSPI_Transmit(&qspi, data, BUS_MS) == HAL_OK && wait_ready(PROGRAM_MS);
    return ok ? LFS_ERR_OK : LFS_ERR_IO;
}

/// littlefs: erases one sector (20h).
int erase(const lfs_config*, lfs_block_t block) {
    return command(0x06) && command(0x20, block * SECTOR) && wait_ready(ERASE_MS) ? LFS_ERR_OK
                                                                                  : LFS_ERR_IO;
}

/// Puts the peripheral's internal timing in order; needed after every reset (ES0392 2.7.4).
void wake_quadspi() {
    __disable_irq(); // the last write must follow the first CCR write within 127 QSPI clocks (635
                     // ns)
    QUADSPI->CR = 0;
    while (QUADSPI->SR & QUADSPI_SR_BUSY) {
    }
    QUADSPI->CR = 0xFF000001;  // slowest clock, on
    QUADSPI->CCR = 0x20000000; // free-running clock
    QUADSPI->CCR = 0x20000000;
    QUADSPI->CR = 0;
    while (QUADSPI->SR & QUADSPI_SR_BUSY) {
    }
    __enable_irq();
}
} // namespace

/// Starts the QSPI, resets the chip and checks its ID.
bool board::init_flash() noexcept {
    __HAL_RCC_QSPI_CLK_ENABLE();
    wake_quadspi();
    qspi.Instance = QUADSPI;
    qspi.Init.ClockPrescaler = PRESCALER - 1;
    qspi.Init.FifoThreshold = 4;
    qspi.Init.SampleShifting =
        QSPI_SAMPLE_SHIFTING_HALFCYCLE; // the chip's data arrive up to 6 ns after the clock edge
    qspi.Init.FlashSize = 23;           // 2^(23 + 1) bytes
    qspi.Init.ChipSelectHighTime = QSPI_CS_HIGH_TIME_3_CYCLE; // 60 ns; the chip needs 50
    qspi.Init.ClockMode = QSPI_CLOCK_MODE_0;
    qspi.Init.FlashID = QSPI_FLASH_ID_1;
    qspi.Init.DualFlash = QSPI_DUALFLASH_DISABLE;
    if (HAL_QSPI_Init(&qspi) != HAL_OK) return false;
    if (!command(0x66) || !command(0x99))
        return false; // reset: the MCU may have restarted in the middle of a write
    HAL_Delay(1);     // the chip needs 30 µs
    std::uint8_t id[3] = {};
    return command(0x9F, NONE, sizeof id, QSPI_DATA_1_LINE) &&
           HAL_QSPI_Receive(&qspi, id, BUS_MS) == HAL_OK && std::memcmp(id, ID, sizeof id) == 0;
}

/// The flash as littlefs sees it.
lfs_config board::flash_config() noexcept {
    lfs_config c{};
    c.read = read;
    c.prog = program;
    c.erase = erase;
    c.sync = [](const lfs_config*) {
        return int(LFS_ERR_OK);
    }; // every write is already on the chip
    c.read_size = 1;
    c.prog_size = PAGE;
    c.block_size = SECTOR;
    c.block_count = SECTORS;
    return c;
}
