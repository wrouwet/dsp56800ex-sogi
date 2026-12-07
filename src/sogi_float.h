/* The SOGI of sogi.h in single-precision floating point, coefficients
 * computed from the formulas directly (one division per sample for 1/D).
 * On the 56800EX (no FPU) float arithmetic is done in software. */
#ifndef SOGI_FLOAT_H
#define SOGI_FLOAT_H

typedef struct {
    float k;
    float b0, a1, a2, c;
    float u1, u2, al1, al2, be1, be2;
} sogi_f_t;

void sogi_f_init(sogi_f_t *s, float k);
void sogi_f_coef(sogi_f_t *s, float wt);
void sogi_f_step(sogi_f_t *s, float u, float wt);   /* outputs: s->al1, s->be1 */
#endif
