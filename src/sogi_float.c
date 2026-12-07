/* SOGI in single-precision floating point (see sogi_float.h). */
#include "sogi_float.h"

void sogi_f_init(sogi_f_t *s, float k)
{
    s->k = k;
    s->b0 = s->a1 = s->a2 = s->c = 0;
    s->u1 = s->u2 = s->al1 = s->al2 = s->be1 = s->be2 = 0;
}

void sogi_f_coef(sogi_f_t *s, float wt)
{
    float kx2 = 2.0f * s->k * wt;
    float x2 = wt * wt;
    float r = 1.0f / (kx2 + 4.0f + x2);
    s->b0 = kx2 * r;
    s->a1 = (8.0f - 2.0f * x2) * r;
    s->a2 = (kx2 - 4.0f - x2) * r;
    s->c = s->b0 * wt * 0.5f;
}

void sogi_f_step(sogi_f_t *s, float u, float wt)
{
    sogi_f_coef(s, wt);
    float al = s->b0 * (u - s->u2) + s->a1 * s->al1 + s->a2 * s->al2;
    float be = s->c * (u + 2.0f * s->u1 + s->u2) + s->a1 * s->be1 + s->a2 * s->be2;
    s->u2 = s->u1;
    s->u1 = u;
    s->al2 = s->al1;
    s->al1 = al;
    s->be2 = s->be1;
    s->be1 = be;
}
