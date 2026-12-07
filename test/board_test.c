/* On the MC56F83789: run sogi_step (C) and sogi_step_asm in lockstep on
 * a grid voltage whose frequency changes every sample, compare every
 * coefficient and state bit for bit, print a checksum of the outputs (the
 * host build of this file prints the same: tools/board_run.py compares)
 * and the cycles per call. Built for the host with -DHOST. */
#include <stdint.h>
#include <string.h>
#include "sogi.h"
#include "sogi_float.h"
#ifdef HOST
#include <stdio.h>
#define cycles() 0UL
#define board_init()
#else
#include "board.h"
#endif

#define N 6000

/* sin(i pi / 128), i = 0..64, Q31. */
static const int32_t quarter[65] = {
    0, 52701887, 105372028, 157978697, 210490206, 262874923,
    315101294, 367137860, 418953276, 470516330, 521795963, 572761285,
    623381597, 673626408, 723465451, 772868706, 821806413, 870249095,
    918167571, 965532978, 1012316784, 1058490807, 1104027236, 1148898640,
    1193077990, 1236538675, 1279254515, 1321199780, 1362349204, 1402677999,
    1442161874, 1480777044, 1518500249, 1555308767, 1591180425, 1626093615,
    1660027308, 1692961061, 1724875039, 1755750016, 1785567395, 1814309215,
    1841958164, 1868497585, 1893911493, 1918184580, 1941302224, 1963250500,
    1984016188, 2003586778, 2021950483, 2039096240, 2055013722, 2069693341,
    2083126253, 2095304369, 2106220351, 2115867625, 2124240379, 2131333571,
    2137142926, 2141664947, 2144896909, 2146836865, 2147483647,
};

static int32_t sin32(uint32_t ph)
{
    uint32_t f = ph & 0x3fffffffu;
    if (ph & 0x40000000u)
        f = 0x40000000u - f;
    uint16_t i = (uint16_t)(f >> 24);
    int32_t s = quarter[i];
    if (i < 64)
        s += (int32_t)(((int64_t)(quarter[i + 1] - s) * (int32_t)((f >> 8) & 0xffff)) >> 16);
    return ph & 0x80000000u ? -s : s;
}

static int32_t mul(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b) >> 31);
}

/* Phase increment per sample at 10 kHz for f (Hz, Q16). */
static uint32_t inc_of(int32_t f_q16)
{
    return (uint32_t)(((int64_t)f_q16 * 429497) >> 16);    /* 2^32 / 10^4 */
}

static sogi_t sc, sa;
static sogi_f_t sf;

static uint32_t fbits(float x)
{
    uint32_t b;
    memcpy(&b, &x, sizeof b);
    return b;
}

#define Q31_TO_F (1.0f / 2147483648.0f)

int main(void)
{
    board_init();
    sogi_init(&sc, SOGI_Q30(0.8));
    sogi_init(&sa, SOGI_Q30(0.8));
    sogi_f_init(&sf, 0.8f);
    uint32_t ph = 0, hash = 2166136261u, fhash = 2166136261u;
    int32_t bad = 0, first = -1;
    for (int16_t n = 0; n < N; n++) {
        /* 50 Hz, ramp to 55 Hz, step to 47 Hz. */
        int32_t f = n < 2000 ? 50L << 16 : n < 4000 ? (50L << 16) + (int32_t)(n - 2000) * 164 : 47L << 16;
        uint32_t inc = inc_of(f);
        int32_t wt = (int32_t)(((int64_t)inc * 1686629713) >> 29);     /* pi * inc, Q31 of wT */
        int32_t u = mul(SOGI_Q31(0.4), sin32(ph)) + mul(SOGI_Q31(0.02), sin32(ph * 3)) +
                    mul(SOGI_Q31(0.012), sin32(ph * 5));
        sogi_step(&sc, u, wt);
#ifdef HOST
        sogi_step(&sa, u, wt);
#else
        sogi_step_asm(&sa, u, wt);
#endif
        const int32_t *x = &sc.b0, *y = &sa.b0;
        for (int16_t i = 0; i < 11; i++)
            if (x[i] != y[i]) {
                if (first < 0)
                    first = n;
                bad++;
                break;
            }
        sogi_f_step(&sf, (float)u * Q31_TO_F, (float)wt * Q31_TO_F);
        fhash = (fhash ^ fbits(sf.al1)) * 16777619u;
        fhash = (fhash ^ fbits(sf.be1)) * 16777619u;
        hash = (hash ^ (uint32_t)sc.al1) * 16777619u;
        hash = (hash ^ (uint32_t)sc.be1) * 16777619u;
        ph += inc;
    }
    printf("samples %d, C/asm mismatches %ld (first %ld)\n", N, (long)bad, (long)first);
    printf("checksum %08lx\n", (unsigned long)hash);
    printf("float checksum %08lx\n", (unsigned long)fhash);
    printf("final alpha %08lx beta %08lx b0 %08lx a1 %08lx a2 %08lx\n", (unsigned long)(uint32_t)sc.al1,
           (unsigned long)(uint32_t)sc.be1, (unsigned long)(uint32_t)sc.b0, (unsigned long)(uint32_t)sc.a1, (unsigned long)(uint32_t)sc.a2);
#ifndef HOST
    int32_t wt = SOGI_Q31(2 * 3.14159265358979 * 50 / 10000);
    uint32_t t0 = cycles();
    for (int16_t n = 0; n < 1000; n++)
        sogi_step(&sc, (int32_t)n << 16, wt);
    uint32_t c_c = cycles() - t0;
    t0 = cycles();
    for (int16_t n = 0; n < 1000; n++)
        sogi_step_asm(&sa, (int32_t)n << 16, wt);
    uint32_t c_a = cycles() - t0;
    float wtf = (float)wt * Q31_TO_F;
    t0 = cycles();
    for (int16_t n = 0; n < 1000; n++)
        sogi_f_step(&sf, (float)n * (1.0f / 65536.0f), wtf);
    uint32_t c_f = cycles() - t0;
    t0 = cycles();
    for (int16_t n = 0; n < 1000; n++)
        __asm__ volatile("" ::: "memory");
    uint32_t c_0 = cycles() - t0;
    printf("cycles per sample (coefficient update + both filters): Q31 C %lu, Q31 asm %lu, "
           "float (software) %lu\n", (unsigned long)((c_c - c_0) / 1000),
           (unsigned long)((c_a - c_0) / 1000), (unsigned long)((c_f - c_0) / 1000));
#endif
    return 0;
}
