// SPDX-License-Identifier: GPL-3.0-or-later
// The chain engine.
#include "core/engine.h"
#include "core/dsp.h"
#include "core/fx_loop.h"

namespace spidola {

namespace {
constexpr float FADE_STEP = 1.0f / (BYPASS_FADE_MS * 0.001f * SAMPLE_RATE); // mix change per sample
constexpr float MUTE_DB = 0.5f; // dB above the bottom of the volume range that count as mute
} // namespace

/// Splits the slot memory evenly and sets the master volume to its default.
Engine::Engine(void* mem, std::size_t bytes) noexcept {
    const std::size_t per = (bytes / MAX_SLOTS) & ~std::size_t(63);
    for (std::size_t i = 0; i < MAX_SLOTS; ++i)
        slots_[i].mem = Arena(static_cast<std::byte*>(mem) + i * per, per);
    volume_.init(VOLUME);
    tempo_.init(TEMPO);
}

/// Destroys every loaded block.
Engine::~Engine() {
    for (std::size_t i = 0; i < MAX_SLOTS; ++i) clear_slot(i);
}

/// Builds the block in the slot's storage and gives it the slot's memory.
bool Engine::set_slot(std::size_t slot, const Entry& e) noexcept {
    clear_slot(slot);
    if (e.loop)
        for (const Slot& s : slots_)
            if (s.fx != nullptr && s.loop) return false;
    Slot& s = slots_[slot];
    s.fx = e.create(s.storage);
    if (!s.fx->prepare(s.mem)) {
        clear_slot(slot);
        return false;
    }
    s.fx->snap();
    s.loop = e.loop;
    s.mix = s.bypass.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
    return true;
}

/// Destroys the block in the slot and frees its memory.
void Engine::clear_slot(std::size_t slot) noexcept {
    Slot& s = slots_[slot];
    for (Automation& a : auto_[slot]) a.off();
    if (s.fx != nullptr) s.fx->~Effect();
    s.fx = nullptr;
    s.loop = false;
    s.mem.reset();
}

/// Jumps the volume, every block and every bypass to its targets, with no ramps.
void Engine::snap() noexcept {
    volume_.snap();
    gain_ = volume_.value() < VOLUME.min + MUTE_DB ? 0.0f : db_to_gain(volume_.value());
    for (Slot& s : slots_) {
        if (s.fx != nullptr) s.fx->snap();
        s.mix = s.bypass.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
    }
}

/// Advances the beat clock and applies automation, runs every engaged block in order, crossfades bypass changes, then applies the master volume.
void Engine::process(const float* in, float* out, const float* loop_ret, float* loop_send, float* side) noexcept {
    float* buf = out;
    if (in != out)
        for (std::size_t i = 0; i < BLOCK; ++i) buf[i] = in[i];
    if (loop_send != nullptr)
        for (std::size_t i = 0; i < BLOCK; ++i) loop_send[i] = 0.0f;
    if (side != nullptr)
        for (std::size_t i = 0; i < BLOCK; ++i) side[i] = 0.0f;

    const float bpm = tempo_.get();
    beats_ += double(bpm) / 60.0 * double(BLOCK) / double(SAMPLE_RATE);
    for (std::size_t k = 0; k < MAX_SLOTS; ++k) { // automation sets the knobs' targets, before the blocks latch them
        Effect* fx = slots_[k].fx;
        if (fx == nullptr) continue;
        for (std::size_t p = 0; p < fx->info().num_params; ++p)
            if (auto_[k][p].mode.load(std::memory_order_acquire) != Automation::OFF)
                fx->param(p).set(automate(auto_[k][p], fx->info().params[p], beats_, bpm));
    }

    for (Slot& s : slots_) {
        if (s.fx == nullptr) continue;
        const float target = s.bypass.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
        if (s.mix == 0.0f && target == 0.0f) continue; // fully bypassed: costs no CPU
        if (s.loop) static_cast<FxLoop*>(s.fx)->connect(loop_ret, loop_send);
        s.fx->latch();
        if (s.mix == 1.0f && target == 1.0f) {
            s.fx->set_side(side);
            s.fx->process(buf);
            continue;
        }
        for (std::size_t i = 0; i < BLOCK; ++i) dry_[i] = buf[i], side_tmp_[i] = 0.0f;
        s.fx->set_side(side != nullptr ? side_tmp_ : nullptr); // its side signal fades with it
        s.fx->process(buf);
        for (std::size_t i = 0; i < BLOCK; ++i) {
            s.mix = target > s.mix ? (s.mix + FADE_STEP < 1.0f ? s.mix + FADE_STEP : 1.0f)
                                   : (s.mix - FADE_STEP > 0.0f ? s.mix - FADE_STEP : 0.0f);
            buf[i] = dry_[i] + s.mix * (buf[i] - dry_[i]);
            if (side != nullptr) side[i] += s.mix * side_tmp_[i];
        }
    }

    volume_.latch();
    const float db = volume_.next_block();
    const float to = db < VOLUME.min + MUTE_DB ? 0.0f : db_to_gain(db);
    gain_ramp(buf, BLOCK, gain_, to);
    if (side != nullptr) gain_ramp(side, BLOCK, gain_, to);
    gain_ = to;
}

} // namespace spidola
