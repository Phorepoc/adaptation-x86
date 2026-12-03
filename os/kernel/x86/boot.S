// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later
/* boot.S -- Phorepoc i686 bring-up: the Multiboot (v1) entry.
 *
 * GRUB or QEMU's -kernel loader enters here in 32-bit protected mode, paging off, flat segments, EBX = the
 * Multiboot info. Load a known GDT (flat ring-0 code/data), mask the legacy PICs, set a boot stack and call
 * kmain (xboot.cpp), which builds the kernel's address space and enters _E32Startup.
 */
.set MB_MAGIC, 0x1BADB002
.set MB_FLAGS, 0x00000003          /* page-align modules, memory info */

.section .multiboot, "a"
.align 4
    .long MB_MAGIC
    .long MB_FLAGS
    .long -(MB_MAGIC + MB_FLAGS)

.section .text
.global _start
.code32
_start:
    cli
    lgdt boot_gdtr
    ljmp $0x08, $1f
1:  mov  $0x10, %ax
    mov  %ax, %ds
    mov  %ax, %es
    mov  %ax, %ss
    mov  %ax, %fs
    mov  %ax, %gs
    mov  $boot_stack_top, %esp
    /* the legacy 8259s: remap to 0x30-0x3F (off the CPU exceptions) and mask every line */
    mov  $0x11, %al
    out  %al, $0x20
    out  %al, $0xA0
    mov  $0x30, %al
    out  %al, $0x21
    mov  $0x38, %al
    out  %al, $0xA1
    mov  $0x04, %al
    out  %al, $0x21
    mov  $0x02, %al
    out  %al, $0xA1
    mov  $0x01, %al
    out  %al, $0x21
    out  %al, $0xA1
    mov  $0xFF, %al
    out  %al, $0x21
    out  %al, $0xA1
    push %ebx
    call kmain
2:  hlt
    jmp  2b

.section .rodata
.align 8
boot_gdt:
    .quad 0
    .quad 0x00CF9A000000FFFF        /* 0x08: ring-0 code, flat */
    .quad 0x00CF92000000FFFF        /* 0x10: ring-0 data, flat */
boot_gdtr:
    .word boot_gdtr - boot_gdt - 1
    .long boot_gdt

.section .bss
.align 16
boot_stack: .skip 16384
boot_stack_top:

.section .note.GNU-stack,"",@progbits
