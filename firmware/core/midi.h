// SPDX-License-Identifier: GPL-3.0-or-later
// MIDI in: program changes, control changes, start/stop and the tempo of a MIDI clock, from raw messages.
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace spidola {

constexpr std::size_t MIDI_QUEUE = 64;      // events waiting for the window: far more than one frame brings
constexpr int MIDI_CLOCK_TICKS = 24;        // clock ticks per quarter note (the MIDI standard)
constexpr double MIDI_CLOCK_LOST_S = 0.5;   // s: without a tick for this long, the clock counts as stopped
constexpr float MIDI_BPM_MIN = 20.0f, MIDI_BPM_MAX = 300.0f; // BPM: tempos outside are ignored as glitches

/// One message the program acts on.
struct MidiEvent {
    enum Kind : std::uint8_t { PROGRAM, CONTROL, START, STOP };
    Kind kind;
    std::uint8_t number, value; // program or controller number, and the controller's value (0–127)
};

/// Parses messages from one thread (the MIDI driver's) and hands events to one other (the window's) without locks.
class MidiIn {
public:
    /// Listens to channel 1–16, or to all with 0 (any thread).
    void set_channel(int ch) noexcept { channel_.store(ch, std::memory_order_relaxed); }
    int channel() const noexcept { return channel_.load(std::memory_order_relaxed); }

    /// One complete message that arrived at `t` seconds (the driver's thread).
    void feed(const std::uint8_t* m, std::size_t n, double t) noexcept {
        if (n == 0) return;
        const std::uint8_t st = m[0];
        if (st == 0xF8) return tick(t);
        if (st == 0xFA || st == 0xFB) return push({MidiEvent::START, 0, 0});
        if (st == 0xFC) return push({MidiEvent::STOP, 0, 0});
        const int ch = channel();
        if (st < 0x80 || st >= 0xF0 || (ch != 0 && (st & 0x0F) != ch - 1)) return;
        if ((st & 0xF0) == 0xC0 && n >= 2) push({MidiEvent::PROGRAM, std::uint8_t(m[1] & 0x7F), 0});
        if ((st & 0xF0) == 0xB0 && n >= 3) push({MidiEvent::CONTROL, std::uint8_t(m[1] & 0x7F), std::uint8_t(m[2] & 0x7F)});
    }
    /// Takes the next event; false when there is none (the window's thread).
    bool pop(MidiEvent& e) noexcept {
        const std::size_t r = read_.load(std::memory_order_relaxed);
        if (r == write_.load(std::memory_order_acquire)) return false;
        e = queue_[r % MIDI_QUEUE];
        read_.store(r + 1, std::memory_order_release);
        return true;
    }
    /// The clock's tempo in BPM, averaged over the last quarter note; 0 if no clock ran at `now` seconds.
    float tempo(double now) const noexcept {
        return now - double(last_tick_.load(std::memory_order_relaxed)) < MIDI_CLOCK_LOST_S ? bpm_.load(std::memory_order_relaxed) : 0.0f;
    }

private:
    void push(MidiEvent e) noexcept {
        const std::size_t w = write_.load(std::memory_order_relaxed);
        if (w - read_.load(std::memory_order_acquire) == MIDI_QUEUE) return; // full: the window is not reading
        queue_[w % MIDI_QUEUE] = e;
        write_.store(w + 1, std::memory_order_release);
    }
    /// Remembers the last 25 ticks; their span is one quarter note.
    void tick(double t) noexcept {
        if (t - ticks_[std::size_t(count_ % (MIDI_CLOCK_TICKS + 1))] > MIDI_CLOCK_LOST_S) count_ = 0; // a pause: start counting again
        ticks_[std::size_t(++count_ % (MIDI_CLOCK_TICKS + 1))] = t;
        last_tick_.store(float(t), std::memory_order_relaxed);
        if (count_ <= MIDI_CLOCK_TICKS) return;
        const double span = t - ticks_[std::size_t((count_ - MIDI_CLOCK_TICKS) % (MIDI_CLOCK_TICKS + 1))];
        const float bpm = span > 0.0 ? float(60.0 / span) : 0.0f;
        if (bpm >= MIDI_BPM_MIN && bpm <= MIDI_BPM_MAX) bpm_.store(bpm, std::memory_order_relaxed);
    }

    std::atomic<int> channel_{0};
    std::array<MidiEvent, MIDI_QUEUE> queue_{};
    std::atomic<std::size_t> write_{0}, read_{0};
    std::array<double, MIDI_CLOCK_TICKS + 1> ticks_{};
    long count_ = 0;
    std::atomic<float> last_tick_{-1e9f}; // s: float, so it stays lock-free on the pedal's 32-bit core
    std::atomic<float> bpm_{0.0f};
};

} // namespace spidola
