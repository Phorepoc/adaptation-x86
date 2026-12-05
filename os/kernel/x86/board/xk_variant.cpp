// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_variant.cpp -- Phorepoc i686 PC variant, the Asic the 2010 IA-32 kernel needs to boot
// (kernel/x86/cinit.cpp A::CreateVariant / A::Init1, nkernsmp/x86 NKern::Init0), plus the early debug output
// (kernel/x86/cutils.cpp/.cia built with __EARLY_DEBUG__: the 2010 COM1 DebugOutputChar, so the kernel's own
// trace reaches COM1 before the variant exists). The PC drivers of adaptation-x64 (os/kernel/x86/board) come next.

#include <x86_mem.h>
#include <assp.h>
#include <ncern.h>
#include <nk_priv.h>
#include <x86.h>
#include "xk_board.h"

static inline void outb(TUint16 aPort, TUint8 aVal) { __asm__ __volatile__("out dx, al" : : "d"(aPort), "a"(aVal)); }
static inline TUint8 inb(TUint16 aPort) { TUint8 v; __asm__ __volatile__("in al, dx" : "=a"(v) : "d"(aPort)); return v; }

void DebugOutputChar(TUint aChar);		// kernel/x86/cutils.cia (__EARLY_DEBUG__): COM1, polled

/******************************************************************************
 * System tick: the PIT (ISA IRQ 0) at 1 kHz -> IOAPIC pin 2 (the ISA override every PC chipset QEMU models has),
 * through the 2010 nanokernel's NIrq layer (nkernsmp/x86/ncirq.cpp: NIrq index = IOAPIC pin). Device IRQs arrive on
 * vectors >= 0x30 at X86_IrqHandler (vectors.cia, ecx = vector); the board maps vector -> NIrq. The local-APIC timer
 * is the nanokernel's own (timeslicing, TIMESLICE_VECTOR).
 ******************************************************************************/
const TInt KIrqBaseVector = 0x30;
const TInt KTickIrq = 2;
static volatile TUint32 TickCount;

extern "C" __attribute__((fastcall)) void XkIrqDispatch(TInt aVector)
	{
	NKern::Interrupt(aVector - KIrqBaseVector);
	}

static void TickIsr(TAny*)
	{
	++TickCount;
	((NTimerQ*)NTimerQ::TimerAddress())->Tick();
	}

static void StartTick()
	{
	const TUint32 div = 1193182/1000;					// PIT channel 0, mode 2 (rate generator), 1 kHz
	outb(0x43, 0x34); outb(0x40, (TUint8)div); outb(0x40, (TUint8)(div>>8));
	TInt r = NKern::InterruptBind(KTickIrq, TickIsr, 0, 0, 0);
	__KTRACE_OPT(KBOOT, Kern::Printf("xk: tick bind -> %d", r));
	if (r >= 0)
		r = NKern::InterruptEnable(r);
	__KTRACE_OPT(KBOOT, Kern::Printf("xk: tick enable -> %d", r));
	}

/******************************************************************************
 * The CMOS real-time clock (the adaptation-x64 code, unchanged in substance)
 ******************************************************************************/
static TSpinLock RtcLock(TSpinLock::EOrderGenericIrqLow0);
static TUint8 Cmos(TUint8 aReg)				{ outb(0x70, aReg); return inb(0x71); }
static void CmosSet(TUint8 aReg, TUint8 aVal)	{ outb(0x70, aReg); outb(0x71, aVal); }
static TInt FromBcd(TInt aV)				{ return (aV & 0x0F) + (aV >> 4) * 10; }
static TInt ToBcd(TInt aV)					{ return ((aV / 10) << 4) | (aV % 10); }
static TBool IsLeap(TInt aY)				{ return (aY % 4 == 0 && aY % 100 != 0) || aY % 400 == 0; }
static const TInt KDaysBeforeMonth[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
struct SRtc { TUint8 iSec, iMin, iHour, iDay, iMonth, iYear; };

static void RtcSnapshot(SRtc& aT)
	{
	for (TInt i=0; i<100000 && (Cmos(0x0A) & 0x80); ++i) {}
	aT.iSec = Cmos(0x00); aT.iMin = Cmos(0x02); aT.iHour = Cmos(0x04);
	aT.iDay = Cmos(0x07); aT.iMonth = Cmos(0x08); aT.iYear = Cmos(0x09);
	}

static TInt RtcRead(TInt& aTime)
	{
	SRtc a, b;
	TInt irq = __SPIN_LOCK_IRQSAVE(RtcLock);
	RtcSnapshot(b);
	TInt tries = 0;
	do { a = b; RtcSnapshot(b); } while (memcompare((const TUint8*)&a, sizeof(a), (const TUint8*)&b, sizeof(b)) && ++tries < 5);
	const TUint8 regB = Cmos(0x0B);
	__SPIN_UNLOCK_IRQRESTORE(RtcLock, irq);
	const TBool bcd = !(regB & 0x04), h12 = !(regB & 0x02);
	const TBool pm = h12 && (a.iHour & 0x80);
	TInt hour = a.iHour & 0x7F;
	TInt sec = a.iSec, min = a.iMin, day = a.iDay, month = a.iMonth, year = a.iYear;
	if (bcd)
		{ sec = FromBcd(sec); min = FromBcd(min); hour = FromBcd(hour); day = FromBcd(day);
		  month = FromBcd(month); year = FromBcd(year); }
	if (h12)
		hour = (hour % 12) + (pm ? 12 : 0);
	if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || min > 59 || sec > 59)
		{ aTime = 0; return KErrCorrupt; }
	year += 2000;
	TInt days = 0;
	for (TInt y=2000; y<year; ++y)
		days += IsLeap(y) ? 366 : 365;
	days += KDaysBeforeMonth[month-1] + (month > 2 && IsLeap(year) ? 1 : 0) + day - 1;
	aTime = ((days * 24 + hour) * 60 + min) * 60 + sec;
	return KErrNone;
	}

