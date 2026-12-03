// Portions Copyright (c) Nokia Corporation and/or its subsidiary(-ies)
// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xboot.cpp -- Phorepoc i686 BOOTSTRAP. The C++ sibling of the IA-32 bootstrap (kernel/x86/bootmain.asm +
// bootutil.asm) for the FLEXIBLE memory model, adapted from the amd64/x32 one to 2-level IA-32 paging.
//
// Runs once, paging off, at LOW identity addresses (boot.S calls kmain). It leaves the machine as EKA2's kernel
// entry expects:
//   - a ROM header + primary/variant/extension image records at KRomLinearBase,
//   - the kernel address space per include/memmodel/epoc/flexible/x86/mmboot.h: the 4 KiB page directory of
//     ASID 0 at KPageDirectoryBase, the page tables mapped contiguously at KPageTableBase through PT0,
//   - super page + CPU pages, RAM/ROM bank lists, page-table-info page, initial page-array segment,
//     KPageInfoMap + the SPageInfo array for the RAM bank,
//   - kernel .data copied / .bss cleared, initial stack painted 0xFF, initial heap mapped,
// then turns paging on and calls  _E32Startup(ROM header linear, super page linear)  on the initial stack.
//
// Built -masm=intel like the rest. No kernel function may be called from here; no libc.

#include <e32rom.h>
#include <kernel/kernboot.h>
#include <mmboot.h>
#include <x86boot.h>
#include "board/xk_board.h"

typedef TUint32 TEntry;				// an IA-32 page-directory or page-table entry

extern "C" {
extern char __rom_lin[], __rom_phys[], __rom_size[];
extern char __code_base[], __code_end[];
extern char __data_run[], __data_load[], __data_size[], __svdata_size[];
void _E32Startup(TLinAddr aRomHeader, TLinAddr aSuperPage);
TAny* XkVariantInitialise(TInt aMode);							// board/xk_variant.cpp
TInt XkVariantEntry(TInt aReason);
TInt XkExtensionEntry(TInt aReason);
TInt XkExstartShim(TInt aReason);								// board/xk_variant.cpp -> kernel/exstart.cpp
void XkMinisecEntry();											// board/xk_minisec.cpp, ring 3
extern char __utext_base[], __utext_end[], __uimage_base[];
void kmain(TUint32 aMultibootInfo);
}
#define SYMVAL(s)	((TUint32)(TLinAddr)(s))

#ifndef XBOOT_TRACE_MASK
#define XBOOT_TRACE_MASK 0x80000000u		// KBOOT
#endif

/******************************************************************************
 * Serial trace (COM1) -- bounded, boot-time only
 ******************************************************************************/
static inline void outb(TUint16 aPort, TUint8 aVal)
	{ __asm__ __volatile__("out dx, al" : : "d"(aPort), "a"(aVal)); }
static inline TUint8 inb(TUint16 aPort)
	{ TUint8 v; __asm__ __volatile__("in al, dx" : "=a"(v) : "d"(aPort)); return v; }
static void PutC(char c)
	{
	for (TInt i=0; i<100000 && !(inb(0x3FD)&0x20); ++i) {}
	outb(0x3F8, (TUint8)c);
	}
static void Put(const char* s)
	{ while (*s) { if (*s=='\n') PutC('\r'); PutC(*s++); } }
static void PutHex(TUint32 v)
	{ for (TInt i=28; i>=0; i-=4) PutC("0123456789abcdef"[(v>>i)&15]); }
static void Trace(const char* aWhat, TUint32 aVal)
	{ Put("  [xboot] "); Put(aWhat); Put(" = "); PutHex(aVal); Put("\n"); }
static void Die(const char* aWhy)
	{ Put("  [xboot] FATAL: "); Put(aWhy); Put("\n"); for(;;) { __asm__ __volatile__("cli; hlt"); } }

static void Zero(TUint32 aPhys, TUint32 aSize)
	{ volatile TUint8* p=(volatile TUint8*)aPhys; while (aSize--) *p++=0; }
