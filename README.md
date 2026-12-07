# dsp56800ex-sogi

A second-order generalized integrator (SOGI) for grid synchronization
(single-phase PLLs) as two discrete IIR filters whose coefficients follow
the grid frequency **every sample**, in Q31/Q30 fixed point: no FPU, and
no division. Portable C plus hand-written assembly for the NXP 56800EX DSC
core (MC56F83xxx), bit-exact with each other, tested on an MC56F83000-EVK.

## The filters

Both branches share the input u_g and the denominator (Tustin
discretization of the SOGI, T the sampling period, w the grid frequency in
rad/s, k the gain):

    H_alpha(z) = b0 (1 - z^-2)                 / (1 - a1 z^-1 - a2 z^-2)
    H_beta(z)  = b0 wT/2 (1 + 2 z^-1 + z^-2)   / (1 - a1 z^-1 - a2 z^-2)

    D  = 2k wT + 4 + (wT)^2
    b0 = 2k wT / D
    a1 = (8 - 2 (wT)^2) / D
    a2 = (2k wT - 4 - (wT)^2) / D

alpha is in phase with the fundamental of u_g, beta 90 degrees behind it.

## Updating the coefficients every sample without dividing

The coefficients depend on w, which comes from the PLL and changes every
sample; usually that means three divisions per sample, so most
implementations use an FPU. Here:

- **a2 needs no division at all:** (2k wT - 4 - (wT)^2) / D =
  (4k wT - D) / D, so **a2 = 2 b0 - 1** exactly.
- **1/D without dividing:** D = 4 (1 + e) with e = (2k wT + (wT)^2) / 4.
  e is small (0.013 at 50 Hz, 10 kHz, k = 0.8), so

      q0 = 1 - e + e^2               series, error ~e^3
      q  = q0 (2 - (1 + e) q0)       one Newton-Raphson step, error ~e^6

  gives 1/(1 + e) to Q30 resolution. Then b0 = 2k wT q / 4,
  a1 = (2 - (wT)^2 / 2) q, and the beta numerator is c, 2c, c with
  c = b0 wT / 2.

That is 8 multiplications, a few shifts and adds per sample for the
coefficients, and 7 for the two filters.

**Formats.** Signals Q31, with |u_g| < 0.5: beta has a DC gain of k. wT is
Q31. k and all coefficients are Q30, because a1 is close to 2. The filters
are in direct form I, so nothing overflows inside them although the poles are
close to z = 1. Every product is the 56800EX's fractional 32x32 multiply
(MPY32/MAC32): the doubled 64-bit product rounded to its upper 32 bits, ties
upward, as measured on the chip. The C code computes exactly that (`fmul()`
in `src/sogi.c`), summing each rounded product in 32 bits the way MAC32
does, and that is why the assembly gives the same bits.

**Range.** The series and Newton step are exact to Q30 for e up to about
0.03: wT up to 0.044 (70 Hz at 10 kHz) with k up to 1.41, as tested. For
larger wT or k, add a second Newton step (three multiplications; error
~e^12).

## Results

Host (`make host-test`), against the same filters in double precision with
the coefficients computed by division:

| | |
|---|---|
| Coefficient error, 40-70 Hz, k = 0.5 ... 1.41 | b0 1.1, a1 6.2, a2 2.2, c 0.8 Q30 LSB (at most 6e-9) |
| Output error, frequency changing every sample (50 Hz, ramp to 55, step to 47) | alpha 8.7e-7, beta 1.0e-6 (signal 0.4) |
| 47 Hz with 5 % 3rd and 3 % 5th harmonics, k = 0.8 | amplitude ripple 0.00481, phase ripple 1.103 deg; double: 0.00481, 1.103 deg |
| 60 Hz sine, k = 1.41 | alpha = u, beta = u delayed 90 deg, within 1e-4 |

The ripple with harmonics is the SOGI's own band-pass leakage; fixed point
adds nothing measurable to it.

