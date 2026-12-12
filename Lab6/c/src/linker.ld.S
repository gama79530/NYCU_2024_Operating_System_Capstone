#include "config.h"
ENTRY(_start)

/* Program header definitions */
PHDRS {
    text PT_LOAD FLAGS(5);   /* R-X */
    rodata PT_LOAD FLAGS(4); /* R-- */
    data PT_LOAD FLAGS(6);   /* RW- */
}

SECTIONS
{
    /* Kernel load address */
    . = KERNEL_BASE;
    .text.boot : ALIGN(0x10) {KEEP(*(.text.boot))}    :text   /* Early boot code */
    .text      : ALIGN(0x10) {*(.text .text.*)}       :text   /* kernel main code */
    .rodata    : ALIGN(0x10) {*(.rodata .rodata.*)}   :rodata /* Read-only data */
    .data      : ALIGN(0x10) {*(.data .data.*)}       :data   /* Initialized data */
    PROVIDE(KERNEL_END = .);

    . = ALIGN(0x10);
    PROVIDE(SYSTEM_RESERVED_BASE = .);

    .bss (NOLOAD) : {
        PROVIDE(BSS_BASE  = .);
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(0x10);
        PROVIDE(BSS_END = .);
    } : data

    .page_tables ALIGN(PAGE_SIZE) (NOLOAD) : {                   /* Reserve 16 KiB for four 4 KiB page tables. */
        PROVIDE(TABLE_CLEAN_DEST = .);
        PROVIDE(KERNEL_PGD = .);
        . += PAGE_SIZE;
        PROVIDE(KERNEL_PUD = .);
        . += PAGE_SIZE;
        PROVIDE(KERNEL_PMD = .);
        . += PAGE_SIZE;
        PROVIDE(EMPTY_PGD = .);
        . += PAGE_SIZE;
        PROVIDE(TABLE_CLEAN_SIZE = ABSOLUTE(. - TABLE_CLEAN_DEST));
    } : data

    PROVIDE(SYSTEM_RESERVED_END = .);

    /DISCARD/ : {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}

PROVIDE(KERNEL_SIZE = KERNEL_END - KERNEL_BASE);
PROVIDE(BSS_SIZE = BSS_END - BSS_BASE);
PROVIDE(PA_EMPTY_PGD = EMPTY_PGD - KERNEL_LINEAR_BASE);