static void Copy(TUint32 aDst, TUint32 aSrc, TUint32 aSize)
	{ volatile TUint8* d=(volatile TUint8*)aDst; const TUint8* s=(const TUint8*)aSrc; while (aSize--) *d++=*s++; }
static void Fill32(TUint32 aPhys, TUint32 aSize, TUint32 aVal)
	{ volatile TUint32* p=(volatile TUint32*)aPhys; for (aSize>>=2; aSize; --aSize) *p++=aVal; }

/******************************************************************************
 * Physical page allocator: bump, upward from the base of the RAM bank
 ******************************************************************************/
static TUint32 BankBase, BankEnd, AllocNext;

static TUint32 AllocPages(TUint aCount)
	{
	TUint32 p = AllocNext;
	AllocNext += aCount<<KPageShift;
	if (AllocNext > BankEnd)
		Die("out of RAM");
	Zero(p, aCount<<KPageShift);
	return p;
	}

/******************************************************************************
 * Mapping. The permissions equal what the kernel composes (flexible/mmu/x86/xmmu.cpp Mmu::BlankPte): kernel
 * memory objects later CLAIM these mappings and a debug kernel asserts they match. Every boot mapping is GLOBAL.
 ******************************************************************************/
const TEntry KPermPde		= KPdePtePresent|KPdePteWrite|KPdePteUser;
const TEntry KPermKernel	= KPdePtePresent|KPdePteWrite|KPdePteGlobal;
const TEntry KPermRom		= KPdePtePresent|KPdePteUser|KPdePteGlobal;
const TEntry KPermHw		= KPdePtePresent|KPdePteWrite|KPdePteUncached|KPdePteGlobal;

static TEntry*	KernPd;			// physical = identity pointer: the page directory of ASID 0
static TEntry*	Pt0;			// the page table that maps the page-table window
static TUint	PtCount;

static TEntry* PageTableFor(TLinAddr aLin)
	{
	TEntry& pde = KernPd[aLin>>KChunkShift];
	if (pde & KPdePtePresent)
		return (TEntry*)(pde & KPdePtePhysAddrMask);
	if (PtCount >= (TUint)(KChunkSize>>KPageShift))
		Die("page-table window full");
	TUint32 pt = AllocPages(1);
	Pt0[PtCount++] = pt | KPermKernel;		// appears at KPageTableBase + n*4K: contiguous

	pde = pt | KPermPde;
	return (TEntry*)pt;
	}

static void MapContiguous(TLinAddr aLin, TUint32 aPhys, TUint32 aSize, TEntry aPerm)
	{
	for (TUint32 off=0; off<aSize; off+=KPageSize)
		{
		TEntry& pte = PageTableFor(aLin+off)[((aLin+off)>>KPageShift) & (KChunkMask>>KPageShift)];
		if (pte)
			Die("double mapping");
		pte = (aPhys+off) | aPerm;
		}
	}

static TUint32 AllocAndMap(TLinAddr aLin, TUint32 aSize, TEntry aPerm)
	{
	aSize = (aSize+KPageMask)&~KPageMask;
	TUint32 p = AllocPages(aSize>>KPageShift);
	MapContiguous(aLin, p, aSize, aPerm);
	return p;
	}

const TLinAddr KIoApicLin	= 0xFEC00000u;
const TLinAddr KLocalApicLin= 0xFEE00000u;
const TUint32 KSuperCpuPages	= 6;		// SMP: super page + 5 CPU pages
const TUint32 KRomTableOffset	= 0x1980;	// bootdefs.h CpuRomTableOffset
const TUint32 KRamTableOffset	= 0x1A00;	// bootdefs.h CpuRamTableOffset
const TUint32 KInitStackSize	= 0x2000;
const TUint32 KHeapSizeMin		= 0x00100000;
const TUint32 KHeapSizeMax		= 0x01000000;

static TUint32 RamTopFromMultiboot(TUint32 aInfo)
	{
	// Multiboot v1 info: flags bit 0 = mem_lower/mem_upper (KiB; upper = above 1 MiB) valid
	const TUint32* mbi = (const TUint32*)aInfo;
	if (!(mbi[0] & 1))
		Die("no multiboot meminfo");
	return 0x100000u + (mbi[2]<<10);
	}


