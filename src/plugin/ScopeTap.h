#pragma once
// Lock-free single-writer ring the audio thread fills with the final (mono-summed) output so the UI can draw a
// waveform. The writer stores samples then publishes the head; the reader copies the most recent `n` samples.
// A reader that overlaps a write sees a torn frame, which is harmless for a display.
#include <array>
#include <atomic>
#include <algorithm>

namespace additive {

class ScopeTap
{
public:
    static constexpr int kSize = 16384;   // power of two
    void push(const float* L, const float* R, int n) noexcept
    {
        int h = head_.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            buf_[size_t(h)] = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
            h = (h + 1) & (kSize - 1);
        }
        head_.store(h, std::memory_order_release);
    }
    // Copies the latest n (<= kSize) samples, oldest first. Any thread.
    void snapshot(float* dst, int n) const noexcept
    {
        n = std::min(n, kSize);
        const int h = head_.load(std::memory_order_acquire);
        int start = (h - n) & (kSize - 1);
        for (int i = 0; i < n; ++i) { dst[i] = buf_[size_t(start)]; start = (start + 1) & (kSize - 1); }
    }
    void clear() noexcept { buf_.fill(0.0f); head_.store(0, std::memory_order_release); }
private:
    std::array<float, kSize> buf_{};
    std::atomic<int> head_{ 0 };
};

} // namespace additive