static TInt RtcWrite(TInt aTime)
	{
	if (aTime < 0)
		return KErrArgument;
	TInt days = aTime / 86400, rem = aTime % 86400;
	TInt year = 2000;
	while (days >= (IsLeap(year) ? 366 : 365) && year < 2099)
		days -= IsLeap(year++) ? 366 : 365;
	TInt month = 12;
	while (month > 1 && days < KDaysBeforeMonth[month-1] + (month > 2 && IsLeap(year) ? 1 : 0))
		--month;
	const TInt day = days - KDaysBeforeMonth[month-1] - (month > 2 && IsLeap(year) ? 1 : 0) + 1;
	TInt v[6] = { rem % 60, (rem / 60) % 60, rem / 3600, day, month, year - 2000 };
	static const TUint8 KReg[6] = { 0x00, 0x02, 0x04, 0x07, 0x08, 0x09 };
	TInt irq = __SPIN_LOCK_IRQSAVE(RtcLock);
	const TUint8 regB = Cmos(0x0B);
	const TBool bcd = !(regB & 0x04), h12 = !(regB & 0x02);
	if (h12)
		v[2] = (v[2] % 12 == 0 ? 12 : v[2] % 12) | (v[2] >= 12 ? 0x80 : 0);
	CmosSet(0x0B, regB | 0x80);
	for (TInt i=0; i<6; ++i)
		CmosSet(KReg[i], (TUint8)(bcd ? (ToBcd(v[i] & 0x7F) | (v[i] & 0x80)) : v[i]));
	CmosSet(0x0B, regB);
	__SPIN_UNLOCK_IRQRESTORE(RtcLock, irq);
	return KErrNone;
	}

// A PC's CMOS clock is battery-backed: trust it on a cold start (the kernel's default hook uses the ROM time).
static TInt InitialTime()
	{
	TInt seconds;
	return RtcRead(seconds) == KErrNone ? seconds : KErrCorrupt;
	}

// The bootstrap's 4 MiB identity window (PDE 0 of the kernel page directory) is only needed across the switch to
// paging; drop it so a NULL access faults.
static void SetLowWindow(TBool aApPages)
	{
	volatile TUint32* pd = (volatile TUint32*)KPageDirectoryBase;
	// aApPages: only the AP start pages (xboot.cpp: KApBootPage..+16K, identity) where the 4 MiB boot window was --
	// set when A::InitAPs asks for the CPUs (GetCpuBootData), just before NKern::BootAP writes them
	const TUint32 apPt = (TUint32)TheSuperPage().iReserved[KXkSuperApPt];
	pd[0] = (aApPages && apPt) ? (apPt | KPdePtePresent | KPdePteWrite) : 0;
	__KTRACE_OPT(KBOOT, Kern::Printf("xk: low window %d: AP page table %08x, pd[0] = %08x", aApPages, apPt, pd[0]));
	__asm__ __volatile__("mov eax, cr3\n" "mov cr3, eax\n" : : : "eax", "memory");
	}

// The per-CPU "uncached" block TSubScheduler::iUncached points at. ARM boards pass it in the VIB; the IA-32 VIB has no
// field for it and nothing on x86 needs uncached memory (coherent caches), but nk_bal.cpp's KBOOT trace reads 4 words
// through the pointer -- NULL faulted once the identity window was gone. Ordinary memory, one block per CPU.
static TUint32 PerCpuUncached[KMaxCpus][8];
static void SetUncachedBlocks()
	{
	for (TInt i=0; i<KMaxCpus; ++i)
		TheSubSchedulers[i].iUncached = PerCpuUncached[i];
	}

