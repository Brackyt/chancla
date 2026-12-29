    .section .rodata
    .globl chanclaGuest, chanclaGuestEnd
    .balign 16
chanclaGuest:
    .incbin CHANCLA_GUEST
chanclaGuestEnd:
    .byte 0
    .section .note.GNU-stack,"",@progbits
