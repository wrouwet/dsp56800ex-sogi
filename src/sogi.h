/* Second-order generalized integrator (SOGI) as two discrete IIR filters
 * (Tustin / trapezoidal discretization) whose coefficients follow the
 * grid frequency every sample, in fixed point (no FPU, no division).
 *
 *   H_alpha(z) = b0 (1 - z^-2)                  / (1 - a1 z^-1 - a2 z^-2)
 *   H_beta(z)  = b0 wT/2 (1 + 2 z^-1 + z^-2)    / (1 - a1 z^-1 - a2 z^-2)
 *
 *   D  = 2k wT + 4 + (wT)^2
 *   b0 = 2k wT / D,  a1 = (8 - 2 (wT)^2) / D,  a2 = (2k wT - 4 - (wT)^2) / D
 *
 * Formats: signals Q31 (|u| < 0.5: the beta branch has a DC gain of k),
 * wT Q31 (0 < wT < 0.5), k Q30 (0 < k < 2), coefficients Q30. */
#ifndef SOGI_H
#define SOGI_H
#include <stdint.h>

typedef struct {
    int32_t k;                          /* Q30, set by sogi_init */
    int32_t b0, a1, a2, c, c2;          /* Q30: c = b0 wT / 2, c2 = 2 c */
    int32_t u1, u2;                     /* input delay line, Q31 */
    int32_t al1, al2;                   /* alpha outputs (al1 = newest), Q31 */
    int32_t be1, be2;                   /* beta outputs (be1 = newest), Q31 */
} sogi_t;

/* Q formats from real values (compile-time constants). */
#define SOGI_Q31(x) ((int32_t)((x) * 2147483648.0 + ((x) < 0 ? -0.5 : 0.5)))
#define SOGI_Q30(x) ((int32_t)((x) * 1073741824.0 + ((x) < 0 ? -0.5 : 0.5)))

void sogi_init(sogi_t *s, int32_t k_q30);

/* Coefficients for wT (Q31): no division (see sogi.c). */
void sogi_coef(sogi_t *s, int32_t wt);

/* One sample: update the coefficients for wT, filter u. The outputs are
 * s->al1 (alpha, in phase) and s->be1 (beta, 90 degrees behind). */
void sogi_step(sogi_t *s, int32_t u, int32_t wt);

/* The same in assembly (src/sogi_dsc.asm), bit-exact with sogi_step. */
void sogi_step_asm(sogi_t *s, int32_t u, int32_t wt);
#endif