class DXkVariant : public Asic
	{
public:
	virtual TMachineStartupType StartupReason()				{ return EStartupColdReset; }
	virtual void Init1()
		{
		SetLowWindow(EFalse);
		SetUncachedBlocks();
		X86::SetIrqHandler((TLinAddr)&XkIrqDispatch);
		TInt r = NKern::InterruptInit(KTickIrq, NKern::EIrqInit_RisingEdge, KIrqBaseVector + KTickIrq, KTickIrq);
		__KTRACE_OPT(KBOOT, Kern::Printf("xk: tick irq init -> %d", r));
		Kern::SetInitialTimeHandler(InitialTime);
		}
	virtual void GetCpuBootData(SCpuBootData* aInfo)
		{
		// the CPUs xboot.cpp found in the ACPI MADT (boot CPU first); none found = the boot CPU alone
		const TInt n = TheSuperPage().iReserved[KXkSuperCpuCount];
		const TUint8* ids = (const TUint8*)&TheSuperPage().iReserved[KXkSuperApicIds];
		SetLowWindow(ETrue);
		aInfo[0].iPresent = 1;
		for (TInt i = 0; i < n && i < KXkMaxCpus; ++i)
			{ aInfo[i].iPresent = 1; aInfo[i].iAPICID = ids[i]; }
		}
	virtual void Init2AP()									{}
	virtual void Init3()									{ StartTick(); }
	virtual void DebugOutput(TUint aChar)					{ DebugOutputChar(aChar); }
	virtual void Idle()										{ __asm__ __volatile__("sti; hlt"); }
	virtual TInt MsTickPeriod()								{ return 1000; }
	virtual TInt SystemTimeInSecondsFrom2000(TInt& aTime)	{ return RtcRead(aTime); }
	virtual TInt SetSystemTimeInSecondsFrom2000(TInt aTime)	{ return RtcWrite(aTime); }
	virtual TUint32 NanoWaitCalibration()					{ return 1000; }		// ps per K::DoNanoWait pass: nominal
	virtual TInt VariantHal(TInt aFunction, TAny* a1, TAny* a2);
	virtual TPtr8 MachineConfiguration()					{ return TPtr8(iConfig, sizeof(iConfig), sizeof(iConfig)); }
private:
	TUint8 iConfig[64];
	};

static DXkVariant TheVariant;
static SVariantInterfaceBlock TheVib;

// EHalGroupVariant (the amd64 board's): EVariantHalVariantInfo is the one UserHal::MachineInfo() requires ("must always
// be implemented!", us_exec.cpp) -- FBSERV (CFontStore::ConstructL) leaves KErrNotSupported and panics without it, a
// system-critical death (KERN 4). Machine UID as the Syborg ASSP; the clock is the measured TSC rate.
TInt DXkVariant::VariantHal(TInt aFunction, TAny* a1, TAny*)
	{
	switch (aFunction)
		{
	case EVariantHalVariantInfo:
		{
		TVariantInfoV01Buf infoBuf;
		TVariantInfoV01& info = infoBuf();
		const TUint clockKHz = TheVib.iMaxCpuClock ? (TUint)(TheVib.iMaxCpuClock / 1000) : 1000000;
		info.iRomVersion = Epoc::RomHeader().iVersion;
		info.iMachineUniqueId = TInt64(0x10005152) << 32;
		info.iLedCapabilities = 0;
		info.iProcessorClockInKHz = clockKHz;
		info.iSpeedFactor = clockKHz / 25;
		Kern::InfoCopy(*(TDes8*)a1, infoBuf);
		return KErrNone;
		}
	case EVariantHalDebugPortSet:
		{
		TUint32 port = (TUint32)a1;
		if (port != 0 && port != (TUint32)KNullDebugPort)
			return KErrNotSupported;
		Kern::SuperPage().iDebugPort = port;
		return KErrNone;
		}
	case EVariantHalDebugPortGet:
		{
		TUint32 port = Kern::SuperPage().iDebugPort;
		kumemput32(a1, &port, sizeof(port));
		return KErrNone;
		}
	default:
		return KErrNotSupported;
		}
	}

extern TUint32 XkTscPerMs;				// xk_fb.cpp (the display flusher's clock)
extern "C" TInt XkVariantEntry(TInt)
	{
	return 1;						// bit 0: also call VariantInitialise(1) -> the interface block
	}


