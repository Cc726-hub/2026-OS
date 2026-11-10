#include "platform.h"

OUTPUT_ARCH(riscv)
ENTRY(_entry)

PHDRS
{
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    . = KERNEL_BASE;
    _kernel_start = .;

    .text : {
        KEEP(*(.text.entry))
        *(.text .text.*)
        . = ALIGN(4096);
        KEEP(*(.trampoline))
        . = ALIGN(4096);
    } :text
    ASSERT(user_return_end - trampoline <= 4096, "trampoline exceeds one page")

    . = ALIGN(4096);
    text_end = .;
    .rodata : {
        *(.rodata .rodata.*)
    } :text

    . = ALIGN(4096);
    rodata_end = .;
    .data : {
        PROVIDE(__global_pointer$ = . + 0x800);
        *(.data .data.*)
        *(.sdata .sdata.*)
    } :data

    . = ALIGN(16);
    _stack_start = .;
    .stack (NOLOAD) : {
        *(.bss.stack)
    } :data
    _stack_end = .;

    . = ALIGN(16);
    _bss_start = .;
    .bss (NOLOAD) : {
        *(.bss .bss.*)
        *(.sbss .sbss.*)
        *(COMMON)
    } :data
    . = ALIGN(8);
    _bss_end = .;

    . = ALIGN(4096);
    _kernel_end = .;
    kernel_end = .;
    KERNEL_IMAGE_SIZE = ABSOLUTE(kernel_end - _kernel_start);

    /DISCARD/ : {
        *(.eh_frame)
        *(.comment)
        *(.note .note.*)
    }
}
