    .section .rodata
    .globl chanclaRoots, chanclaRootsEnd
    .balign 16
chanclaRoots:
    .incbin CHANCLA_ROOTS
chanclaRootsEnd:
    .byte 0
    .section .note.GNU-stack,"",@progbits
