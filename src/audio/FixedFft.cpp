#include "FixedFft.h"

#include <math.h>
#include <string.h>

// The transform runs every 32 ms next to the Wi-Fi driver; from flash its loops miss the C3's small
// cache over and over. In IRAM it runs at full speed.
#if defined(ESP_PLATFORM)
#include <esp_attr.h>
#define WATSON_FAST_CODE IRAM_ATTR
#else
#define WATSON_FAST_CODE
#endif

namespace watson
{
    namespace
    {
        // Values entering a stage stay under this, so a butterfly (|a| + |b·w| < 2 * 2^29) fits in
        // an int32 with a bit to spare.
        constexpr int32_t kLimit = 1 << 29;

        // The arrays hold float bits on the way in and out and int32 in between; memcpy keeps that
        // free of aliasing assumptions (it compiles to a plain load or store).
        inline uint32_t bitsAt(const float *p, int i)
        {
            uint32_t b;
            memcpy(&b, p + i, sizeof(b));
            return b;
        }
        inline int32_t intAt(const float *p, int i)
        {
            int32_t v;
            memcpy(&v, p + i, sizeof(v));
            return v;
        }
        inline void putInt(float *p, int i, int32_t v) { memcpy(p + i, &v, sizeof(v)); }
        inline void putBits(float *p, int i, uint32_t b) { memcpy(p + i, &b, sizeof(b)); }

        // float bits -> round(x * 2^shift) as int32, integer only. |x * 2^shift| < 2^29 by choice of
        // shift, so it cannot overflow. Zero, subnormals and anything that rounds away give 0.
        inline int32_t toFixed(uint32_t bits, int shift)
        {
            const int e = static_cast<int>((bits >> 23) & 0xff);
            if (e == 0)
                return 0;
            const int32_t m = static_cast<int32_t>((bits & 0x7fffff) | 0x800000);
            // x = m * 2^(e - 150); scaled: m * 2^(e - 150 + shift).
            const int s = e - 150 + shift;
            int32_t v;
            if (s >= 0)
                v = m << s;
            else if (s > -25)
                v = (m + (1 << (-s - 1))) >> -s;
            else
                v = 0;
            return (bits & 0x80000000u) ? -v : v;
        }

        // int32 * 2^exp2 as float bits, integer only apart from the int -> float conversion.
        inline uint32_t toFloatBits(int32_t v, int exp2)
        {
            if (v == 0)
                return 0;
            const float f = static_cast<float>(v);
            uint32_t b;
            memcpy(&b, &f, sizeof(b));
            const int e = static_cast<int>((b >> 23) & 0xff) + exp2;
            if (e <= 0)
                return b & 0x80000000u; // underflow: a signed zero
            if (e >= 255)
                return (b & 0x80000000u) | 0x7f800000u;
            return (b & ~(0xffu << 23)) | (static_cast<uint32_t>(e) << 23);
        }

        inline int32_t mulQ30(int32_t a, int32_t w)
        {
            return static_cast<int32_t>((static_cast<int64_t>(a) * w + (1LL << 29)) >> 30);
        }

        inline int32_t absv(int32_t v) { return v < 0 ? -v : v; }
    } // namespace

    FixedFft::FixedFft(int n) : n_(n), log2n_(0)
    {
        while ((1 << log2n_) < n_)
            log2n_++;
        const int q = n_ / 4;
        for (int i = 0; i <= q; i++)
        {
            const double c = cos(2.0 * M_PI * i / static_cast<double>(n_));
            quarter_[i] = static_cast<int32_t>(llround(c * 1073741824.0)); // 2^30
        }
    }

    WATSON_FAST_CODE int32_t FixedFft::cosQ30(int j) const
    {
        const int q = n_ / 4;
        return j <= q ? quarter_[j] : -quarter_[2 * q - j];
    }

    WATSON_FAST_CODE int32_t FixedFft::sinQ30(int j) const
    {
        const int q = n_ / 4;
        return j <= q ? quarter_[q - j] : quarter_[j - q];
    }

