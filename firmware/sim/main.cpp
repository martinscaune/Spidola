// SPDX-License-Identifier: GPL-3.0-or-later
// PC simulator: runs a WAV file through a chain of effects, block by block as the pedal does.
#include "core/amp.h"
#include "core/config.h"
#include "core/engine.h"
#include "core/registry.h"
#include "core/tube_amp.h"
#include "platform/host/host.h"
#include "sim/chain_args.h"
#include "sim/nam_file.h"
#include "sim/wav.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

using namespace spidola;

namespace {

constexpr double BLOCK_US = 1e6 * double(BLOCK) / double(SAMPLE_RATE); // µs of real time per block

/// Prints how to call the simulator and the blocks it knows.
void usage() {
    std::printf("usage: spidola-sim [--amp MODEL.nam|modelled] [--amp-input DB] [--cab builtin|IR.wav] IN.wav OUT.wav [volume=DB] [BLOCK [param=value ...]] ...\n"
                "  --amp, --cab: the lab's amp (a neural model or the modelled amp) and cabinet after the chain\n"
                "example: spidola-sim guitar.wav out.wav screamer drive=70 analog_delay delay=300\n\nblocks:\n");
    sim::list_blocks();
}

} // namespace

/// Reads the input, builds the chain from the arguments, processes and writes the output.
int main(int argc, char** argv) {
    std::string amp_arg, cab_arg;
    float amp_input = 0.0f;
    int first = 1;
    for (; first + 1 < argc && std::strncmp(argv[first], "--", 2) == 0; first += 2) {
        if (std::strcmp(argv[first], "--amp") == 0) amp_arg = argv[first + 1];
        else if (std::strcmp(argv[first], "--amp-input") == 0) amp_input = std::strtof(argv[first + 1], nullptr);
        else if (std::strcmp(argv[first], "--cab") == 0) cab_arg = argv[first + 1];
        else break;
    }
    if (argc - first < 2) {
        usage();
        return 2;
    }
    argv += first - 1, argc -= first - 1; // the rest reads as without options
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

    // The lab's amp and cabinet after the chain, when asked for.
    std::unique_ptr<float[]> amp_mem;
    std::unique_ptr<Amp> neural;
    sim::NamFile model;
    TubeAmp tube;
    Cabinet cab;
    std::vector<float> ir;
    CabIr cab_ir{nullptr, 0};
    if (amp_arg == "modelled") {
        tube.set_on(true);
        tube.input().set(amp_input);
        tube.input().snap();
    } else if (!amp_arg.empty()) {
        if (std::string err = sim::read_nam(amp_arg, model); !err.empty()) {
            std::fprintf(stderr, "%s: %s\n", amp_arg.c_str(), err.c_str());
            return 1;
        }
        amp_mem.reset(new float[AMP_MEM_FLOATS]());
        neural = std::make_unique<Amp>(amp_mem.get(), AMP_MEM_FLOATS);
        neural->use_model(&model.model);
        neural->input().set(amp_input);
        neural->input().snap();
    }
    if (!cab_arg.empty()) {
        if (cab_arg != "builtin") {
            if (std::string err = sim::read_ir(cab_arg, CAB_IR_MAX, ir); !err.empty()) {
                std::fprintf(stderr, "%s\n", err.c_str());
                return 1;
            }
            cab_ir = {ir.data(), ir.size()};
            cab.use_ir(&cab_ir);
        }
        cab.set_on(true);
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
        if (neural) neural->process(b);
        tube.process(b);
        cab.process(b);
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
