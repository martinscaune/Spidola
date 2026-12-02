// SPDX-License-Identifier: GPL-3.0-or-later
// PC simulator: runs a WAV file through a chain of effects, block by block as the pedal does.
#include "core/config.h"
#include "core/engine.h"
#include "core/registry.h"
#include "platform/host/host.h"
#include "sim/chain_args.h"
#include "sim/wav.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

using namespace spidola;

namespace {

constexpr double BLOCK_US = 1e6 * double(BLOCK) / double(SAMPLE_RATE); // µs of real time per block

/// Prints how to call the simulator and the blocks it knows.
void usage() {
    std::printf("usage: spidola-sim IN.wav OUT.wav [volume=DB] [BLOCK [param=value ...]] ...\n"
                "example: spidola-sim guitar.wav out.wav screamer drive=70 analog_delay delay=300\n\nblocks:\n");
    sim::list_blocks();
}

} // namespace

/// Reads the input, builds the chain from the arguments, processes and writes the output.
int main(int argc, char** argv) {
    if (argc < 3) {
        usage();
        return 2;
    }
    sim::Audio audio;
    if (std::string err = sim::read_wav(argv[1], audio); !err.empty()) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    if (audio.rate != int(SAMPLE_RATE)) {
        std::fprintf(stderr, "%s is %d Hz; the pedal runs at %d Hz. Convert it first, e.g. "
                             "sox in.wav -r 48000 out.wav\n", argv[1], audio.rate, int(SAMPLE_RATE));
        return 1;
    }

    const std::size_t mem_bytes = MAX_SLOTS * SLOT_MEM;
    std::unique_ptr<std::byte[]> mem(new std::byte[mem_bytes]);
    auto engine = std::make_unique<Engine>(mem.get(), mem_bytes);
    if (std::string err = sim::build_chain(*engine, argc, argv, 3); !err.empty()) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 2;
    }

    host::flush_denormals();
    const std::size_t n = audio.samples.size();
    audio.samples.resize((n + BLOCK - 1) / BLOCK * BLOCK, 0.0f);
    double total_us = 0.0, worst_us = 0.0;
    float peak = 0.0f;
    for (std::size_t i = 0; i < audio.samples.size(); i += BLOCK) {
        float* b = &audio.samples[i];
        const auto t0 = std::chrono::steady_clock::now();
        engine->process(b, b, nullptr, nullptr);
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        total_us += us;
        worst_us = us > worst_us ? us : worst_us;
        for (std::size_t k = 0; k < BLOCK; ++k) peak = std::fabs(b[k]) > peak ? std::fabs(b[k]) : peak;
    }
    audio.samples.resize(n);
    if (std::string err = sim::write_wav(argv[2], audio); !err.empty()) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const double blocks = double(audio.samples.size() + BLOCK - 1) / double(BLOCK);
    std::printf("%s: %.2f s, peak %.1f dBFS\n", argv[2], double(n) / double(SAMPLE_RATE),
                20.0 * std::log10(double(peak) + 1e-12));
    std::printf("CPU on this PC (not the pedal): %.2f µs per block on average (%.2f %% of %.0f µs), worst %.2f µs\n",
                total_us / blocks, 100.0 * total_us / blocks / BLOCK_US, BLOCK_US, worst_us);
    return 0;
}
