// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_entry.cpp -- Phorepoc i686 kernel image: the C++ entry boot.S calls. Stage 1: prove C++ runs in the 32-bit
// image (serial print of the Multiboot magic) before the 32-bit bootstrap (page tables, super page, ROM) exists.

typedef unsigned int TUint32;

static inline void Outb(unsigned short aPort, unsigned char aVal) { __asm__ volatile("out %1, %0" : : "a"(aVal), "Nd"(aPort)); }
static inline unsigned char Inb(unsigned short aPort) { unsigned char v; __asm__ volatile("in %0, %1" : "=a"(v) : "Nd"(aPort)); return v; }

static void Putc(char c) { while (!(Inb(0x3FD) & 0x20)) {} Outb(0x3F8, (unsigned char)c); }
static void Puts(const char* s) { while (*s) Putc(*s++); }
static void PutHex(TUint32 v) { for (int i = 28; i >= 0; i -= 4) Putc("0123456789ABCDEF"[(v >> i) & 15]); }

extern "C" void XK_i686Main(TUint32 aMagic, TUint32 aInfo)
	{
	Puts("xk_entry: C++ up, multiboot magic=");
	PutHex(aMagic);
	Puts(" info=");
	PutHex(aInfo);
	Puts("\r\n");
	}
