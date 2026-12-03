// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_keyboard.cpp -- the Phorepoc i686 board's PS/2 keyboard (i8042), interrupt-driven.
// The shape is the Syborg keyboard extension (adapt.Qemu baseport/syborg/keyboard/syborg_keyboard.cpp): bytes in,
// TRawEvent EKeyDown/EKeyUp through Kern::AddEvent, an EHalGroupKeyboard HAL entry. Its scancode table is used as
// is (recipes/kernel.sh cuts KConvertCode out of syborg_keyboard.h): it is indexed by PC scancode set 1, what an
// i8042 delivers in its default translated mode. Bit 7 = break (key up); the 0xE0 prefix of the grey keys is
// dropped (E0 48 = grey up = keypad 8/up).
// ISA irq 1 = IOAPIC pin 1 through the nanokernel's NIrq layer, as the tick (xk_variant.cpp). The ISR drains the
// controller into a ring and queues a DFC: Kern::AddEvent takes a DMutex and needs a thread.
#include <kernel/kern_priv.h>
#include <e32keys.h>

static const TUint8 KConvertCode[] =
#include "xk_kbdtable.inc"
;

static inline TUint8 Inb(TUint16 aPort)
	{ TUint8 v; __asm__ __volatile__("in al, dx" : "=a"(v) : "d"(aPort)); return v; }

static const TInt KKbdIrq = 1;
static const TInt KIrqBase = 0x30;				// xk_variant.cpp KIrqBaseVector
static const TInt KRingSize = 256;

static volatile TUint8 Ring[KRingSize];
static volatile TUint32 Head, Tail;
static TBool KbdOn = ETrue;
static TDfc* EventDfc;

static void Isr(TAny*)
	{
	while (Inb(0x64) & 0x01)
		{
		TUint8 b = Inb(0x60);
		if (Head - Tail < (TUint32)KRingSize)
			{ Ring[Head & (KRingSize-1)] = b; ++Head; }
		}
	EventDfc->Add();
	}

static void KeyByte(TUint8 b, TBool& aExtended)
	{
	if (b == 0xE0)
		{ aExtended = ETrue; return; }
	if (b == 0xE1 || b == 0xFA || b == 0xFE || b == 0x00 || b == 0xFF)
		{ aExtended = EFalse; return; }
	const TBool up = b & 0x80;
	const TUint code = b & 0x7F;
	aExtended = EFalse;
	if (!KbdOn || code >= sizeof(KConvertCode))
		return;
	TInt std = KConvertCode[code];
	if (std == EStdKeyNull)
		return;
	TRawEvent e;
	e.Set(up ? TRawEvent::EKeyUp : TRawEvent::EKeyDown, std, 0);
	Kern::AddEvent(e);
	}

static void DfcFn(TAny*)
	{
	static TBool extended = EFalse;
	while (Tail != Head)
		{
		TUint8 b = Ring[Tail & (KRingSize-1)];
		__e32_memory_barrier();
		++Tail;
		KeyByte(b, extended);
		}
	}

static TInt KeyboardHal(TAny*, TInt aFunction, TAny* a1, TAny*)
	{
	switch (aFunction)
		{
	case EKeyboardHalKeyboardInfo:
		{
		TPckgBuf<TKeyboardInfoV01> v;
		v().iKeyboardType = EKeyboard_Full;
		v().iDeviceKeys = 0;
		v().iAppsKeys = 0;
		Kern::InfoCopy(*(TDes8*)a1, v);
		return KErrNone;
		}
	case EKeyboardHalSetKeyboardState:
		KbdOn = a1 != NULL;
		return KErrNone;
	case EKeyboardHalKeyboardState:
		kumemput32(a1, &KbdOn, sizeof(TBool));
		return KErrNone;
	default:
		return KErrNotSupported;
		}
	}

// From the board extension's second init (xk_variant.cpp).
void XkStartKeyboard()
	{
	EventDfc = new TDfc(DfcFn, NULL, Kern::DfcQue0(), 1);
	while (Inb(0x64) & 0x01)					// stale bytes from the firmware
		Inb(0x60);
	TInt r = NKern::InterruptInit(KKbdIrq, NKern::EIrqInit_RisingEdge, KIrqBase + KKbdIrq, KKbdIrq);
	TInt h = r < 0 ? r : NKern::InterruptBind(KKbdIrq, Isr, 0, 0, 0);
	TInt e = h < 0 ? h : NKern::InterruptEnable(h);
	TInt hal = Kern::AddHalEntry(EHalGroupKeyboard, KeyboardHal, NULL);
	Kern::Printf("[i8042] keyboard irq init %d bind %d enable %d, AddHalEntry(EHalGroupKeyboard) -> %d", r, h, e, hal);
	}
