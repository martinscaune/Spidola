// SPDX-License-Identifier: GPL-3.0-or-later
// Audio in and out: SAI1 as I2S master for the TAC5242 (48 kHz, 32-bit slots; left = guitar and
// main out, right = FX loop). The DMA circles over two blocks; each finished input block is
// processed into the output block just played, so in to out takes two blocks (1.33 ms) plus the
// codec's filters.
#include "board.h"
#include "core/config.h"
#include "stm32h7xx_hal.h"
#include <algorithm>
#include <cstring>

using spidola::BLOCK;

namespace {
constexpr std::uint32_t BCLK_DIVIDER = 16;  // 49.152 MHz / 16 = 3.072 MHz = 64 × 48 kHz
constexpr std::uint32_t AUDIO_PRIORITY = 1; // above everything but a future hard-real-time need
constexpr float FULL_SCALE = 2147483648.0f; // 2^31: the 24-bit sample sits at the top of the slot
constexpr float MAX_OUT = 1.0f - 0x1p-24f;  // the largest float that still fits after scaling

[[gnu::section(".bss.dma")]] std::int32_t rx[2][BLOCK][2],
    tx[2][BLOCK][2]; // [half][frame][channel]
SAI_HandleTypeDef sai_tx, sai_rx;
DMA_HandleTypeDef dma_tx, dma_rx;

/// Runs one block: unpacks input half `h`, processes it and packs the output.
void run(std::size_t h) noexcept {
    float in[BLOCK], ret[BLOCK], out[BLOCK], send[BLOCK];
    for (std::size_t i = 0; i < BLOCK; ++i) {
        in[i] = float(rx[h][i][0]) / FULL_SCALE;
        ret[i] = float(rx[h][i][1]) / FULL_SCALE;
    }
    board::audio_block(in, out, ret, send);
    for (std::size_t i = 0; i < BLOCK; ++i) {
        tx[h][i][0] = std::int32_t(std::clamp(out[i], -1.0f, MAX_OUT) * FULL_SCALE);
        tx[h][i][1] = std::int32_t(std::clamp(send[i], -1.0f, MAX_OUT) * FULL_SCALE);
    }
}

/// Sets up one SAI block and its circular DMA stream.
bool init_block(SAI_HandleTypeDef& sai, SAI_Block_TypeDef* block, DMA_HandleTypeDef& dma,
                DMA_Stream_TypeDef* stream, bool out) noexcept {
    dma.Instance = stream;
    dma.Init.Request = out ? DMA_REQUEST_SAI1_A : DMA_REQUEST_SAI1_B;
    dma.Init.Direction = out ? DMA_MEMORY_TO_PERIPH : DMA_PERIPH_TO_MEMORY;
    dma.Init.PeriphInc = DMA_PINC_DISABLE;
    dma.Init.MemInc = DMA_MINC_ENABLE;
    dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    dma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
    dma.Init.Mode = DMA_CIRCULAR;
    dma.Init.Priority = DMA_PRIORITY_VERY_HIGH;
    dma.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&dma) != HAL_OK) return false;

    sai.Instance = block;
    sai.Init.AudioMode =
        out ? SAI_MODEMASTER_TX
            : SAI_MODESLAVE_RX; // the input shares the output's clocks inside the chip
    sai.Init.Synchro = out ? SAI_ASYNCHRONOUS : SAI_SYNCHRONOUS;
    sai.Init.OutputDrive = SAI_OUTPUTDRIVE_ENABLE;
    sai.Init.NoDivider =
        SAI_MASTERDIVIDER_DISABLE; // BCLK = clock / Mckdiv; the codec needs no master clock
    sai.Init.FIFOThreshold = SAI_FIFOTHRESHOLD_HF;
    sai.Init.AudioFrequency = SAI_AUDIO_FREQUENCY_MCKDIV;
    sai.Init.Mckdiv = BCLK_DIVIDER;
    if (HAL_SAI_InitProtocol(&sai, SAI_I2S_STANDARD, SAI_PROTOCOL_DATASIZE_32BIT, 2) != HAL_OK)
        return false;
    if (out)
        __HAL_LINKDMA(&sai, hdmatx, dma);
    else
        __HAL_LINKDMA(&sai, hdmarx, dma);
    return true;
}
} // namespace

/// Starts the input first: it waits for the clocks that the output then starts.
bool board::start_audio() noexcept {
    __HAL_RCC_SAI1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();
    std::memset(tx, 0, sizeof tx); // this memory is not cleared at startup
    if (!init_block(sai_tx, SAI1_Block_A, dma_tx, DMA1_Stream0, true) ||
        !init_block(sai_rx, SAI1_Block_B, dma_rx, DMA1_Stream1, false))
        return false;
    HAL_NVIC_SetPriority(DMA1_Stream1_IRQn, AUDIO_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream1_IRQn);
    HAL_NVIC_SetPriority(DMA1_Stream0_IRQn, AUDIO_PRIORITY, 0); // the output's, for its errors only
    HAL_NVIC_EnableIRQ(DMA1_Stream0_IRQn);
    constexpr std::uint16_t WORDS = 2 * BLOCK * 2;
    return HAL_SAI_Receive_DMA(&sai_rx, reinterpret_cast<std::uint8_t*>(rx), WORDS) == HAL_OK &&
           HAL_SAI_Transmit_DMA(&sai_tx, reinterpret_cast<std::uint8_t*>(tx), WORDS) == HAL_OK;
}

extern "C" {
/// Input DMA: a block is ready.
void DMA1_Stream1_IRQHandler() {
    HAL_DMA_IRQHandler(&dma_rx);
}
/// Output DMA: only its errors matter.
void DMA1_Stream0_IRQHandler() {
    HAL_DMA_IRQHandler(&dma_tx);
}
/// A DMA error has stopped the audio.
void HAL_SAI_ErrorCallback(SAI_HandleTypeDef*) {
    board::audio_failed();
}
/// The first half of the input buffer is full.
void HAL_SAI_RxHalfCpltCallback(SAI_HandleTypeDef*) {
    run(0);
}
/// The second half is full.
void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef*) {
    run(1);
}
}