/******************************************************************************
 * Application processors. The 2010 kernel side is complete (nkernsmp/x86/nccpu.cpp NKern::BootAP: SApInitInfo at
 * KApBootPage, INIT + STARTUP IPIs with vector KApBootPage>>12, _ApMain wants edi = &SApInitInfo); the real-mode
 * start code in SApInitInfo::iCode came from the bootstrap, which the 2010 drop does not ship. This is it: from
 * CS:IP = 0C00:0000, load the temporary GDT BootAP copied, take CR4/CR3/CR0 (PE+PG at once) from the block, far-jump
 * into the 32-bit half at its identity address, mark the block (KBootFlagMagic: _ApMain decrements it and the boot
 * CPU waits for Magic-1) and continue at iRgs.iEip = _ApMain. Copied to physical KApBootPage once, here; the variant
 * keeps 0xC000-0xFFFF identity-mapped in the kernel's page directory (ApPt below).
 ******************************************************************************/
extern "C" __attribute__((naked)) void XkApStart()
	{
	__asm__ __volatile__(
		".code16\n"
		"1:\n"
		"cli\n"
		"mov ax, cs\n"
		"mov ds, ax\n"
		"lgdt [%c0]\n"
		"mov eax, [%c1]\n" "mov cr4, eax\n"
		"mov eax, [%c2]\n" "mov cr3, eax\n"
		"mov eax, [%c3]\n" "mov cr0, eax\n"
		".byte 0x66, 0xEA\n"
		".long %c4 + (2f - 1b)\n"
		".word %c5\n"
		".code32\n"
		"2:\n"
		"mov eax, %c6\n"
		"mov ds, eax\n" "mov es, eax\n" "mov ss, eax\n" "mov fs, eax\n" "mov gs, eax\n"
		"mov edi, %c4\n"
		"mov dword ptr [edi+%c7], %c8\n"
		"jmp dword ptr [edi+%c9]\n"
		".globl XkApStartEnd\n"
		"XkApStartEnd:\n"
		:
		: "i"(_FOFF(SApInitInfo, iTempGdtr)), "i"(_FOFF(SApInitInfo, iCr4)), "i"(_FOFF(SApInitInfo, iCr3)),
		  "i"(_FOFF(SApInitInfo, iCr0)), "i"(KApBootPage), "i"(RING0_CS), "i"(RING0_DS),
		  "i"(_FOFF(SApInitInfo, iBootFlag)), "i"(KBootFlagMagic), "i"(_FOFF(SApInitInfo, iRgs.iEip)));
	}
extern "C" char XkApStartEnd[];

