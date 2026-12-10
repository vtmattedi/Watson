#pragma once

#include <stdint.h>

namespace watson
{
    // Radix-2 complex FFT in 32-bit fixed point with block floating point, for cores without a
    // floating-point unit (the ESP32-C3). There single-precision float is emulated in software and
    // the arduinoFFT transform alone costs more than the 32 ms a window may take.
    //
    // The interface is float in, float out, in place, so it drops in behind fftForward():
    //   * the input block is scaled by a power of two so its largest magnitude sits just under
    //     2^29 (exact: only the exponent moves);
    //   * every stage keeps its values under 2^29: when the previous stage's largest output reached
    //     that, the block is halved first and the shift is counted;
    //   * twiddles are Q30, products are 64-bit and rounded;
    //   * the result is scaled back by the counted powers of two.
    // Relative precision stays near 2^-28 of the block's largest value, finer than float's 2^-24,
    // so the spectrum matches the float transform well inside SelfTest's 0.05 dB.
    //
    // Plain C++ (no Arduino, no ESP-IDF), so the host parity tool can build it too.
    class FixedFft
    {
    public:
        // n must be a power of two, at most kMaxSize. Builds the quarter-wave table.
        explicit FixedFft(int n);

        // X[k] = sum x[n] e^{-2 pi i k n / N}, unnormalised, like arduinoFFT's Forward.
        // re/im are reused as the integer working storage (same size, 32-bit words).
        void forward(float *re, float *im) const;

        static constexpr int kMaxSize = 1024;

    private:
        // cos(2 pi j / N) and sin(2 pi j / N) in Q30, j in [0, N/2), from the quarter wave.
        int32_t cosQ30(int j) const;
        int32_t sinQ30(int j) const;

        int n_;
        int log2n_;
        // cos(2 pi i / N), i = 0 .. N/4, Q30.
        int32_t quarter_[kMaxSize / 4 + 1];
    };
} // namespace watson