    WATSON_FAST_CODE void FixedFft::forward(float *re, float *im) const
    {
        const int n = n_;

        // ---- In: the block's largest magnitude, from the float bits (sign masked off). ----
        uint32_t maxBits = 0;
        for (int i = 0; i < n; i++)
        {
            const uint32_t a = bitsAt(re, i) & 0x7fffffffu;
            const uint32_t b = bitsAt(im, i) & 0x7fffffffu;
            if (a > maxBits)
                maxBits = a;
            if (b > maxBits)
                maxBits = b;
        }
        if (maxBits == 0 || maxBits >= 0x7f800000u)
            return; // all zero (the transform is zero) or not finite: leave it as it is

        // max < 2^(e+1); scaled by 2^shift it is < 2^28 <= kLimit.
        const int e = static_cast<int>(maxBits >> 23) - 127;
        const int shift = 27 - e;

        // ---- Convert in place, in bit-reversed order. ----
        for (int i = 0; i < n; i++)
        {
            putInt(re, i, toFixed(bitsAt(re, i), shift));
            putInt(im, i, toFixed(bitsAt(im, i), shift));
        }
        for (int i = 0, j = 0; i < n; i++)
        {
            if (i < j)
            {
                const int32_t tr = intAt(re, i), ti = intAt(im, i);
                putInt(re, i, intAt(re, j));
                putInt(im, i, intAt(im, j));
                putInt(re, j, tr);
                putInt(im, j, ti);
            }
            int bit = n >> 1;
            while (j & bit)
            {
                j ^= bit;
                bit >>= 1;
            }
            j |= bit;
        }

        // ---- Stages. ----
        int blockShift = 0; // times the whole block was halved
        int32_t peak = 0;   // largest component magnitude entering the stage
        for (int i = 0; i < n; i++)
        {
            const int32_t a = absv(intAt(re, i)), b = absv(intAt(im, i));
            if (a > peak)
                peak = a;
            if (b > peak)
                peak = b;
        }

        for (int half = 1; half < n; half <<= 1)
        {
            if (peak >= kLimit)
            {
                for (int i = 0; i < n; i++)
                {
                    putInt(re, i, intAt(re, i) >> 1);
                    putInt(im, i, intAt(im, i) >> 1);
                }
                blockShift++;
            }

            const int step = n / (2 * half); // twiddle index stride
            int32_t next = 0;
            for (int k = 0; k < half; k++)
            {
                const int32_t c = cosQ30(k * step);
                const int32_t s = sinQ30(k * step);
                for (int i = k; i < n; i += 2 * half)
                {
                    const int j = i + half;
                    const int32_t br = intAt(re, j), bi = intAt(im, j);
                    // t = b * e^{-i theta} = b * (c - i s)
                    const int32_t tr = mulQ30(br, c) + mulQ30(bi, s);
                    const int32_t ti = mulQ30(bi, c) - mulQ30(br, s);
                    const int32_t ar = intAt(re, i), ai = intAt(im, i);

                    const int32_t r0 = ar + tr, i0 = ai + ti;
                    const int32_t r1 = ar - tr, i1 = ai - ti;
                    putInt(re, i, r0);
                    putInt(im, i, i0);
                    putInt(re, j, r1);
                    putInt(im, j, i1);

                    const int32_t m0 = absv(r0) > absv(i0) ? absv(r0) : absv(i0);
                    const int32_t m1 = absv(r1) > absv(i1) ? absv(r1) : absv(i1);
                    const int32_t m = m0 > m1 ? m0 : m1;
                    if (m > next)
                        next = m;
                }
            }
            peak = next;
        }

        // ---- Out: value * 2^(blockShift - shift). ----
        const int exp2 = blockShift - shift;
        for (int i = 0; i < n; i++)
        {
            putBits(re, i, toFloatBits(intAt(re, i), exp2));
            putBits(im, i, toFloatBits(intAt(im, i), exp2));
        }
    }
} // namespace watson
