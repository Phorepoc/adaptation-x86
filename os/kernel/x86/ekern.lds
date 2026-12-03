/* Copyright The Phorepoc Authors
 * SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later
 * ekern.lds -- i686 link: loaded and run at 1 MiB, identity (paging off at entry). */
ENTRY(_start)
SECTIONS
{
  . = 0x100000;
  .text : { *(.multiboot) *(.text .text.*) }
  .rodata : ALIGN(4096) {
    *(.rodata .rodata.*)
    . = ALIGN(4); __CTOR_LIST__ = .; KEEP(*(.ctors)) KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)) LONG(0)
  }
  .data : ALIGN(4096) { *(.data .data.*) }
  .bss : ALIGN(4096) { *(.bss .bss.*) *(COMMON) }
  _end = .;
  /DISCARD/ : { *(.note*) *(.comment) *(.eh_frame*) }
}