// The CPUs: the ACPI MADT (the RSDP found by the BIOS-area scan; Multiboot v1 hands no ACPI tag), one type-0 record per
// enabled local APIC. Returns the APIC ids, boot CPU first; 0 = nothing found (uniprocessor).
static TUint FindCpus(TUint8* aApicIds, TUint aMax)
	{
	const TUint8* rsdp = 0;
	TUint32 ebda = (TUint32)(*(const TUint16*)0x40E) << 4;
	const TUint32 ranges[2][2] = { { ebda, ebda + 1024 }, { 0xE0000u, 0x100000u } };
	for (TInt r = 0; r < 2 && !rsdp; ++r)
		for (TUint32 a = ranges[r][0]; a && a < ranges[r][1]; a += 16)
			if (*(const TUint32*)a == 0x20445352u && *(const TUint32*)(a+4) == 0x20525450u)	// "RSD PTR "
				{ rsdp = (const TUint8*)a; break; }
	if (!rsdp)
		return 0;
	const TUint32* rsdt = (const TUint32*)*(const TUint32*)(rsdp+16);
	if (!rsdt || rsdt[0] != 0x54445352u)							// "RSDT"
		return 0;
	TUint32 bsp;
	{ TUint32 a=1,b,c,d; __asm__ __volatile__("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d)); bsp = b>>24; }
	TUint n = 0;
	for (TUint i=0; i<(rsdt[1]-36)/4; ++i)
		{
		const TUint8* t = (const TUint8*)rsdt[9+i];
		if (*(const TUint32*)t != 0x43495041u)						// "APIC"
			continue;
		TUint32 len = *(const TUint32*)(t+4);
		aApicIds[n++] = (TUint8)bsp;
		for (TUint32 o=44; o+2<=len && n<aMax; o+=t[o+1])
			{
			if (t[o+1]<2)
				break;
			if (t[o]==0 && (*(const TUint32*)(t+o+4) & 1) && t[o+3]!=bsp)
				aApicIds[n++] = t[o+3];
			}
		break;
		}
	return n;
	}
extern "C" void kmain(TUint32 aMultibootInfo)
	{
	outb(0x3F9,0); outb(0x3FB,0x80); outb(0x3F8,1); outb(0x3F9,0); outb(0x3FB,3); outb(0x3FA,0xC7);
	Put("\n[xboot] Phorepoc i686 bootstrap -- EKA2 flexible memory model, IA-32 2-level tables\n");

	const TUint32 romLin	= SYMVAL(__rom_lin);
	const TUint32 romPhys	= SYMVAL(__rom_phys);
	const TUint32 romSize	= (SYMVAL(__rom_size)+KPageMask)&~KPageMask;
	const TUint32 svData	= SYMVAL(__svdata_size);
	Trace("ROM phys", romPhys); Trace("ROM size", romSize); Trace("SvData size", svData);

	// ---- RAM: one bank, from above the ROM image to the top (bootmain.asm "ROM is actually in RAM").
	TUint32 ramTop = RamTopFromMultiboot(aMultibootInfo) & ~(TUint32)KChunkMask;
	if (ramTop > 0x7FC00000u)
		ramTop = 0x7FC00000u;
	BankBase = (romPhys + romSize + KChunkMask) & ~(TUint32)KChunkMask;
	BankEnd = ramTop;
	AllocNext = BankBase;
	Trace("RAM bank base", BankBase); Trace("RAM bank end", BankEnd);

	// ---- InitMemMapSystem: page directory, PT0 self-mapping the page-table window, PD mapped.
	KernPd = (TEntry*)AllocPages(1);
	Pt0 = (TEntry*)AllocPages(1);
	Pt0[0] = (TUint32)Pt0 | KPermKernel;
	PtCount = 1;
	KernPd[KPageTableBase>>KChunkShift] = (TUint32)Pt0 | KPermPde;
	MapContiguous(KPageDirectoryBase, (TUint32)KernPd, KPageSize, KPermKernel);

	// ---- ROM, super + CPU pages, page-table info, initial page-array segment, APICs.
	MapContiguous(romLin, romPhys, romSize, KPermRom);
	const TUint32 superPhys = AllocAndMap(KSuperPageLinAddr, KSuperCpuPages<<KPageShift, KPermKernel);
	AllocAndMap(KPageTableInfoBase, KPageSize, KPermKernel);
	AllocAndMap(KPageArraySegmentBase, KPageSize, KPermKernel);
	MapContiguous(KIoApicLin, KIoApicLin, KPageSize, KPermHw);
	MapContiguous(KLocalApicLin, KLocalApicLin, KPageSize, KPermHw);

	// ---- kernel .data/.bss + initial thread stack + initial heap, contiguous at iKernDataAddress.
	TUint32 heap = ((ramTop-BankBase)>>(KPageShift-1)) + 24*1024;
	if (heap < KHeapSizeMin)
		heap = KHeapSizeMin;
	heap = (heap+KPageMask)&~KPageMask;
	const TUint32 svRounded = (svData+KPageMask)&~KPageMask;
	const TLinAddr kernData = SYMVAL(__data_run);
	const TUint32 kdPhys = AllocAndMap(kernData, svRounded+KInitStackSize+heap, KPermKernel);
	Copy(kdPhys, romPhys + (SYMVAL(__data_load)-romLin), SYMVAL(__data_size));
	Fill32(kdPhys+svRounded, KInitStackSize, 0xFFFFFFFFu);
	const TLinAddr initSp = kernData + svRounded + KInitStackSize;
	Trace("kernel data phys", kdPhys); Trace("initial heap", heap); Trace("initial SP", initSp);

	// ---- bank lists (CPU page), then the SPageInfo array.
	SRamBank* ram = (SRamBank*)(superPhys+KRamTableOffset);
	ram[0].iBase = BankBase; ram[0].iSize = BankEnd-BankBase;
	SRomBank* rom = (SRomBank*)(superPhys+KRomTableOffset);
	rom[0].iBase = romPhys; rom[0].iSize = romSize; rom[0].iLinBase = romLin;
	const TUint32 mapPhys = AllocAndMap(KPageInfoMap, KPageSize, KPermKernel);
	const TUint blockShift = 24-KPageInfoShift;
	TUint first = BankBase>>blockShift, last = (BankEnd-1)>>blockShift;
	for (TUint n=first; n<=last; ++n)
		((TUint8*)mapPhys)[n>>3] |= (TUint8)(1u<<(n&7));
	AllocAndMap(KPageInfoLinearBase+(first<<KPageShift), (last-first+1)<<KPageShift, KPermKernel);

	// ---- the ROM header + image records, written through the physical alias of the ROM.
	TRomHeader& rh = *(TRomHeader*)romPhys;
	struct SRecords
		{
		TRomEntry			iPrimaryEntry;	TUint8 iPad1[32];
		TRomImageHeader		iPrimary;
		TRomEntry			iVariantEntry;	TUint8 iPad2[32];
		TRomImageHeader		iVariant;
		TUint32				iVariantExports[1];
		TRomEntry			iExtensionEntry; TUint8 iPad4[32];
		TRomImageHeader		iExtension;
		TRomEntry			iExstartEntry;	TUint8 iPad5[32];
		TRomImageHeader		iExstart;
		TRomEntry			iSecondaryEntry; TUint8 iPad6[32];
		TRomImageHeader		iSecondary;
		TRomRootDirectoryList iRootList;
		TRomDir				iRootDir;		TUint8 iPad3[32];
		};
	const TUint32 recOff = (sizeof(TRomHeader)+15)&~15u;
	if (recOff+sizeof(SRecords) > (TUint32)KPageSize)
		Die("ROM header area too small");
	SRecords& rec = *(SRecords*)(romPhys+recOff);
	const TLinAddr recLin = romLin+recOff;
	#define REC_LIN(f)	(recLin + (TUint32)((TUint8*)&rec.f - (TUint8*)&rec))

	rh.iTime = (TInt64)(730497+9759) * 86400 * 1000000;		// a valid ROM build date (P::InitSystemTime)
	rh.iRomBase = romLin;
	rh.iRomSize = romSize;
	rh.iUncompressedSize = romSize;
	rh.iRomHeaderSize = sizeof(TRomHeader);
	rh.iKernDataAddress = kernData;
	rh.iKernelLimit = (kernData + svRounded + KInitStackSize + KHeapSizeMax + 0xFFFFFu) & ~0xFFFFFu;
	rh.iTotalSvDataSize = svData;
	rh.iPrimaryFile = REC_LIN(iPrimaryEntry);
	rh.iVariantFile = REC_LIN(iVariantEntry);
	rh.iExtensionFile = REC_LIN(iExtensionEntry);
	rh.iUserDataAddress = KUserLocalDataEnd;
	rh.iTraceMask[0] = XBOOT_TRACE_MASK;
	rh.iKernelConfigFlags = 0;

	TRomImageHeader& k = rec.iPrimary;
	k.iUid1 = 0x1000007Au;  k.iUid2 = 0x1000008Bu;  k.iUid3 = 0x10287037u;	// EXE / kernel / SMP kernel
	k.iEntryPoint = SYMVAL(_E32Startup);
	k.iCodeAddress = SYMVAL(__code_base);
	k.iCodeSize = k.iTextSize = SYMVAL(__code_end)-SYMVAL(__code_base);
	k.iDataAddress = SYMVAL(__data_load);
	k.iDataSize = SYMVAL(__data_size);
	k.iBssSize = svData - SYMVAL(__data_size);
	k.iTotalDataSize = svData;
	k.iDataBssLinearBase = kernData;
	k.iHeapSizeMin = heap;  k.iHeapSizeMax = KHeapSizeMax;  k.iStackSize = KInitStackSize;
	k.iFlags = KRomImageFlagPrimary;
	k.iPriority = EPrioritySupervisor;
	k.iS.iCaps[0] = 0xFFFFFFFFu;  k.iS.iCaps[1] = 0xFFFFFFFFu;
	k.iHardwareVariant = 0x01000000u;
	rec.iPrimaryEntry.iSize = romSize;
	rec.iPrimaryEntry.iAddressLin = REC_LIN(iPrimary);
	rec.iPrimaryEntry.iNameLength = 5;
	{ const char* n="ekern"; for (TInt i=0;i<5;++i) rec.iPrimaryEntry.iName[i<<1]=(TUint8)n[i]; }

	TRomImageHeader& v = rec.iVariant;							// the variant is linked INTO the kernel image
	v.iUid1 = 0x10000079u;
	v.iEntryPoint = SYMVAL(XkVariantEntry);
	v.iExportDirCount = 1;
	v.iExportDir = REC_LIN(iVariantExports);
	rec.iVariantExports[0] = SYMVAL(XkVariantInitialise);
	v.iFlags = KRomImageFlagVariant;
	v.iS.iCaps[0] = 0xFFFFFFFFu;  v.iS.iCaps[1] = 0xFFFFFFFFu;
	v.iHardwareVariant = 0x01000000u;
	rec.iVariantEntry.iAddressLin = REC_LIN(iVariant);
	rec.iVariantEntry.iNameLength = 5;
	{ const char* n="ecust"; for (TInt i=0;i<5;++i) rec.iVariantEntry.iName[i<<1]=(TUint8)n[i]; }

	// One kernel extension must exist (P::StartExtensions: RArray granularity 0 panics).
	TRomImageHeader& x = rec.iExtension;
	x.iUid1 = 0x10000079u;
	x.iEntryPoint = SYMVAL(XkExtensionEntry);
	x.iFlags = KRomImageFlagExtension;
	x.iS.iCaps[0] = 0xFFFFFFFFu;  x.iS.iCaps[1] = 0xFFFFFFFFu;
	x.iHardwareVariant = 0x01000000u;
	rec.iExtensionEntry.iAddressLin = REC_LIN(iExtension);
	rec.iExtensionEntry.iNameLength = 4;
	{ const char* n="xext"; for (TInt i=0;i<4;++i) rec.iExtensionEntry.iName[i<<1]=(TUint8)n[i]; }

	x.iNextExtension = REC_LIN(iExstartEntry);

	// The second extension = the real exstart: it creates + resumes the secondary process.
	TRomImageHeader& xs = rec.iExstart;
	xs.iUid1 = 0x10000079u;
	xs.iEntryPoint = SYMVAL(XkExstartShim);
	xs.iFlags = KRomImageFlagExtension;
	xs.iS.iCaps[0] = 0xFFFFFFFFu;  xs.iS.iCaps[1] = 0xFFFFFFFFu;
	xs.iHardwareVariant = 0x01000000u;
	rec.iExstartEntry.iAddressLin = REC_LIN(iExstart);
	rec.iExstartEntry.iNameLength = 7;
	{ const char* n="exstart"; for (TInt i=0;i<7;++i) rec.iExstartEntry.iName[i<<1]=(TUint8)n[i]; }

	// The secondary (efile.exe's slot). Two forms:
	// 1. 'PRSC' = a prelinked ROM section (pdk tools/rombuild.py --section 0x80400000), embedded at __uimage_base by
	//    board/xk_uimage.S: real TRomImageHeader records, imports resolved, and a Z: directory tree.
	//    { magic, version, base, size, count, rootDirList, secondaryEntry, romDllDataSize, builtinDevices }
	// 2. minisec, the ring-3 program in the ROM's .utext.
	TLinAddr rootDirList = REC_LIN(iRootList);
	const TUint32* uh = (const TUint32*)(romPhys + (SYMVAL(__uimage_base) - romLin));
	if (uh[0] == 0x43535250u)									// 'PRSC'
		{
		if (uh[1] != 4)
			Die("ROM section version is not 4");
		if (uh[2] != SYMVAL(__uimage_base))
			Die("ROM section was laid out for a different linear base");
		if (uh[8])
			Die("ROM section names built-in devices; this board has none");
		rh.iSecondaryFile = uh[6];
		rootDirList = uh[5];
		rh.iTotalUserDataSize = uh[7];
		Trace("ROM section images", uh[4]);
		Trace("ROM root directory list", uh[5]);
		Trace("secondary TRomEntry", uh[6]);
		Trace("ROM DLL static data", uh[7]);
		}
	else
		{
		TRomImageHeader& u = rec.iSecondary;
		u.iUid1 = 0x1000007Au;									// EXE
		u.iEntryPoint = SYMVAL(XkMinisecEntry);
		u.iCodeAddress = SYMVAL(__utext_base);
		u.iCodeSize = u.iTextSize = SYMVAL(__utext_end)-SYMVAL(__utext_base);
		u.iDataBssLinearBase = KUserLocalDataBase;
		u.iHeapSizeMin = 0x1000;  u.iHeapSizeMax = 0x100000;  u.iStackSize = 0x2000;
		u.iPriority = EPriorityHigh;
		u.iS.iCaps[0] = 0xFFFFFFFFu;  u.iS.iCaps[1] = 0xFFFFFFFFu;
		u.iHardwareVariant = 0x01000000u;
		rec.iSecondaryEntry.iSize = u.iCodeSize;
		rec.iSecondaryEntry.iAddressLin = REC_LIN(iSecondary);
		rec.iSecondaryEntry.iNameLength = 9;
		{ const char* n="efile.exe"; for (TInt i=0;i<9;++i) rec.iSecondaryEntry.iName[i<<1]=(TUint8)n[i]; }
		rh.iSecondaryFile = REC_LIN(iSecondaryEntry);
		Trace("secondary = minisec, entry", u.iEntryPoint);
		}

	rec.iRootList.iNumRootDirs = 1;
	rec.iRootList.iRootDir[0].iHardwareVariant = 0x01000000u;
	rec.iRootList.iRootDir[0].iAddressLin = REC_LIN(iRootDir);
	rec.iRootDir.iSize = 0;
	rh.iRomRootDirectoryList = rootDirList;

	// ---- super page
	SSuperPageBase& sp = *(SSuperPageBase*)superPhys;
	sp.iTotalRomSize = romSize;
	sp.iTotalRamSize = BankEnd-BankBase;
	sp.iPageDir = KPageDirectoryBase;
	sp.iRamBootData = KSuperPageLinAddr+KRamTableOffset;
	sp.iRomBootData = KSuperPageLinAddr+KRomTableOffset;
	sp.iBootFlags = KBootFlagRunFromRAM;
	sp.iMachineData = KMachineConfigLinAddr;
	sp.iActiveVariant = 0x01000000u;
	sp.iPrimaryEntry = REC_LIN(iPrimaryEntry);
	sp.iInitialHeapSize = heap;
	sp.iDebugPort = 0;
	sp.iRootDirList = rootDirList;
	sp.iKernelLimit = rh.iKernelLimit;
	sp.iRomHeaderPhys = romPhys;
	{ TUint32 a=1,b,c,d; __asm__ __volatile__("cpuid" : "+a"(a), "=b"(b), "=c"(c), "=d"(d)); sp.iCpuId = d; }

	// ---- application processors (XkApStart above): the start code at KApBootPage, the BIOS warm-reset vector page at
	// KApTrampolinePageLin (BootAP writes 0x467), a page table keeping KApBootPage..+16K identity-mapped once the
	// variant drops the boot window (sp.iReserved[KXkSuperApPt]), and the CPUs from the MADT.
	{
	MapContiguous(KApTrampolinePageLin, 0, KPageSize, KPermKernel);
	const TUint32 n = (TUint32)(XkApStartEnd - (char*)&XkApStart);
	for (TUint32 i = 0; i < n; ++i)
		((volatile TUint8*)KApBootPage)[i] = ((const TUint8*)&XkApStart)[i];
	// the page table is the last of the four start pages (low memory, outside the RAM bank: never reallocated; a bank
	// page that nothing maps would be handed out again by the RAM allocator)
	TEntry* apPt = (TEntry*)(KApBootPage + 0x3000);
	Zero((TUint32)apPt, KPageSize);
	for (TUint32 a = KApBootPage; a < KApBootPage + 0x4000; a += KPageSize)
		apPt[a >> KPageShift] = a | KPermKernel;
	sp.iReserved[KXkSuperApPt] = (TInt)apPt;
	TUint8 ids[KXkMaxCpus];
	TUint cpus = FindCpus(ids, KXkMaxCpus);
	sp.iReserved[KXkSuperCpuCount] = cpus;
	for (TUint i = 0; i < cpus; ++i)
		((TUint8*)&sp.iReserved[KXkSuperApicIds])[i] = ids[i];
	Trace("CPUs (MADT)", cpus);
	}

	// ---- the GDT at the start of the CPU page (bootcpu.asm SetupGDT): null, ring-0 code/data, ring-3 code/data
	// limited to KUserMemoryLimit (flexible model); the TSS slots (one per CPU) are the kernel's.
	{
	TUint32* g = (TUint32*)(superPhys + 0x1000);
	const TUint32 lim = (KUserMemoryLimit>>12)-1;
	g[2] = 0x0000FFFFu; g[3] = 0x00CF9B00u;
	g[4] = 0x0000FFFFu; g[5] = 0x00CF9300u;
	g[6] = lim & 0xFFFFu; g[7] = (lim & 0x000F0000u) | 0x00C0FB00u;
	g[8] = lim & 0xFFFFu; g[9] = (lim & 0x000F0000u) | 0x00C0F300u;
	}
	struct { TUint16 iLimit; TUint32 iBase; } __attribute__((packed)) gdtr = { (TUint16)(KSmpGdtSize*8-1), KSuperPageLinAddr+0x1000 };

	// ---- a temporary 4 MiB identity window (one PSE large page) keeps this code + the boot stack alive across
	// the switch; the kernel moves off it at once.
	KernPd[0] = 0x000000u | KPermKernel | KPdeLargePage;

	Trace("page tables used", PtCount); Trace("RAM used by boot", AllocNext-BankBase);
	Trace("kernel entry", k.iEntryPoint); Trace("super page phys", superPhys);
	Put("[xboot] paging on, calling _E32Startup(ROM header, super page)\n");

	// CR4.PSE + PGE, CR3, CR0.PG|WP; then the initial stack and the cdecl call.
	__asm__ __volatile__(
		"mov eax, cr4\n" "or eax, 0x90\n" "mov cr4, eax\n"
		"mov cr3, ecx\n"
		"mov eax, cr0\n" "or eax, 0x80010000\n" "mov cr0, eax\n"
		"lgdt %5\n"
		"push 0x08\n" "push offset 1f\n" "retf\n"
		"1: mov eax, 0x10\n" "mov ss, eax\n" "mov ds, eax\n" "mov es, eax\n"
		"xor eax, eax\n" "mov fs, eax\n" "mov gs, eax\n" "lldt ax\n"
		"mov esp, edx\n"
		"xor ebp, ebp\n"
		"push esi\n" "push edi\n"
		"call ebx\n"
		: : "c"((TUint32)KernPd), "d"(initSp), "b"(k.iEntryPoint), "D"(romLin), "S"((TUint32)KSuperPageLinAddr), "m"(gdtr)
		: "eax", "memory");
	Die("kernel entry returned");
	}
