# For Chancla-update-test.elf: the list and the file of a release that there is not.
    .section .rodata
    .globl chanclaList, chanclaListEnd, chanclaNewer, chanclaNewerEnd
chanclaList:
    .incbin "newer.json"
chanclaListEnd:
    .balign 16
chanclaNewer:
    .incbin "newer.elf"
chanclaNewerEnd:
    .byte 0
    .section .note.GNU-stack,"",@progbits
