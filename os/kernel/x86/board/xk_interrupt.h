/* Copyright The Phorepoc Authors
 * SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later */

// xk_interrupt.h -- the amd64 board's Interrupt::Bind/Enable surface (its xk_interrupt.cpp), over this board's
// nanokernel NIrq layer: ISA irq n = IOAPIC pin n (QEMU's MADT has the usual identity map for 1 and 12),
// vector KXkIrqBase + n, edge triggered -- as the tick and the keyboard always were on this board.
#ifndef XK_INTERRUPT_H
#define XK_INTERRUPT_H
#include <kernel/kern_priv.h>

const TInt EXkIrqKeyboard = 1;
const TInt EXkIrqMouse    = 12;
const TInt KXkIrqBase     = 0x30;				// xk_variant.cpp KIrqBaseVector

inline TInt XkIsaToGsi(TInt aId)				{ return aId; }
// XkInterrupt::Bind(EXkIrqPciRouted | n): ISA pin n carrying a PCI device's interrupt (its config line 0x3C, BIOS-routed):
// level triggered, active low and shared, as PCI is (the amd64 board's EX64IrqPciRouted)
const TInt EXkIrqPciRouted = 0x40;

namespace XkInterrupt
	{
	inline TInt Bind(TInt aId, void (*aIsr)(TAny*), TAny* aPtr)
		{
		const TBool pci = (aId & EXkIrqPciRouted) != 0;
		aId &= ~EXkIrqPciRouted;
		TInt r = NKern::InterruptInit(aId, pci ? (NKern::EIrqInit_LevelLow | NKern::EIrqInit_Shared) : NKern::EIrqInit_RisingEdge,
									  KXkIrqBase + aId, aId);
		return r < 0 ? r : NKern::InterruptBind(aId, aIsr, aPtr, 0, 0);
		}
	inline TInt Enable(TInt aHandle)			{ return NKern::InterruptEnable(aHandle); }
	}
#endif
