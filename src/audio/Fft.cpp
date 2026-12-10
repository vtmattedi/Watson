#include "Fft.h"

// Which transform: arduinoFFT in single precision where the core has a floating-point unit (the
// classic ESP32), the fixed-point FixedFft where it does not (the ESP32-C3, where float is emulated
// and arduinoFFT alone overruns the 32 ms a window may take). -DWATSON_FIXED_FFT=0/1 overrides it,
// e.g. for the host parity tool.
#ifndef WATSON_FIXED_FFT
#if defined(ESP_PLATFORM)
#include <soc/soc_caps.h>
#if defined(SOC_CPU_HAS_FPU) && SOC_CPU_HAS_FPU
#define WATSON_FIXED_FFT 0
#else
#define WATSON_FIXED_FFT 1
#endif
#else
#define WATSON_FIXED_FFT 0
#endif
#endif

#if defined(ESP_PLATFORM)
#include <esp_timer.h>
#endif

namespace watson
{
    // Time spent in the transform itself, for WATSON STATS. Written by the analysis task only.
    static uint64_t gFftUs = 0;
    static uint32_t gFftCalls = 0;

    uint32_t fftAverageUs() { return gFftCalls ? static_cast<uint32_t>(gFftUs / gFftCalls) : 0; }
} // namespace watson

#if WATSON_FIXED_FFT

#include "FixedFft.h"

namespace watson
{
    namespace
    {
        const FixedFft gFft(kComplexFftSize);
        static_assert(kComplexFftSize <= FixedFft::kMaxSize, "FixedFft table too small");
    } // namespace

    void fftInit() {}

    void fftForward(float *re, float *im)
    {
#if defined(ESP_PLATFORM)
        const int64_t t0 = esp_timer_get_time();
        gFft.forward(re, im);
        gFftUs += static_cast<uint64_t>(esp_timer_get_time() - t0);
        gFftCalls++;
#else
        gFft.forward(re, im);
#endif
    }

    const char *fftName() { return "fixed-point (int32, block floating point)"; }
} // namespace watson

#else

#include <arduinoFFT.h>

// arduinoFFT swaps vImag during bit reversal only under COMPLEX_INPUT. Without
// it the transform of a complex input is silently wrong.
#ifndef COMPLEX_INPUT
#error "build with -DCOMPLEX_INPUT (platformio.ini build_flags)"
#endif

namespace watson
{
    // Single precision: the classic ESP32 has a hardware FPU for float and none for double.
    namespace
    {
        ArduinoFFT<float> gFft;
    }

    void fftInit() {}

    void fftForward(float *re, float *im)
    {
#if defined(ESP_PLATFORM)
        const int64_t t0 = esp_timer_get_time();
        gFft.compute(re, im, kComplexFftSize, FFTDirection::Forward);
        gFftUs += static_cast<uint64_t>(esp_timer_get_time() - t0);
        gFftCalls++;
#else
        gFft.compute(re, im, kComplexFftSize, FFTDirection::Forward);
#endif
    }

    const char *fftName() { return "arduinoFFT (float)"; }
} // namespace watson

#endif
