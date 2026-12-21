#include "config.h"

ENTRY(_start)

/* ELF segment flags describe the image; MMU descriptors set runtime permissions. */
PHDRS {
    text PT_LOAD FLAGS(5);   /* R-X */
    rodata PT_LOAD FLAGS(4); /* R-- */
    data PT_LOAD FLAGS(6);   /* RW- */
}

SECTIONS
{
    /* Linked high; the raw image is loaded at PA_KERNEL_LOAD_BASE. */
    . = KERNEL_BASE;
    .text.boot : ALIGN(0x10) {
        KEEP(*(.text.boot))
    } :text

    .text : ALIGN(0x10) {
        *(.text .text.*)
    } :text

    .rodata : ALIGN(0x10) {
        *(.rodata .rodata.*)
    } :rodata

    .data : ALIGN(0x10) {
        *(.data .data.*)
    } :data
    PROVIDE(KERNEL_END = .);

    . = ALIGN(0x10);
    PROVIDE(SYSTEM_RESERVED_BASE = .);

    /* Zeroed at boot; neither BSS nor the tables occupy raw image payload. */
    .bss (NOLOAD) : {
        PROVIDE(BSS_BASE  = .);
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(0x10);
        PROVIDE(BSS_END = .);
    } :data

    /* Four separate 4 KiB-aligned pages: three kernel tables and an empty root. */
    .page_tables ALIGN(PAGE_SIZE) (NOLOAD) : {
        PROVIDE(TABLE_CLEAN_DEST = .);
        PROVIDE(KERNEL_PGD = .);
        . += PAGE_SIZE;
        PROVIDE(KERNEL_PUD = .);
        . += PAGE_SIZE;
        PROVIDE(KERNEL_PMD = .);
        . += PAGE_SIZE;
        PROVIDE(EMPTY_PGD = .);
        . += PAGE_SIZE;
        PROVIDE(TABLE_CLEAN_END = .);
        PROVIDE(TABLE_CLEAN_SIZE = ABSOLUTE(TABLE_CLEAN_END - TABLE_CLEAN_DEST));
    } :data

    .startup_heap ALIGN(CONFIG_SIMPLE_ALLOCATOR_ALIGNMENT) (NOLOAD) : {
        PROVIDE(SIMPLE_HEAP_BEGIN = .);
        . += CONFIG_SIMPLE_ALLOCATOR_SIZE;
        . = ALIGN(CONFIG_SIMPLE_ALLOCATOR_ALIGNMENT);
        PROVIDE(SIMPLE_HEAP_END = .);
    } :data

    ASSERT(. <= KERNEL_LINEAR_BASE + PA_DEVICE_BASE, "Kernel reservation exceeds mapped RAM")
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
