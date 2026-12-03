// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_fb.cpp -- the IA-32 board's framebuffer discovery, for xk_display.cpp (the amd64 board's display HAL).
// The amd64 image boots through GRUB's multiboot2 framebuffer tag; this image is loaded as Multiboot v1 by QEMU's
// -kernel, which sets no video mode. So the board finds the Bochs VBE adapter itself (QEMU std-vga, PCI 1234:1111;
// VirtualBox VBoxVGA, 80ee:beef): its linear framebuffer is BAR0, and the DISPI registers (0x1CE/0x1CF) set a
// 32 bpp mode. The result goes into the super page words the display HAL reads (xk_board.h KXkSuperFb*).
// Also here: the parts of the amd64 board the display HAL uses that this board does not have -- no VMware SVGA
// device (XkSvga* answer "none") and XkTscPerMs (the TSC rate xk_variant.cpp measures).
#include <kernel/kern_priv.h>
#include "xk_board.h"

TUint32 XkTscPerMs;

TBool XkSvgaProbe()																	{ return EFalse; }
TBool XkSvgaSetMode(TInt, TInt, TInt&, TUint32&, TUint32)							{ return EFalse; }
TBool XkSvgaUpdate(TInt, TInt, TInt, TInt)											{ return EFalse; }
void XkSvgaStats(TUint32& aSent, TUint32& aDropped, TUint32& aFullWaits, TBool& aDrained)
	{ aSent = aDropped = aFullWaits = 0; aDrained = ETrue; }

static inline void Outl(TUint16 aPort, TUint32 aVal)	{ __asm__ __volatile__("out dx, eax" : : "d"(aPort), "a"(aVal)); }
static inline TUint32 Inl(TUint16 aPort)				{ TUint32 v; __asm__ __volatile__("in eax, dx" : "=a"(v) : "d"(aPort)); return v; }
static inline void Outw(TUint16 aPort, TUint16 aVal)	{ __asm__ __volatile__("out dx, ax" : : "d"(aPort), "a"(aVal)); }
static inline TUint16 Inw(TUint16 aPort)				{ TUint16 v; __asm__ __volatile__("in ax, dx" : "=a"(v) : "d"(aPort)); return v; }
static TUint32 PciRead(TInt aBus, TInt aDev, TInt aFn, TInt aReg)
	{ Outl(0xCF8, 0x80000000u | (aBus << 16) | (aDev << 11) | (aFn << 8) | (aReg & 0xFC)); return Inl(0xCFC); }
static TUint16 Dispi(TInt aIndex)				{ Outw(0x1CE, (TUint16)aIndex); return Inw(0x1CF); }
static void Dispi(TInt aIndex, TInt aVal)		{ Outw(0x1CE, (TUint16)aIndex); Outw(0x1CF, (TUint16)aVal); }

#ifndef XK_FB_W
#define XK_FB_W 1024
#endif
#ifndef XK_FB_H
#define XK_FB_H 768
#endif

void XkFindFramebuffer()
	{
	TInt* w = TheSuperPage().iReserved;
	w[KXkSuperFbPhys] = 0;
	TUint32 bar = 0;
	for (TInt dev = 0; dev < 32 && !bar; ++dev)
		{
		const TUint32 id = PciRead(0, dev, 0, 0);
		if (id == 0x11111234u || id == 0xbeef80eeu)
			bar = PciRead(0, dev, 0, 0x10) & ~0xFu;
		}
	const TUint16 dispi = Dispi(0);
	if (!bar || dispi < 0xB0C0 || dispi > 0xB0CF)
		{
		Kern::Printf("[fb] no Bochs VBE adapter (bar %08x, DISPI id %04x): VGA text", bar, dispi);
		return;
		}
	Dispi(4, 0);
	Dispi(1, XK_FB_W);
	Dispi(2, XK_FB_H);
	Dispi(3, 32);
	Dispi(6, XK_FB_W);
	Dispi(7, XK_FB_H);
	Dispi(8, 0);
	Dispi(9, 0);
	Dispi(4, 0x41);					// enabled | linear framebuffer
	w[KXkSuperFbPhys] = bar;
	w[KXkSuperFbPitch] = Dispi(1) * 4;
	w[KXkSuperFbWidth] = Dispi(1);
	w[KXkSuperFbHeight] = Dispi(2);
	w[KXkSuperFbFormat] = 32 | (1 << 8);
	Kern::Printf("[fb] Bochs VBE %04x: %dx%dx32 at %08x", dispi, w[KXkSuperFbWidth], w[KXkSuperFbHeight], bar);
	}
