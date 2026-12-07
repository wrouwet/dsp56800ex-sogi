/* SOGI in Q31/Q30 with per-sample coefficient update (see sogi.h).
 *
 * The coefficients need 1/D with D = 4 + 2k wT + (wT)^2. Writing
 * D = 4 (1 + e) with e = (2k wT + (wT)^2) / 4, e is small (0.013 at 50 Hz
 * and 10 kHz with k = 0.8; below 0.05 up to wT = 0.1 with k = 1.41), so
 *   q0 = 1 - e + e^2                   (series, error e^3)
 *   q  = q0 (2 - (1 + e) q0)           (one Newton-Raphson step, error e^6)
 * gives 1 / (1 + e) to better than Q30 resolution without dividing, and
 *   b0 = 2k wT q / 4
 *   a1 = (2 - (wT)^2 / 2) q
 *   a2 = 2 b0 - 1                      (exactly: (2k wT - 4 - (wT)^2) / D)
 *   c  = b0 wT / 2                     (beta numerator: c, 2c, c)
 *
 * fmul() is the fractional 32x32 multiply of the 56800EX's MPY32/MAC32:
 * the doubled 64-bit product rounded to its upper 32 bits (ties upward).
 * Every product is rounded on its own and summed in 32 bits, as MAC32
 * does, so src/sogi_dsc.asm gives the same bits. */
#include "sogi.h"

static int32_t fmul(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b + 0x40000000) >> 31);
}

void sogi_init(sogi_t *s, int32_t k_q30)
{
    s->k = k_q30;
    s->b0 = s->a1 = s->a2 = s->c = s->c2 = 0;
    s->u1 = s->u2 = s->al1 = s->al2 = s->be1 = s->be2 = 0;
}

void sogi_coef(sogi_t *s, int32_t wt)
{
    int32_t kx2 = (int32_t)((uint32_t)fmul(s->k, wt) << 2);    /* k wT Q30 -> 2k wT Q31 */
    int32_t x2 = fmul(wt, wt);                          /* (wT)^2, Q31 */
    int32_t e = (kx2 + x2) >> 2;                        /* Q31 */
    int32_t q0 = (1L << 30) - (e >> 1) + (fmul(e, e) >> 1);    /* Q30 */
    int32_t t = q0 + fmul(e, q0);                       /* (1 + e) q0, Q30 */
    int32_t m = (int32_t)(0x80000000UL - (uint32_t)t);  /* 2 - t, Q30 */
    int32_t q = (int32_t)((uint32_t)fmul(q0, m) << 1);  /* Q30 */
    int32_t b0 = fmul(kx2, q) >> 2;                     /* Q30 */
    int32_t two = 0x7FFFFFFF - (x2 >> 2);               /* 2 - (wT)^2 / 2, Q30 */
    s->b0 = b0;
    s->a1 = (int32_t)((uint32_t)fmul(two, q) << 1);
    s->a2 = (int32_t)((uint32_t)b0 << 1) - (1L << 30);
    s->c2 = fmul(b0, wt);                               /* b0 wT, Q30 */
    s->c = s->c2 >> 1;
}

void sogi_step(sogi_t *s, int32_t u, int32_t wt)
{
    sogi_coef(s, wt);
    /* Direct form I (no internal overflow, poles close to z = 1); Q30
     * coefficients make the sums half the output. */
    int32_t acc = fmul(s->b0, u - s->u2) + fmul(s->a1, s->al1) + fmul(s->a2, s->al2);
    int32_t al = (int32_t)((uint32_t)acc << 1);
    acc = fmul(s->c, u + s->u2) + fmul(s->c2, s->u1) + fmul(s->a1, s->be1) + fmul(s->a2, s->be2);
    int32_t be = (int32_t)((uint32_t)acc << 1);
    s->u2 = s->u1;
    s->u1 = u;
    s->al2 = s->al1;
    s->al1 = al;
    s->be2 = s->be1;
    s->be1 = be;
}
