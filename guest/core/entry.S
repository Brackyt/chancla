# The ways into our code. Each one lets the game's own routine do its work first, with everything it was given, then
# calls ours with the first two arguments, the result and the third argument, and returns what the game's routine returned.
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
    pushq %rdx
    pushq %rdx
    lock incq chancla_link + \cell + 16(%rip)
    lock incq chancla_link + \cell + 8(%rip)
    callq *(chancla_link + \cell)(%rip)
    subq $48, %rsp
    movq %rax, (%rsp)
    movq %rdx, 8(%rsp)
    movaps %xmm0, 16(%rsp)
    movaps %xmm1, 32(%rsp)
    movq -8(%rbp), %rdi
    movq -16(%rbp), %rsi
    movq -24(%rbp), %rcx
    movq %rax, %rdx
    callq \ours
    movq (%rsp), %rax
    movq 8(%rsp), %rdx
    movaps 16(%rsp), %xmm0
    movaps 32(%rsp), %xmm1
    lock decq chancla_link + \cell + 16(%rip)
    leave
    retq
    .size \name, . - \name
    .endm

# A call inside a native, of the routine that takes the game's lock: taking it comes first, so it is held in ours.
    ENTRY chancla_enter_frame, 16, chancla_after_script
    ENTRY chancla_enter_render, 40, chancla_after_render
    ENTRY chancla_enter_pad, 64, chancla_after_pad
    ENTRY chancla_enter_script, 88, chancla_after_script
# A jump at the end of a native, to the routine that drops the game's lock. What the native answers is still in %rdx.
    ENTRY chancla_enter_law, 264, chancla_after_law
