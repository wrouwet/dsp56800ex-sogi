/* Host check of the fixed-point SOGI against the same filters in double
 * precision with the coefficients computed by division (the formulas in
 * sogi.h): coefficient errors over frequency and k, output errors with the
 * frequency changing every sample, and the quality of the quadrature
 * signals. Build: make host-test */
#define _DEFAULT_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "sogi.h"
#include "sogi_float.h"

#define FS 10000.0
#define T (1.0 / FS)

typedef struct {
    double k, b0, a1, a2, u1, u2, al1, al2, be1, be2;
} sogi_d;

static void coef_d(sogi_d *s, double x)
{
    double d = 2 * s->k * x + 4 + x * x;
    s->b0 = 2 * s->k * x / d;
    s->a1 = (8 - 2 * x * x) / d;
    s->a2 = (2 * s->k * x - 4 - x * x) / d;
}

static void step_d(sogi_d *s, double u, double x, double *al, double *be)
{
    coef_d(s, x);
    double c = s->b0 * x / 2;
    *al = s->b0 * (u - s->u2) + s->a1 * s->al1 + s->a2 * s->al2;
    *be = c * (u + 2 * s->u1 + s->u2) + s->a1 * s->be1 + s->a2 * s->be2;
    s->u2 = s->u1;
    s->u1 = u;
    s->al2 = s->al1;
    s->al1 = *al;
    s->be2 = s->be1;
    s->be1 = *be;
}

static int32_t q31(double v)
{
    return (int32_t)llround(v * 2147483648.0);
}

static double fq(int32_t v, int q)
{
    return v / (double)(1LL << q);
}

/* Grid voltage: fundamental at phase th, 5 % 3rd and 3 % 5th harmonics. */
static double grid(double th, double amp)
{
    return amp * (sin(th) + 0.05 * sin(3 * th) + 0.03 * sin(5 * th));
}

