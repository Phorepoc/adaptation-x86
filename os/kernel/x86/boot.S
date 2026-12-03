// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later
/* boot.S -- Phorepoc i686 bring-up: the Multiboot (v1) entry.
 *
 * GRUB or QEMU's -kernel loader enters here in 32-bit protected mode, paging off, with flat segments.
 * Stage 1 of the i686 port: set up a boot stack, print a banner on COM1 (0x3F8), then call the C++ entry
 * XK_i686Main (board/xk_entry.cpp). If it returns, halt.
 */
.set MB_MAGIC, 0x1BADB002
.set MB_FLAGS, 0x00000003          /* page-align modules, memory map */

.section .multiboot, "a"
.align 4
    .long MB_MAGIC
    .long MB_FLAGS
    .long -(MB_MAGIC + MB_FLAGS)

.section .bss
.align 16
boot_stack: .skip 16384
boot_stack_top:

.section .text
.global _start
.code32
_start:
    cli
    mov  $boot_stack_top, %esp
    push %ebx                       /* multiboot info */
    push %eax                       /* multiboot magic */
    mov  $banner, %esi
1:  lodsb
    test %al, %al
    jz   2f
    mov  %al, %ah
    mov  $0x3FD, %dx                /* LSR: wait for THR empty */
3:  in   %dx, %al
    test $0x20, %al
    jz   3b
    mov  $0x3F8, %dx
    mov  %ah, %al
    out  %al, %dx
    jmp  1b
2:  call XK_i686Main
4:  hlt
    jmp  4b

.section .rodata
banner: .asciz "PHOREPOC i686 BOOT\r\n"
