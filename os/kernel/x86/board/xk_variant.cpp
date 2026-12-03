// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_variant.cpp -- Phorepoc i686 PC variant, stage 2: the smallest Asic the 2010 IA-32 kernel needs to boot
// (kernel/x86/cinit.cpp A::CreateVariant / A::Init1, nkernsmp/x86 NKern::Init0), plus the early debug output
// (kernel/x86/cutils.cpp/.cia built with __EARLY_DEBUG__: the 2010 COM1 DebugOutputChar, so the kernel's own
// trace reaches COM1 before the variant exists). The PC drivers of adaptation-x64 (os/kernel/x86/board) come next.

#include <x86_mem.h>
#include <assp.h>
#include <ncern.h>

static inline void outb(TUint16 aPort, TUint8 aVal) { __asm__ __volatile__("out dx, al" : : "d"(aPort), "a"(aVal)); }
static inline TUint8 inb(TUint16 aPort) { TUint8 v; __asm__ __volatile__("in al, dx" : "=a"(v) : "d"(aPort)); return v; }

void DebugOutputChar(TUint aChar);		// kernel/x86/cutils.cia (__EARLY_DEBUG__): COM1, polled

class DXkVariant : public Asic
	{
public:
	virtual TMachineStartupType StartupReason()				{ return EStartupColdReset; }
	virtual void Init1()									{}
	virtual void GetCpuBootData(SCpuBootData* aInfo)		{ aInfo[0].iPresent = 1; }
	virtual void Init2AP()									{}
	virtual void Init3()									{}
	virtual void DebugOutput(TUint aChar)					{ DebugOutputChar(aChar); }
	virtual void Idle()										{ __asm__ __volatile__("sti; hlt"); }
	virtual TInt MsTickPeriod()								{ return 1000; }
	virtual TInt SystemTimeInSecondsFrom2000(TInt& aTime)	{ aTime = 0; return KErrNone; }
	virtual TInt SetSystemTimeInSecondsFrom2000(TInt)		{ return KErrNone; }
	virtual TUint32 NanoWaitCalibration()					{ return 1000; }		// ps per K::DoNanoWait pass: nominal
	virtual TInt VariantHal(TInt, TAny*, TAny*)				{ return KErrNotSupported; }
	virtual TPtr8 MachineConfiguration()					{ return TPtr8(iConfig, sizeof(iConfig), sizeof(iConfig)); }
private:
	TUint8 iConfig[64];
	};

static DXkVariant TheVariant;
static SVariantInterfaceBlock TheVib;

extern "C" TInt XkVariantEntry(TInt)
	{
	return 1;						// bit 0: also call VariantInitialise(1) -> the interface block
	}

extern "C" TAny* XkVariantInitialise(TInt aMode)
	{
	if (aMode==0)
		return (TAny*)(Asic*)&TheVariant;
	if (aMode==1)
		{
		TheVib.iVer = 0;
		TheVib.iSize = sizeof(SVariantInterfaceBlock);
		TheVib.iMaxCpuClock = UI64LIT(1000000000);
		TheVib.iTimestampFreq = 1000000000u;
		TheVib.iMaxTimerClock = 128*1000;
		return &TheVib;
		}
	return NULL;
	}

extern "C" TInt XkExtensionEntry(TInt)
	{
	return KErrNone;
	}
