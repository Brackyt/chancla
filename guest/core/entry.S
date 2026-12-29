# The ways into our code. Each one lets the game's own routine do its work first, with everything it was given, then
# calls ours with the first two arguments and the result, and returns what the game's routine returned.
# Before each stands a Marker (link.h).
    .text

    .macro ENTRY name, cell, ours
    .globl \name
    .type \name, @function
    .balign 16
    .ascii "SLIPPER!"
    .quad chancla_link - \name
\name:
    pushq %rbp
    movq %rsp, %rbp
    pushq %rdi
    pushq %rsi
    lock incq chancla_link + 16 + 24 * \cell + 16(%rip)
    lock incq chancla_link + 16 + 24 * \cell + 8(%rip)
    callq *(chancla_link + 16 + 24 * \cell)(%rip)
    subq $48, %rsp
    movq %rax, (%rsp)
    movq %rdx, 8(%rsp)
    movaps %xmm0, 16(%rsp)
    movaps %xmm1, 32(%rsp)
    movq -8(%rbp), %rdi
    movq -16(%rbp), %rsi
    movq %rax, %rdx
    callq \ours
    movq (%rsp), %rax
    movq 8(%rsp), %rdx
    movaps 16(%rsp), %xmm0
    movaps 32(%rsp), %xmm1
    lock decq chancla_link + 16 + 24 * \cell + 16(%rip)
    leave
    retq
    .size \name, . - \name
    .endm

# A call inside a native, of the routine that takes the game's lock: taking it comes first, so it is held in ours.
    ENTRY chancla_enter_frame, 0, chancla_after_script
    ENTRY chancla_enter_render, 1, chancla_after_render
    ENTRY chancla_enter_pad, 2, chancla_after_pad
    ENTRY chancla_enter_script, 3, chancla_after_script
