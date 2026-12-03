// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_display.cpp -- the Phorepoc i686 board's display HAL (EHalGroupDisplay), VGA text only.
// The user side is the 2010 source, unmodified: drivers/edisp/epoc/generic/wd_generic.cpp picks, under __X86__,
// HAL::Get(EDisplayMode) == 0 -> epoc/vga/vgatext.cpp, which takes UserSvr::ScreenInfo().iScreenAddress as the base of
// the VGA window at physical 0xA0000 and writes its 80x25 cells at +0x18000 (physical 0xB8000). The window is mapped
// user-RW, as the Syborg board maps its panel (svpframebuffer.cpp: DPlatChunkHw::New(.., EMapAttrUserRw|..)).
#include <kernel/kern_priv.h>
#include <videodriver.h>

static const TPhysAddr KVgaWindowPhys = 0xA0000;
static const TInt KVgaWindowSize = 0x20000;
static DPlatChunkHw* TheVgaChunk;
static TInt TheDisplayState = 1;

static void ModeInfo(TVideoInfoV01& a)
	{
	memclr(&a, sizeof(a));
	a.iSizeInPixels.iWidth = 80;	a.iSizeInPixels.iHeight = 25;		// text cells
	a.iSizeInTwips.iWidth = 80*120;	a.iSizeInTwips.iHeight = 25*240;
	a.iIsMono = EFalse;
	a.iIsPalettized = ETrue;
	a.iBitsPerPixel = 16;			// a cell = character + attribute
	a.iOffsetToFirstPixel = 0x18000;
	a.iOffsetBetweenLines = 160;
	a.iDisplayMode = 0;
	}

static TInt DisplayHal(TAny*, TInt aFunction, TAny* a1, TAny* a2)
	{
	switch (aFunction)
		{
	case EDisplayHalScreenInfo:
		{
		TPckgBuf<TScreenInfoV01> v;
		v().iWindowHandleValid = EFalse;
		v().iWindowHandle = NULL;
		v().iScreenAddressValid = TheVgaChunk != NULL;
		v().iScreenAddress = TheVgaChunk ? (TAny*)TheVgaChunk->LinearAddress() : NULL;
		v().iScreenSize.iWidth = 80;  v().iScreenSize.iHeight = 25;
		Kern::InfoCopy(*(TDes8*)a1, v);
		return KErrNone;
		}
	case EDisplayHalMode:
		{ TInt m = 0; kumemput32(a1, &m, sizeof(m)); return KErrNone; }
	case EDisplayHalModeCount:
		{ TInt n = 1; kumemput32(a1, &n, sizeof(n)); return KErrNone; }
	case EDisplayHalSetMode:
		return (TInt)(TLinAddr)a1 == 0 ? KErrNone : KErrArgument;
	case EDisplayHalCurrentModeInfo:
	case EDisplayHalSpecifiedModeInfo:
		{
		TPckgBuf<TVideoInfoV01> v;
		ModeInfo(v());
		Kern::InfoCopy(*(TDes8*)(aFunction == EDisplayHalCurrentModeInfo ? a1 : a2), v);
		return KErrNone;
		}
	case EDisplayHalState:
		kumemput32(a1, &TheDisplayState, sizeof(TheDisplayState));
		return KErrNone;
	case EDisplayHalSetState:
		TheDisplayState = (TInt)(TLinAddr)a1 ? 1 : 0;
		return KErrNone;
	default:
		return KErrNotSupported;
		}
	}

// From the board extension's second init (xk_variant.cpp): the kernel heap and chunk services are up.
void XkStartDisplay()
	{
	NKern::ThreadEnterCS();
	TInt r = DPlatChunkHw::New(TheVgaChunk, KVgaWindowPhys, KVgaWindowSize, EMapAttrUserRw | EMapAttrFullyBlocking);
	if (r != KErrNone)
		TheVgaChunk = NULL;
	NKern::ThreadLeaveCS();
	TInt h = Kern::AddHalEntry(EHalGroupDisplay, DisplayHal, NULL);
	Kern::Printf("[display] VGA text window %08x -> lin %08x (%d), AddHalEntry(EHalGroupDisplay) -> %d",
				 KVgaWindowPhys, TheVgaChunk ? TheVgaChunk->LinearAddress() : 0, r, h);
	}
