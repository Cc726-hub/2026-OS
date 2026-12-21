# Test-only integer context checks; no floating point/vector instructions.
#if LAB4_TEST
#include <uapi/syscall.h>
#include <uapi/syscall.h>
.section .text
.global user_register_test
.macro fill
    li ra, 257
    li gp, 259
    li tp, 260
    li t0, 261
    li t1, 262
    li t2, 263
    li s0, 264
    li s1, 265
    li a0, 266
    li a1, 267
    li a2, 268
    li a3, 269
    li a4, 270
    li a5, 271
    li a6, 272
    li a7, 273
    li s2, 274
    li s3, 275
    li s4, 276
    li s5, 277
    li s6, 278
    li s7, 279
    li s8, 280
    li s9, 281
    li s10, 282
    li s11, 283
    li t3, 284
    li t4, 285
    li t5, 286
    mv t6, sp
.endm
.macro snapshot
    sd zero, 0(sp)
    sd ra, 8(sp)
    sd sp, 16(sp)
    sd gp, 24(sp)
    sd tp, 32(sp)
    sd t0, 40(sp)
    sd t1, 48(sp)
    sd t2, 56(sp)
    sd s0, 64(sp)
    sd s1, 72(sp)
    sd a0, 80(sp)
    sd a1, 88(sp)
    sd a2, 96(sp)
    sd a3, 104(sp)
    sd a4, 112(sp)
    sd a5, 120(sp)
    sd a6, 128(sp)
    sd a7, 136(sp)
    sd s2, 144(sp)
    sd s3, 152(sp)
    sd s4, 160(sp)
    sd s5, 168(sp)
    sd s6, 176(sp)
    sd s7, 184(sp)
    sd s8, 192(sp)
    sd s9, 200(sp)
    sd s10, 208(sp)
    sd s11, 216(sp)
    sd t3, 224(sp)
    sd t4, 232(sp)
    sd t5, 240(sp)
    sd t6, 248(sp)
.endm
user_register_test:
    addi sp, sp, -384
    sd ra, 256(sp)
    sd gp, 264(sp)
    sd tp, 272(sp)
    sd s0, 280(sp)
    sd s1, 288(sp)
    sd s2, 296(sp)
    sd s3, 304(sp)
    sd s4, 312(sp)
    sd s5, 320(sp)
    sd s6, 328(sp)
    sd s7, 336(sp)
    sd s8, 344(sp)
    sd s9, 352(sp)
    sd s10, 360(sp)
    sd s11, 368(sp)
    fill
    li a7, 0x7001
    ecall
    snapshot
    li a0, 0
    j .Lcheck
.Ltimer:
    rdtime t0
    li t1, 10000000
    add t0, t0, t1
    sd t0, 376(sp)
    fill
.Lwait:
    rdtime t0
    ld t1, 376(sp)
    bltu t0, t1, .Lwait
    snapshot
    li a0, 1
.Lcheck:
    li t0, 1
.Lnext:
    li t2, 0x100
    add t2, t2, t0
    li t1, 2
    beq t0, t1, .Lstack
    li t1, 31
    beq t0, t1, .Lstack
    bnez a0, .Ltimer_expected
    li t1, 10
    beq t0, t1, .Lresult
    li t1, 17
    bne t0, t1, .Lcompare
    li t2, 0x7001
    j .Lcompare
.Lresult:
    li t2, E_NOSYS
    j .Lcompare
.Lstack:
    mv t2, sp
    j .Lcompare
.Ltimer_expected:
    li t1, 5
    beq t0, t1, .Ladvance
    li t1, 6
    beq t0, t1, .Ladvance
.Lcompare:
    slli t1, t0, 3
    add t1, t1, sp
    ld t3, 0(t1)
    bne t3, t2, .Lfail
.Ladvance:
    addi t0, t0, 1
    li t1, 32
    bne t0, t1, .Lnext
    beqz a0, .Ltimer
    li a0, 0
    j .Lrestore
.Lfail:
    li a0, 1
.Lrestore:
    ld ra, 256(sp)
    ld gp, 264(sp)
    ld tp, 272(sp)
    ld s0, 280(sp)
    ld s1, 288(sp)
    ld s2, 296(sp)
    ld s3, 304(sp)
    ld s4, 312(sp)
    ld s5, 320(sp)
    ld s6, 328(sp)
    ld s7, 336(sp)
    ld s8, 344(sp)
    ld s9, 352(sp)
    ld s10, 360(sp)
    ld s11, 368(sp)
    addi sp, sp, 384
    ret
#endif
