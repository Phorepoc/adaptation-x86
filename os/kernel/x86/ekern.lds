/* Copyright The Phorepoc Authors
 * SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later
 *
 * ekern.lds -- Phorepoc i686: ONE Multiboot ELF holding
 *   - the throw-away LOW boot stub (boot.S + xboot.cpp), identity-addressed at 1 MiB, and
 *   - the EKA2 kernel image at the flexible memory model's NATIVE linear addresses
 *     (include/memmodel/epoc/flexible/x86/mmboot.h): "ROM" at KRomLinearBase 0x80000000, kernel .data/.bss at
 *     KKernelDataBase 0xC8000000 (its load image kept inside the ROM; the bootstrap copies it out).
 * The loader loads by physical (LMA) address; xboot.cpp builds the page tables that make the VMAs true.
 */
ENTRY(_start)

MEMORY
	{
	LOW   (rwx) : ORIGIN = 0x00100000, LENGTH = 1M
	ROMP  (rwx) : ORIGIN = 0x00200000, LENGTH = 30M
	ROMV  (rx)  : ORIGIN = 0x80000000, LENGTH = 30M
	DATV  (rw)  : ORIGIN = 0xC8000000, LENGTH = 64M
	}

SECTIONS
	{
	.boot :
		{
		KEEP(*(.multiboot))
		*boot.o(.text .text.* .rodata .rodata.* .data .data.*)
		*xboot.o(.text .text.* .rodata .rodata.* .data .data.*)
		} >LOW
	.boot.bss (NOLOAD) :
		{
		*boot.o(.bss .bss.* COMMON)
		*xboot.o(.bss .bss.* COMMON)
		} >LOW

	.romhdr : ALIGN(0x1000)
		{
		__rom_lin = .;
		BYTE(0)
		. = __rom_lin + 0x1000;
		} >ROMV AT>ROMP
	__rom_phys = LOADADDR(.romhdr);

	.text ALIGN(0x1000) : AT(__rom_phys + (ADDR(.text) - __rom_lin))
		{
		__code_base = .;
		*(.text .text.*)
		. = ALIGN(0x1000);
		__utext_base = .;			/* ring-3 XIP code: the ROM secondary (board/xk_minisec.cpp) */
		*(.utext)
		__utext_end = .;
		} >ROMV
	.rodata ALIGN(32) : AT(__rom_phys + (ADDR(.rodata) - __rom_lin))
		{
		*(.rodata .rodata.*)
		*(.data.rel.ro .data.rel.ro.*)
		. = ALIGN(4);
		__CTOR_LIST__ = .;				/* win32crt.h constructStatics: [0] = -1, then the constructors, 0 */
		LONG(-1)
		KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
		KEEP(*(.init_array))
		KEEP(*(.ctors))
		LONG(0)
		__DTOR_LIST__ = .;
		LONG(-1)
		LONG(0)
		. = ALIGN(0x1000);
		} >ROMV
	__code_end = .;
	__data_load = .;

	.data 0xC8000000 : AT(__rom_phys + (__data_load - __rom_lin))
		{
		__data_run = .;
		*(.data .data.*)
		. = ALIGN(4);
		__data_run_end = .;
		} >DATV
	__data_size = __data_run_end - __data_run;

	.bss (NOLOAD) : ALIGN(4)
		{
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(0x1000);
		__bss_end = .;
		} >DATV
	__svdata_size = __bss_end - __data_run;
	/* the ROM section (board/xk_uimage.S: pdk rombuild.py --section 0x80400000, or one zero word) */
	.uimage 0x80400000 : AT(__rom_phys + 0x400000)
		{
		__uimage_base = .;
		KEEP(*(.uimage))
		. = ALIGN(0x1000);
		__uimage_end = .;
		}									/* (no region: a full UI ROM section is far bigger than ROMV) */
	ASSERT(__data_load + SIZEOF(.data) <= 0x80400000, "the kernel image reaches the ROM section")
	__rom_size = __uimage_end - __rom_lin;

	/DISCARD/ : { *(.note*) *(.comment) *(.eh_frame*) }
	}