MC56F83789 at 100 MHz (`make board-test`), 6000 samples with the frequency
changing every sample:

| | |
|---|---|
| C vs assembly | identical in every coefficient and output |
| Board vs host C | same output checksum |
| Cycles per sample (coefficient update + both filters) | C 440, assembly 284 (2.8 % of a 10 kHz sample period) |

## Fixed point vs floating point

`src/sogi_float.c` is the same SOGI in single-precision `float`, with the
coefficients computed from the formulas directly (one division for 1/D,
then multiplications) and the same direct-form-I filters. The 56800EX has
**no FPU**: float arithmetic runs in software (compiler-rt's `__addsf3`,
`__mulsf3`, `__divsf3`; 29 calls per sample here).

Accuracy against double precision (`make host-test`, same inputs):

| | Q31 / Q30 code | float |
|---|---|---|
| Coefficient error, 40-70 Hz, k = 0.5 ... 1.41 | a1 6e-9, a2 2e-9, b0 1e-9 | a1 3.3e-7, a2 1.7e-7, b0 5e-9 |
| Output error, frequency changing every sample | alpha 8.7e-7, beta 1.0e-6 | alpha 4.0e-5, beta 3.8e-5 |
| 60 s at 50 Hz (600 000 samples), alpha | RMS 6.0e-8, peak 2.0e-7 | RMS 2.2e-5, peak 3.4e-5 |
| Error in the last 6 of those 60 s | RMS 6.0e-8 (no drift) | RMS 2.2e-5 (no drift) |

The poles sit very close to z = 1, which amplifies coefficient errors:
float's 24-bit mantissa gives a1 to about 3e-7, Q30 to about 1e-9, so the
fixed-point SOGI is about 360 times more accurate (RMS) at the same word
size. Neither builds up error over time.

Speed on the MC56F83789 at 100 MHz (`make board-test`):

| | cycles per sample | at 10 kHz |
|---|---|---|
| Q31, assembly | 284 | 2.8 % CPU |
| Q31, C | 440 | 4.4 % CPU |
| float (software) | 16 207 | 162 %: does not fit |

On the board, the float version gives the same bits as on the host (both
IEEE single precision, round to nearest; the host build uses
`-ffp-contract=off`), and so does the Q31 C code.

## Using it

```c
#include "sogi.h"

sogi_t s;
sogi_init(&s, SOGI_Q30(0.8));               /* k */
...
/* every sample: u in Q31 (|u| < 0.5), wT = w * Ts in Q31 */
sogi_step(&s, u, wt);                       /* or sogi_step_asm(&s, u, wt) */
int32_t v_alpha = s.al1, v_beta = s.be1;    /* in phase, 90 degrees behind */
```

The assembly follows the calling convention of the LLVM-based
[dsp56800ex-open-toolchain](https://github.com/wrouwet/dsp56800ex-open-toolchain):
the `sogi_t *` arrives in R2 as a byte address, u in A, wT in B. Compilers
that pass the same registers but data pointers as word addresses need the
`lsra R2` at the top of `src/sogi_dsc.asm` removed.

## Files

- `src/sogi.h`, `src/sogi.c`: the SOGI in portable C (any compiler with
  64-bit integers).
- `src/sogi_dsc.asm`: `sogi_step_asm`, the same in 56800EX assembly.
- `src/sogi_float.h`, `src/sogi_float.c`: the floating-point version, for comparison.
- `test/host_test.c`: accuracy against double precision.
- `test/board_test.c`, `tools/board_run.py`: the board test (C vs asm, checksum,
  cycles); `src/board.c` sets up the clock and the cycle counter.

## Build

    make host-test                      # gcc
    make board-test                     # needs dsp56800ex-open-toolchain, built, next to this
                                        # directory (TOOLCHAIN=...), and the EVK on USB

## License

MIT, see [LICENSE](LICENSE).
