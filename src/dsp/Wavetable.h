#pragma once
// Band-limited morph wavetables (SPEC §5).
//
// 256 morph frames x 2048 samples, one mip level per octave. Frames are built from
// exact Fourier coefficients of piecewise-linear waveforms (so the sine frame is a
// pure sine and nothing is sampled with aliasing), truncated per mip and inverse-FFT'd.
//
// Morph map (frame -> shape):   0 = sine, 64 = triangle, 128 = saw, 192 = square, 255 = 5% pulse.
//   0..64    sine -> triangle         crossfade
//   64..128  triangle -> saw          continuous skew of the triangle's rise fraction (0.5 -> 1.0)
//   128..192 saw -> square            crossfade
//   192..255 square -> narrow pulse   continuous duty cycle 50% -> 5% (AC-normalised to peak 1)
//
// Built once per process on first use (not on the audio thread). ~21 MB.
#include <vector>
#include <cstdint>
#include <cmath>

namespace additive::dsp {

class WaveSet
{
public:
    static constexpr int kSize = 2048;          // samples per frame
    static constexpr int kMips = 10;            // mip m keeps harmonics <= (1023 >> m)
    static constexpr int kStride = kSize + 1;   // +1 guard sample for linear interpolation

    int numFrames() const noexcept { return frames_; }
    const float* frame(int frame, int mip) const noexcept
    {
        return data_.data() + (size_t(frame) * kMips + size_t(mip)) * kStride;
    }
    static constexpr int maxHarmonic(int mip) noexcept { return 1023 >> mip; }

    // Smallest-numbered (richest) mip whose top harmonic stays below `nyquist`.
    static int mipForFreq(double f0, double nyquist) noexcept
    {
        if (f0 <= 0.0) return 0;
        const int allowed = int(nyquist / f0);     // highest harmonic that fits
        for (int m = 0; m < kMips; ++m)
            if (maxHarmonic(m) <= allowed) return m;
        return kMips - 1;
    }

    // Linear-interpolated read; phase in [0,1).
    inline float read(int frame, int mip, double phase) const noexcept
    {
        const double pos = phase * double(kSize);
        const int i = int(pos);
        const float frac = float(pos - double(i));
        const float* t = this->frame(frame, mip);
        return t[i] + frac * (t[i + 1] - t[i]);
    }

protected:
    void allocate(int frames) { frames_ = frames; data_.assign(size_t(frames) * kMips * kStride, 0.0f); }
    // Fill one frame from complex Fourier coefficients c[k], k = 0..1023 (c[0] ignored).
    void fillFrame(int frame, const std::vector<std::complex<double>>& coeffs);
    int frames_ = 0;
    std::vector<float> data_;
};

class MorphTable : public WaveSet
{
public:
    static constexpr int kFrames = 256;
    static const MorphTable& instance();         // thread-safe lazy build
    const WaveSet& square() const noexcept { return square_; }   // single-frame set for the sub oscillator

    // shape 0..1 -> fractional frame position (keys land on exact frames).
    static float shapeToFramePos(float shape) noexcept
    {
        shape = shape < 0.0f ? 0.0f : (shape > 1.0f ? 1.0f : shape);
        return shape <= 0.75f ? shape * 256.0f : 192.0f + (shape - 0.75f) * (63.0f / 0.25f);
    }

private:
    MorphTable();
    class SquareSet : public WaveSet { public: void build(); };
    SquareSet square_;
};

} // namespace additive::dsp