int main(void)
{
    int fail = 0;
    /* 1. Coefficients: worst error in Q30 LSB over 40-70 Hz, several k. */
    static const double ks[] = {0.5, 0.8, 1.0, 1.4142};
    for (unsigned i = 0; i < sizeof ks / sizeof ks[0]; i++) {
        sogi_t s;
        sogi_d d = {.k = ks[i]};
        sogi_init(&s, SOGI_Q30(ks[i]));
        double eb = 0, e1 = 0, e2 = 0, ec = 0, fb = 0, f1 = 0, f2 = 0;
        sogi_f_t sf;
        sogi_f_init(&sf, (float)ks[i]);
        for (double f = 40; f <= 70; f += 0.01) {
            double x = 2 * M_PI * f * T;
            sogi_coef(&s, q31(x));
            d.k = fq(s.k, 30);                  /* the k actually used */
            coef_d(&d, fq(q31(x), 31));
            eb = fmax(eb, fabs(fq(s.b0, 30) - d.b0));
            e1 = fmax(e1, fabs(fq(s.a1, 30) - d.a1));
            e2 = fmax(e2, fabs(fq(s.a2, 30) - d.a2));
            ec = fmax(ec, fabs(fq(s.c, 30) - d.b0 * fq(q31(x), 31) / 2));
            sogi_d dd = {.k = (float)ks[i]};
            coef_d(&dd, (float)x);
            sogi_f_coef(&sf, (float)x);
            fb = fmax(fb, fabs(sf.b0 - dd.b0));
            f1 = fmax(f1, fabs(sf.a1 - dd.a1));
            f2 = fmax(f2, fabs(sf.a2 - dd.a2));
        }
        double lsb = 1.0 / (1 << 30);
        printf("k = %.4f: max coefficient error in Q30 LSB (%.1e): Q31 code b0 %.2f a1 %.2f a2 %.2f c %.2f"
               " | float b0 %.2f a1 %.2f a2 %.2f\n", ks[i], lsb, eb / lsb, e1 / lsb, e2 / lsb, ec / lsb,
               fb / lsb, f1 / lsb, f2 / lsb);
        if (eb > 2 * lsb || e1 > 8 * lsb || e2 > 4 * lsb || ec > 2 * lsb)
            fail = 1;
    }

    /* 2. Filters with the frequency changing every sample: 50 Hz, a ramp
     * to 55 Hz, a step to 47 Hz; the SOGI frequency follows the input. */
    {
        sogi_t s;
        sogi_d d = {0};
        sogi_init(&s, SOGI_Q30(0.8));
        d.k = fq(s.k, 30);
        sogi_f_t sf;
        sogi_f_init(&sf, 0.8f);
        sogi_d df = {.k = 0.8f};                /* double reference fed the float inputs */
        double th = 0, ea = 0, eb = 0, amp_err = 0, ph_err = 0, amp_d = 0, ph_d = 0, fa = 0, fbe = 0;
        int n_total = 30000;
        for (int n = 0; n < n_total; n++) {
            double f = n < 10000 ? 50 : n < 20000 ? 50 + 5.0 * (n - 10000) / 10000 : 47;
            double x = 2 * M_PI * f * T;
            int32_t xq = q31(x);
            double u = grid(th, 0.4);
            int32_t uq = q31(u);
            double al, be;
            step_d(&d, fq(uq, 31), fq(xq, 31), &al, &be);
            sogi_step(&s, uq, xq);
            double alf, bef;
            step_d(&df, (float)u, (float)x, &alf, &bef);
            sogi_f_step(&sf, (float)u, (float)x);
            th += x;
            if (n > 2000) {                     /* after the start-up transient */
                ea = fmax(ea, fabs(fq(s.al1, 31) - al));
                eb = fmax(eb, fabs(fq(s.be1, 31) - be));
                fa = fmax(fa, fabs(sf.al1 - alf));
                fbe = fmax(fbe, fabs(sf.be1 - bef));
            }
            if (n > 25000) {                    /* steady 47 Hz: alpha, beta vs fundamental */
                double a = hypot(fq(s.al1, 31), fq(s.be1, 31));
                amp_err = fmax(amp_err, fabs(a - 0.4));
                double ph = atan2(fq(s.al1, 31), -fq(s.be1, 31)) - (th - x);  /* beta = -A cos */
                ph_err = fmax(ph_err, fabs(remainder(ph, 2 * M_PI)));
                amp_d = fmax(amp_d, fabs(hypot(al, be) - 0.4));
                ph_d = fmax(ph_d, fabs(remainder(atan2(al, -be) - (th - x), 2 * M_PI)));
            }
        }
        double lsb = 1.0 / 2147483648.0;
        printf("outputs vs double, frequency changing every sample: Q31 code alpha %.2e beta %.2e"
               " (%.0f / %.0f LSB) | float alpha %.2e beta %.2e\n", ea, eb, ea / lsb, eb / lsb, fa, fbe);
        printf("steady 47 Hz with 5 %% 3rd + 3 %% 5th harmonics: amplitude ripple %.5f of 0.4, "
               "phase ripple %.4f deg (double: %.5f, %.4f deg)\n", amp_err, ph_err * 180 / M_PI,
               amp_d, ph_d * 180 / M_PI);
        if (ea > 4e-6 || eb > 4e-6)
            fail = 1;
    }

    /* 3. Pure sine: alpha in phase, beta 90 degrees behind, both gain 1. */
    {
        sogi_t s;
        sogi_init(&s, SOGI_Q30(1.4142));
        double th = 0, x = 2 * M_PI * 60 * T, ga = 0, gb = 0, orth = 0;
        for (int n = 0; n < 20000; n++) {
            sogi_step(&s, q31(0.45 * sin(th)), q31(x));
            if (n > 15000) {
                double a = fq(s.al1, 31), b = fq(s.be1, 31);
                ga = fmax(ga, fabs(a - 0.45 * sin(th)));
                gb = fmax(gb, fabs(b + 0.45 * cos(th)));
                orth = fmax(orth, fabs(hypot(a, b) - 0.45));
            }
            th += x;
        }
        printf("60 Hz pure sine, k = 1.414: |alpha - u| %.2e, |beta - u(-90 deg)| %.2e, "
               "|amplitude - 0.45| %.2e\n", ga, gb, orth);
        if (ga > 1e-4 || gb > 1e-4)
            fail = 1;
    }
    /* 4. 60 s at 50 Hz (600 000 samples): RMS and peak error against
     * double, to see whether either builds up error. */
    {
        sogi_t s;
        sogi_f_t sf;
        sogi_d d = {0}, df = {.k = 0.8f};
        sogi_init(&s, SOGI_Q30(0.8));
        sogi_f_init(&sf, 0.8f);
        d.k = fq(s.k, 30);
        double th = 0, x = 2 * M_PI * 50.0 * T;
        int32_t xq = q31(x);
        double sq = 0, sf2 = 0, pq = 0, pf = 0, sq_last = 0, sf_last = 0;
        long cnt = 0, cnt_last = 0;
        for (long n = 0; n < 600000; n++) {
            double u = grid(th, 0.4), al, be, alf, bef;
            int32_t uq = q31(u);
            step_d(&d, fq(uq, 31), fq(xq, 31), &al, &be);
            sogi_step(&s, uq, xq);
            step_d(&df, (float)u, (float)x, &alf, &bef);
            sogi_f_step(&sf, (float)u, (float)x);
            th += x;
            if (n > 2000) {
                double e = fq(s.al1, 31) - al, f = sf.al1 - alf;
                sq += e * e;
                sf2 += f * f;
                pq = fmax(pq, fabs(e));
                pf = fmax(pf, fabs(f));
                cnt++;
                if (n >= 540000) {
                    sq_last += e * e;
                    sf_last += f * f;
                    cnt_last++;
                }
            }
        }
        printf("60 s at 50 Hz, alpha vs double: Q31 code RMS %.2e peak %.2e (last 6 s RMS %.2e) | "
               "float RMS %.2e peak %.2e (last 6 s RMS %.2e)\n", sqrt(sq / cnt), pq,
               sqrt(sq_last / cnt_last), sqrt(sf2 / cnt), pf, sqrt(sf_last / cnt_last));
    }
    printf("%s\n", fail ? "FAIL" : "ok");
    return fail;
}
