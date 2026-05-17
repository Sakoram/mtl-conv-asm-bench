.section .rodata
.align 64
be10_to_ple_permute_tbl_512:
    .byte 1, 0, 6, 5, 11, 10, 16, 15, 21, 20, 26, 25, 31, 30, 36, 35
    .byte 3, 2, 8, 7, 13, 12, 18, 17, 23, 22, 28, 27, 33, 32, 38, 37
    .byte 2, 1, 4, 3, 7, 6, 9, 8, 12, 11, 14, 13, 17, 16, 19, 18
    .byte 22, 21, 24, 23, 27, 26, 29, 28, 32, 31, 34, 33, 37, 36, 39, 38
.align 64
be10_to_ple_srlv_tbl_512:
    .short 6, 6, 6, 6, 6, 6, 6, 6
    .short 2, 2, 2, 2, 2, 2, 2, 2
    .short 4, 0, 4, 0, 4, 0, 4, 0
    .short 4, 0, 4, 0, 4, 0, 4, 0
.align 64
be10_to_ple_and_tbl_512:
    .short 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF
    .short 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF
    .short 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF
    .short 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF, 0x03FF

.section .text
.globl st20_rfc4175_422be10_to_yuv422p10le_handasm
.type st20_rfc4175_422be10_to_yuv422p10le_handasm, @function
.p2align 5
st20_rfc4175_422be10_to_yuv422p10le_handasm:
    push %rbp
    mov %rsp, %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    mov %r8, %rax
    imul %r9, %rax
    shr $1, %rax
    vmovdqa64 be10_to_ple_permute_tbl_512(%rip), %zmm31
    vmovdqa64 be10_to_ple_srlv_tbl_512(%rip), %zmm30
    vmovdqa64 be10_to_ple_and_tbl_512(%rip), %zmm29
    mov $0xFFFFFFFFFF, %r10
    kmovq %r10, %k1
    cmp $32, %rax
    jl .Ltail
.p2align 5
.Loop32:
    vmovdqu8 0(%rdi), %zmm0{%k1}{z}
    vmovdqu8 40(%rdi), %zmm1{%k1}{z}
    vmovdqu8 80(%rdi), %zmm2{%k1}{z}
    vmovdqu8 120(%rdi), %zmm3{%k1}{z}
    
    vpermb %zmm0, %zmm31, %zmm0
    vpermb %zmm1, %zmm31, %zmm1
    vpermb %zmm2, %zmm31, %zmm2
    vpermb %zmm3, %zmm31, %zmm3
    
    vpsrlvw %zmm30, %zmm0, %zmm0
    vpsrlvw %zmm30, %zmm1, %zmm1
    vpsrlvw %zmm30, %zmm2, %zmm2
    vpsrlvw %zmm30, %zmm3, %zmm3
    
    vpandq %zmm29, %zmm0, %zmm0
    vpandq %zmm29, %zmm1, %zmm1
    vpandq %zmm29, %zmm2, %zmm2
    vpandq %zmm29, %zmm3, %zmm3

    vshufi32x4 $0xEE, %zmm1, %zmm0, %zmm4
    vshufi32x4 $0xEE, %zmm3, %zmm2, %zmm5
    vmovntdq %zmm4, 0(%rsi)
    vmovntdq %zmm5, 64(%rsi)

    vshufi32x4 $0x44, %zmm1, %zmm0, %zmm4
    vshufi32x4 $0x44, %zmm3, %zmm2, %zmm5 
    vshufi32x4 $0x88, %zmm5, %zmm4, %zmm6
    vmovntdq %zmm6, (%rdx)

    vshufi32x4 $0xDD, %zmm5, %zmm4, %zmm7
    vmovntdq %zmm7, (%rcx)

    add $160, %rdi
    add $128, %rsi
    add $64, %rdx
    add $64, %rcx
    sub $32, %rax
    cmp $32, %rax
    jge .Loop32
    sfence
.Ltail:
    test %rax, %rax
    jz .Ldone
.Ltail_loop:
    movzbq 0(%rdi), %r10
    movzbq 1(%rdi), %r11
    shl $2, %r10
    mov %r11, %r12
    shr $6, %r12
    or %r12, %r10
    mov %r10w, (%rdx)
    mov %r11, %r10
    and $0x3F, %r10
    shl $4, %r10
    movzbq 2(%rdi), %r11
    mov %r11, %r12
    shr $4, %r12
    or %r12, %r10
    mov %r10w, (%rsi)
    mov %r11, %r10
    and $0x0F, %r10
    shl $6, %r10
    movzbq 3(%rdi), %r11
    mov %r11, %r12
    shr $2, %r12
    or %r12, %r10
    mov %r10w, (%rcx)
    mov %r11, %r10
    and $0x03, %r10
    shl $8, %r10
    movzbq 4(%rdi), %r11
    or %r11, %r10
    mov %r10w, 2(%rsi)
    add $5, %rdi
    add $4, %rsi
    add $2, %rdx
    add $2, %rcx
    dec %rax
    jnz .Ltail_loop
.Ldone:
    vzeroupper
    xor %eax, %eax
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
