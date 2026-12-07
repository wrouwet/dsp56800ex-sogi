; SOGI step in 56800EX assembly, bit-exact with sogi_step() in sogi.c:
; the same rounded MPY32/MAC32 products, summed in the same order.
;
;   void sogi_step_asm(sogi_t *s, int32_t u, int32_t wt)
;   s in R2 (a C pointer: byte address), u in A, wt in B (Q31).
;   C10 is callee-saved and kept on the stack; A, B, Y, R2 are free.
;
; sogi_t, word offsets: 0 k, 2 b0, 4 a1, 6 a2, 8 c, 10 c2, 12 u1, 14 u2,
; 16 al1, 18 al2, 20 be1, 22 be2. Stack frame: X:(SP) C10, X:(SP-2) u,
; X:(SP-4) wt, X:(SP-6) 2k wT, X:(SP-8) (wT)^2.

        .text
sogi_step_asm:
        lsra    R2                      ; word address
        adda    #10,SP
        move.l  C10,X:(SP)
        move.l  A10,X:(SP-2)            ; u
        move.l  B10,X:(SP-4)            ; wt

; ---- coefficients (see sogi.c) ----
        move.l  X:(R2),A                ; k, Q30
        tfr     B,Y                     ; Y = wT
        mpy32   A,Y,A                   ; k wT, Q30
        asll.l  #2,A                    ; A = 2k wT, Q31
        move.l  A10,X:(SP-6)
        tfr     Y,B
        mpy32   B,Y,B                   ; B = (wT)^2, Q31
        move.l  B10,X:(SP-8)
        add     B,A
        asrr.l  #2,A                    ; A = e = (2k wT + (wT)^2) / 4

        tfr     A,Y                     ; Y = e
        mpy32   A,Y,B                   ; e^2
        asrr.l  #1,B
        tfr     A,C
        asrr.l  #1,C
        sub     C,B                     ; e^2 / 2 - e / 2
        move.l  #$40000000,C
        add     C,B                     ; B = q0 = 1 - e + e^2, Q30

        tfr     B,C                     ; C = q0
        mpy32   C,Y,A                   ; e q0
        add     C,A                     ; A = t = (1 + e) q0
        move.l  #$40000000,B
        sub     A,B
        move.l  #$40000000,A
        add     A,B                     ; B = m = 2 - t, Q30
        mpy32   B,C,A                   ; q0 m, Q29
        asll.l  #1,A                    ; A = q = 1 / (1 + e), Q30

        tfr     A,Y                     ; Y = q
        move.l  X:(SP-6),C              ; 2k wT
        mpy32   C,Y,B
        asrr.l  #2,B                    ; B = b0 = 2k wT q / 4, Q30
        move.l  B10,X:(R2+2)

        move.l  X:(SP-8),A              ; (wT)^2
        asrr.l  #2,A
        move.l  #$7FFFFFFF,C
        sub     A,C                     ; 2 - (wT)^2 / 2, Q30
        mpy32   C,Y,A
        asll.l  #1,A                    ; a1, Q30
        move.l  A10,X:(R2+4)

        tfr     B,A
        asll.l  #1,A
        move.l  #$40000000,C
        sub     C,A                     ; a2 = 2 b0 - 1
        move.l  A10,X:(R2+6)

        move.l  X:(SP-4),Y              ; wT
        mpy32   B,Y,A                   ; c2 = b0 wT, Q30
        move.l  A10,X:(R2+10)
        asrr.l  #1,A                    ; c = b0 wT / 2
        move.l  A10,X:(R2+8)

; ---- alpha = 2 (b0 (u - u2) + a1 al1 + a2 al2) ----
        move.l  X:(SP-2),A              ; u
        move.l  X:(R2+14),C             ; u2
        sub     C,A
        mpy32   A,B,C                   ; b0 (u - u2)
        move.l  X:(R2+4),A
        move.l  X:(R2+16),Y
        mac32   A,Y,C                   ; + a1 al1
        move.l  X:(R2+6),A
        move.l  X:(R2+18),Y
        mac32   A,Y,C                   ; + a2 al2
        asll.l  #1,C                    ; C = alpha

; ---- beta = 2 (c (u + u2) + c2 u1 + a1 be1 + a2 be2) ----
        move.l  X:(SP-2),A              ; u
        move.l  X:(R2+14),B             ; u2
        add     B,A
        move.l  X:(R2+8),Y
        mpy32   A,Y,B                   ; c (u + u2)
        move.l  X:(R2+10),A
        move.l  X:(R2+12),Y
        mac32   A,Y,B                   ; + c2 u1
        move.l  X:(R2+4),A
        move.l  X:(R2+20),Y
        mac32   A,Y,B                   ; + a1 be1
        move.l  X:(R2+6),A
        move.l  X:(R2+22),Y
        mac32   A,Y,B                   ; + a2 be2
        asll.l  #1,B                    ; B = beta

; ---- delay lines ----
        move.l  X:(R2+12),A
        move.l  A10,X:(R2+14)           ; u2 = u1
        move.l  X:(SP-2),A
        move.l  A10,X:(R2+12)           ; u1 = u
        move.l  X:(R2+16),A
        move.l  A10,X:(R2+18)           ; al2 = al1
        move.l  C10,X:(R2+16)           ; al1 = alpha
        move.l  X:(R2+20),A
        move.l  A10,X:(R2+22)           ; be2 = be1
        move.l  B10,X:(R2+20)           ; be1 = beta

        move.l  X:(SP),C
        suba    #10,SP
        rts