// The clocks in the variant interface block, measured: the 2010 IA-32 SMP kernel runs each CPU's local-APIC timer
// (divide-by-128, ncirq.cpp NIrq::HwInit1/HwInit2AP) as its timeslice timer, scaled by iMaxTimerClock, and reads the
// TSC as its timestamp at iTimestampFreq. One 10 ms gate of PIT channel 2 (speaker gate, no interrupt) counts both on
// the boot CPU; the other CPUs share the bus and TSC clocks (iTimerFreqR / iCpuFreqR NULL = ratio 1).
static void CalibrateClocks(TUint32& aApicInHz, TUint64& aTscHz)
	{
	const TLinAddr KApic = 0xFEE00000u;
	volatile TUint32* sivr = (volatile TUint32*)(KApic + 0xF0);
	volatile TUint32* lvt = (volatile TUint32*)(KApic + 0x320);
	volatile TUint32* icr = (volatile TUint32*)(KApic + 0x380);
	volatile TUint32* ccr = (volatile TUint32*)(KApic + 0x390);
	volatile TUint32* dcr = (volatile TUint32*)(KApic + 0x3E0);
	*sivr = *sivr | 0x100;							// software-enable (HwInit1 writes it again)
	*dcr = 10;										// divide by 128, as the kernel uses it
	*lvt = 0x10000;									// masked one-shot
	const TUint32 pit = 1193182 / 100;				// 10 ms
	outb(0x61, (inb(0x61) & ~0x02) | 0x01);			// gate on, speaker off
	outb(0x43, 0xB0);								// channel 2, lo/hi, mode 0
	outb(0x42, (TUint8)pit); outb(0x42, (TUint8)(pit >> 8));
	TUint32 lo0, hi0, lo1, hi1;
	*icr = 0xFFFFFFFFu;
	__asm__ __volatile__("rdtsc" : "=a"(lo0), "=d"(hi0));
	while (!(inb(0x61) & 0x20))						// OUT2 goes high at terminal count
		{}
	__asm__ __volatile__("rdtsc" : "=a"(lo1), "=d"(hi1));
	const TUint32 counted = 0xFFFFFFFFu - *ccr;
	*icr = 0;
	aApicInHz = counted * 128u * 100u;
	aTscHz = ((((TUint64)hi1 << 32) | lo1) - (((TUint64)hi0 << 32) | lo0)) * 100u;
	}
extern "C" TAny* XkVariantInitialise(TInt aMode)
	{
	if (aMode==0)
		return (TAny*)(Asic*)&TheVariant;
	if (aMode==1)
		{
		TheVib.iVer = 0;
		TheVib.iSize = sizeof(SVariantInterfaceBlock);
		TUint32 apicHz; TUint64 tscHz;
		CalibrateClocks(apicHz, tscHz);
		TheVib.iMaxCpuClock = tscHz;
		TheVib.iTimestampFreq = (TUint32)tscHz;
		XkTscPerMs = (TUint32)(tscHz / 1000);
		TheVib.iMaxTimerClock = apicHz;
		__KTRACE_OPT(KBOOT, Kern::Printf("xk: local APIC timer input %u Hz, TSC %u kHz", apicHz, (TUint32)(tscHz / 1000)));
		return &TheVib;
		}
	return NULL;
	}

void XkStartDisplay();						// xk_display.cpp
void XkStartMedia();						// xk_media.cpp
void XkStartKeyboard();					// xk_keyboard.cpp
void XkStartVmwSvga();						// xk_vmwsvga.cpp
extern "C" TInt XkExtensionEntry(TInt aReason)
	{
	if (aReason == KModuleEntryReasonExtensionInit1)
		{
		XkStartDisplay();
		XkStartMedia();
		XkStartKeyboard();
		XkStartVmwSvga();					// logs [svga] lines (a no-op line when the device is absent)
		}
	return KErrNone;
	}

// The real exstart (kernel/exstart.cpp, KernelModuleEntry renamed to XkExstartEntry by the recipe): it starts the
// ROM's secondary process from a DFC on the supervisor queue. Linked statically, its global
// TDfc StartSecondaryDfc(.., Kern::SvMsgQue(), ..) was constructed by _E32Startup's constructor walk, before that queue
// existed: re-bind it at the moment a real extension attach would have run the constructor.
TInt XkExstartEntry(TInt aReason);
extern TDfc StartSecondaryDfc;
extern "C" TInt XkExstartShim(TInt aReason)
	{
	if (aReason == KModuleEntryReasonExtensionInit1)
		StartSecondaryDfc.SetDfcQ(Kern::SvMsgQue());
	return XkExstartEntry(aReason);
	}
