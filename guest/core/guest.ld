/* Two parts: what can be run and never changes, and everything else. The loader gives them different protection, so
   they share no page of the console (0x4000). Whatever needs an address filled in must be in the second part. */
SECTIONS {
    . = 0;
    .code : { *(.text .text.*) *(.rodata .rodata.*) }
    . = ALIGN(0x4000);
    .work : { *(.got .got.*) *(.data .data.*) *(.data.rel.ro .data.rel.ro.*) }
    .rela.dyn : { *(.rela.*) }
    /* what the linker insists on making, unused */
    .dynstr : { *(.dynstr) }
    .gnu.hash : { *(.gnu.hash) }
    .dynsym : { *(.dynsym) }
    .hash : { *(.hash) }
    .dynamic : { *(.dynamic) }
    .bss : { *(COMMON .bss .bss.*) }
    .symtab : { *(.symtab) } .strtab : { *(.strtab) } .shstrtab : { *(.shstrtab) }
    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
