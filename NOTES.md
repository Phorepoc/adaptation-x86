# adaptation-x86 bring-up notes

## Stage 5 (2026-12-03): i686 euser.dll is built

Branches `fix/i686-userland` (local, D:/Build/x86): core `b023a7d`, `dd6aea7`; pdk `3204b1c`, `adb38d2`, `9d7a237` + the
veneer fix.
- `tools/toolchain/build_ehrt_lp64.sh i686`: a non-PIC libsupc++/libgcc_eh from GCC 13.3's own source (the Ubuntu
  32-bit libsupc++ is PIC: R_386_GOTPC/GOTOFF). build_euser_x32/build_mmp_x32 use `$BUILD/ehrt-i686/libsupc++.a`.
- core `os/toolchain/x32/census_arch.sh`: ONE switch sourced by the euser/efsrv/hal/efile/estart census scripts.
- build_euser_x32 owns the i686 switch for its dependents (run_script passes ARCH=i686; i686_entry() = the 2010
  uc_dll.cia/uc_exe.cia + their .cpp halves; i686_set_uid3() writes a DLL's UID3 at entry+12, as the 2010 elf2e32);
  x32_client_dll (efsrv, hal), build_efile_x32, build_estart_x32 take it; devlink i686 veneers `jmp *slot`.

Results (`--arch i686`, PHOREPOC_BUILD=D:/Build/x86/build-i686, PHOREPOC_ADAPTATIONS=adaptation-pc for the board HAL
files for now):
- euser.dll: X32 EUSER DLL OK -- 2549 ordinals, 2538 real, 3895 code relocs, entry header OK. Link stubs left:
  __CTOR_LIST__/__DTOR_LIST__ (from uc_dll.cpp's static-ctor walk: needs the link script's lists, as ekern.lds has),
  __divmoddi4/__udivmoddi4 (link the 32-bit libgcc.a).
- estart.exe: links and packs (22956 B, entry header OK); FAIL only because efsrv's export sidecar is missing.
- efsrv / efile census: `f32plugin.h` not found -- an exported header: run `tools/epoc32_export.py` for kernelhwsrv
  into the build tree first (as make_phorepoc_rom.sh does), then casefix.
- hal census: not clean, not yet looked at (/b/hal-census).

Next: epoc32_export + the four core images, then eshell (build_eshell_exe.py / build_mmp_x32 --arch i686), then
rombuild.py --section for i686 (PRSC v4) and the PRSC branch of the x32 xboot.cpp ported into xboot.cpp, boot to eshell.

## State (2026-12-03, stage 3): tick running, a ring-3 process prints on COM1

`qemu-system-i386 -m 256 -kernel ekern.elf` (90 s run, KBOOT trace on):

    K:NKII: ID=02 F=00000002 V=032 HWID=00000002   (the PIT tick, IOAPIC pin 2, vector 0x32)
    0:Read initial system time / s2000=849630220     (the CMOS clock, real date)
    0:xk: tick bind -> ... / xk: tick enable -> 0
    0:CPU n: iUncached=c80011xx -> 00000000 ...      (per-CPU blocks, no NULL read)
    0:Secondary created
    0:[USERLAND] hello from ring 3 (i686): cs=0000001b sp=00403fc0
    0:[USERLAND] fast exec NTickCount=00000047  slow exec ThreadId(current)=0000000a
    0:[USERLAND] spun in ring 3 for ticks=000003e8   (1000 ticks = 1 s taken from user mode)
    0:[USERLAND] done -- parking in Exec::WaitForAnyRequest
    0:Resumed secondary / Null thread running... / Null calling Idle()

What stage 3 added (board/xk_variant.cpp, board/xk_minisec.cpp, xboot.cpp):
- System tick: the PIT at 1 kHz on ISA IRQ 0 = IOAPIC pin 2, through the 2010 NIrq layer (NKern::InterruptInit /
  InterruptBind / InterruptEnable); X86::SetIrqHandler(XkIrqDispatch) maps vectors >= 0x30 to NIrq ids; the ISR calls
  NTimerQ::Tick. The local-APIC timer stays the nanokernel's own (timeslicing, TIMESLICE_VECTOR). The adaptation-x64
  xk_irq.cpp tick was not needed as such: on i686 the 2010 nkern does the APIC side itself.
- The identity window (PDE 0) is unmapped in Init1; TSubScheduler::iUncached gets per-CPU blocks (only nk_bal's
  KBOOT trace reads it; with NULL it faulted at FAR=0x0c once the window was gone).
- The CMOS RTC from adaptation-x64 (read/write + Kern::SetInitialTimeHandler).
- exstart (kernel/exstart.cpp, KernelModuleEntry -> XkExstartEntry, its DFC re-bound to the supervisor queue) as a
  second extension, and the secondary efile.exe record pointing at minisec in the ROM's .utext (EXE, data base
  KUserLocalDataBase, 8 KiB stack). minisec uses the 2010 exec ABI directly (int 0x20/0x21, eax/ecx/edx).

Next: a real ROM (pdk rombuild with R_386 relocations, euser -m32 with the 2010 euser/epoc/x86 .cia), efile.exe +
estart, then the text shell; board drivers (UART LDD/PDD, ATA, keyboard, display) from adaptation-x64; SMP APs.

## Stage 2 (2026-12-03): the 2010 kernel boots to its null thread

`ekern.elf` (Multiboot v1) in `qemu-system-i386 -m 256 -kernel ekern.elf`: the bootstrap (`os/kernel/x86/xboot.cpp`,
2-level IA-32 paging, the flexible model's 32-bit layout) builds the address space, super page, CPU page GDT and ROM
header, turns paging on and calls `_E32Startup`. The 2010 kernel's own boot trace (KBOOT, `__EARLY_DEBUG__` = its COM1
`DebugOutputChar` from kernel/x86/cutils.cia) then runs through:

    K:KernelMain / CreateVariant / Variant installed / VIB ... iMaxTimerClock=128000
    K:K::InitialiseMicrokernel() / MM::Init1 / Mmu::Init1 / A::Init1 / X86::Init1Interrupts (IDT, TSS, IOAPIC)
    0:Mmu::Init2 ... PageTableAllocator / PageDirectoryAllocator / Mmu::Init2Final / A::Init2
    0:K::Init3 / MM::Init3 / DPager::Init3 / DRomMemoryManager::Init3 / InitNvRam / NTimerQ::Init3
    0:A::Init3 / Starting kernel extensions (xext) / DPager::InitCache / InitLB / StartPeriodicBalancing
    0:Null thread running... / Null calling Idle()

(Stage 2 stopped there: no tick, no secondary process. Both done in stage 3.)

Variant: `board/xk_variant.cpp` -- the minimal Asic (cold reset, nominal 1 GHz VIB, MsTickPeriod 1000, no HAL).

## Stage 1 (2026-12-03)

- `recipes/kernel.sh` compiles the 2010 IA-32 SMP kernel with GCC 13 `-m32 -march=i686 -masm=intel`: nkernsmp
  (+ nkernsmp/x86), kernel (+ kernel/x86), klib (+ klib/x86), common (+ common/x86), the flexible memory model
  (+ flexible/x86, flexible/mmu/x86). 132 translation units, 0 failures; `ld -r` gives `kernel.o` (~1.1 MB) with
  no unresolved symbols once libgcc is linked.
- `ekern.elf` (Multiboot v1, loaded at 1 MiB, paging off) boots in `qemu-system-i386 -kernel`: COM1 prints
  `PHOREPOC i686 BOOT` and `xk_entry: C++ up, multiboot magic=2BADB002 ...`. The kernel object is linked in but
  not entered yet.

Build + run (container `phorepoc-base-a64:latest`, the 2010 tree read-only from volume `cloc`):

    docker run --rm -v cloc:/w:ro -v D:/Build/x86:/x phorepoc-base-a64:latest bash -c \
      'KOUT=/x/out bash /x/adaptation-x86/recipes/kernel.sh && qemu-system-i386 -kernel /x/out/ekern.elf -nographic'

## Fixes (each an overlay copy of the 2010 file, or a build setting)

1. `include/cpudefs.h`: `__NAKED__` was empty for `__X86__ && __GCC32__` ("GCC does not support naked functions on
   X86"); the 2010 GCC relied on no prologue being emitted. GCC 13 emits frames and clones/inlines the functions,
   which duplicated asm labels (`sl_lockonly_loop` ... in ncutilf.cia). Now `__attribute__((naked))`.
2. `nkernsmp/x86/ncutils.cia`: `"i"(addressof_CrashState)` -- a `const TLinAddr` initialised from an address is no
   longer a constant expression -> "impossible constraint". Uses `"i"(&::CrashState)`.
3. `kernel/x86/cexec.cia`: the same for `K_PanicCurrentThread` -> `"i"(&K::PanicCurrentThread)`.
4. `common/x86/atomics.cia`: the asm jumps used the leading-underscore (PE/COFF) names (`jmp ___e32_atomic_...`);
   ELF has no prefix. The underscore is dropped.
5. Build: `__fastcall`/`__cdecl`/`__stdcall` mapped to GCC's i386 attributes in `port_prelude.h` (the asm relies on
   fastcall's ecx/edx); `-fno-use-cxa-atexit` (no `__cxa_atexit`/`__dso_handle` in the kernel); libgcc for
   `__udivmoddi4`; `__CTOR_LIST__` defined by `ekern.lds`; `nkernsmp/x86/nk_entry*` excluded (the standalone nkern
   test entry; duplicates `k_entry`).

## Stage 2 fixes / decisions

6. `-D_DEBUG -D__EARLY_DEBUG__` (KBOOT traces + the 2010 early COM1 output); `TRACE=` sets the ROM trace mask
   (default 0x80000002: KBOOT = bit 1). `mpager.cpp` gets `-fno-access-control` (a _DEBUG-only private access old
   GCC did not check).
7. `board/xk_glue.S`: the _DEBUG spin-lock order checks are called from asm as `_spin_lock_entry_check` etc.
   (leading underscore, as fix 4); tail-jump glue to the ELF names.
8. GDT: the kernel expects the bootstrap's GDT at the start of the CPU page (bootcpu.asm SetupGDT: ring-0
   code/data, ring-3 code/data limited to KUserMemoryLimit) -- `ltr 0x28` faulted (#GP) on the boot.S GDT. xboot.cpp
   now writes it and reloads the segments after paging is on.
9. `ekern.lds`: `__CTOR_LIST__` is win32crt.h's format ([0] = -1, constructors, 0); `__DTOR_LIST__` likewise.
10. `boot.S` remaps + masks the 8259s and loads a flat GDT before kmain.

## Known issues seen in the trace

- `CPU n: iUncached=00000000 -> f000ff53 ...`: the VIB has no iUncached pointers, the kernel reads through NULL --
  the 4 MiB identity window at linear 0 is still mapped, so it reads the BIOS IVT. The variant must provide per-CPU
  uncached blocks (or the identity window must go after boot).
- `Could not read initial system time` -- the variant's RTC is a stub (adaptation-x64's CMOS RTC code ports as is).

## Next steps
0. System tick: the 2010 nkernsmp/x86 expects the local-APIC timer driven by the variant (ncirq / nctimer); port
   adaptation-x64's xk_irq.cpp tick + PIT calibration (32-bit: only TUint64 arithmetic and asm differ).

1. The 32-bit bootstrap: the 2010 one is MASM (`kernel/x86/boot*.asm`). Port its logic (or adapt the amd64
   `xboot.cpp` of adaptation-x64 to 2-level/PAE paging) to build the super page, the page tables at the flexible
   model's 32-bit layout and the ROM header, then jump to `_E32Startup` (kernel/x86/k_entry.cia).
2. The board: bring the portable PC drivers over from adaptation-x64 `os/kernel/x86/board` (interrupts/APIC, timer,
   UART, ATA, display, keyboard); ~130 amd64-only lines (boot.S, xk_aptramp.S, xk_vectors.S, xk_entry.cpp,
   xk_threaddump.cpp, xk_smp.cpp) need 32-bit versions. The `X86` variant (Asic) the 2010 kernel calls.
3. Verify runtime behaviour of the naked functions (fastcall arguments, `THISCALL_PROLOG*`) with a first nkern test.
4. Userland: x32 toolchain with `-m32`, the 2010 `euser/epoc/x86` .cia in place of `x64user`; the pdk ELF->E32Image
   converter needs the R_386_* relocations. ROM via the pdk rombuild, then a text shell.

## Stage 4 (2026-12-03): the i686 userland toolchain (in progress)

Local branches `fix/i686-userland` in D:/Build/x86/core and D:/Build/x86/pdk (not pushed):
- core `b023a7d`: `os/toolchain/x32/euser_census_x32.sh` ARCH=i686 -- the 2010 IA-32 .cia back end (uc_exec, uc_trp,
  uc_utl, uc_i64, uc_realx, cmem, atomics) in place of the amd64 siblings, -m32 -march=i686 -D__X86__, with
  `os/toolchain/i686/` first (cpudefs.h naked functions, atomics.cia ELF names). All 89 euser TUs compile.
- pdk `3204b1c`: `elf.py` reads EM_386 (R_386_32 absolute; R_386_PC32/PLT32 PC-relative; REL records);
  `build_mmp_x32.py --arch i686` (same registry path: -m32 flags, -D__X86__, i686 include dir, no x64user shadow,
  ld -m elf_i386, 32-bit libsupc++, 2010 uc_exe.cia/uc_dll.cia entries, i686 work/image dirs). Untested on a component.
- pdk (next commit): `build_euser_x32.py --arch i686` (run with its own PHOREPOC_BUILD): census, uc_dll.cia entry with
  UID3 patched at entry+12 (the 2010 elf2e32 did this), elf_i386, va_list mangles `Pc`; `__stack_chk_fail_local`.
  Stops at the link: 10 R_386_GOTPC (+GOTOFF) from the Ubuntu 32-bit libsupc++.a (built PIC). Fix: build the four
  typeinfo members (class_type_info, si_/vmi_class_type_info, tinfo) from libsupc++ source non-PIC (the cxxrt project
  has the recipe for other arches), or have elf.py resolve GOTPC/GOTOFF when the GOT is in the code segment.

Run: `docker run --rm -v cloc:/w:ro -v D:/Build/x86/core:/c -v D:/Build/x86/pdk:/p -v D:/Build/x86/build-i686:/b
phorepoc-base-a64:latest bash -c 'PHOREPOC_CORE=/c PHOREPOC_SYMBIAN=/w/core/symbian PHOREPOC_BUILD=/b python3
/p/tools/emitter/build_euser_x32.py --arch i686 /b/euser.dll'`

Then: euser.dll -> efsrv/efile/estart/eshell via build_mmp_x32.py --arch i686, the pdk rombuild for an i686 ROM
section (PRSC v4, as the x32 bootstrap reads it: port that branch of the x32 xboot.cpp), eshell on COM1.


## Stage 6 -- the i686 user base images (2026-12-03)

With the pdk/core `fix/i686-userland` branches (local), `--arch i686` builds all five base images cleanly
(census 0 FAIL, self-check 0 unclassified relocs, header check OK):
euser.dll (2549 ordinals, 0 link stubs), efsrv.dll, hal.dll (this repo's os/board/hal files), efile.exe, estart.exe.
Prerequisites in the build dir: `epoc32_export.py` (the census scripts fall back to the exported epoc32/include
for kernel/hal_int.h, f32plugin.h ...). Open: the eh linker scripts' `__CTOR_LIST__` is not 0-terminated
(eh_frame follows init_array) -- an i686 module with static constructors and EH needs a terminator.

Next: the text-shell closure (econs, ektran, domaincli, ewsrv, edisp, ekdata, eshell, elocal) via
`build_mmp_x32.py --arch i686`; `rombuild.py --section 0x80400000`; the PRSC branch of the x32 xboot
(an embedded .uimage section, iSecondaryFile = efile.exe, root dir list); then eshell (its console is
ewsrv/edisp, so COM1 needs a serial console or a framebuffer check).

## Stage 7 -- eshell in qemu-system-i386 (2026-12-03)

The text-shell ROM boots to the 2010 ESHELL prompt (`docs/eshell-i686.png`, a QEMU screendump):
"ESHELL 0.01(4011) CFG=UREL / Cold Reset / C:\>" in VGA text mode.

Chain: xboot finds the 'PRSC' ROM section at 0x80400000 (board/xk_uimage.S, `ROMSECT=<romsect.bin>`), efile.exe
is the secondary, it starts estart, estart mounts the RAM drive (C:) and starts ewsrv, which starts eshell.
- ROM section: pdk `rombuild.py --section 0x80400000 --exe-data-base 0x00400000` (the IA-32 flexible model's
  KUserLocalDataBase; the x32 default 0x70000000 faults KERN 77, EProcessDataAddressInvalid).
- The display HAL (board/xk_display.cpp): VGA text only, the 0xA0000 window mapped user-RW, for edisp's vgatext.cpp.
- Local media (board/xk_media.cpp): the unmodified locmedia + medint/iram.cpp linked in (UserHal::DriveInfo; ESTART_7 -5
  without it).
- User code needs the real IA-32 conventions: uc_exe.cia jumps to RunThread with ecx/edx (__fastcall); core
  toolchain/i686 cpudefs.h maps __fastcall/__cdecl/__stdcall to the GCC attributes.

Run: kernel.sh with `ROMSECT=/b/rom/romsect.bin`, then `qemu-system-i386 -m 256 -kernel ekern.elf -vga std` and
a monitor `screendump`. Next: keyboard input (PS/2 -> ewsrv), the ATA disk, SMP secondaries.

## Stage 8 -- keyboard, ATA disk (2026-12-03)

- PS/2 keyboard (board/xk_keyboard.cpp): i8042 on ISA irq 1 = IOAPIC pin 1 through the NIrq layer, a DFC feeding
  Kern::AddEvent, the Syborg set-1 table cut out of syborg_keyboard.h by the recipe. Proven with QEMU `sendkey`:
  `dir` lists C: (docs/eshell-dir-i686.png). QEMU's keymap is UK through ekdata: `\` is `sendkey less`, not `backslash`.
- ATA disk (board/xk_ata.cpp, ported from adaptation-x64): with a primary master present it is C: on local drives 0-3
  and the RAM drive is not started; the slave is the card on local drive 4. estart.txt (os/board, ROM
  Z:\sys\data\estart.txt) maps C: = ELOCAL FAT, FS_FORMAT_CORRUPT.
  Detected and partitioned ("1 partition, type 06"), but a BLANK disk does not mount and `format c:` fails with
  KErrArgument ("Invalid combination of formatting parameters") in the 2010 elocal formatter -- open. Changes from
  the x64 file: the internal disk is KMediaAttFormattable and iExtraInfo is cleared. Next: trace CFatFormatCB
  (__PRINT is compiled out: add a probe), or provision the image with a FAT16 volume host-side (no mkfs.fat in the
  base image) to prove persistence first.
- Not started: secondary CPUs.

## Stage 9 -- persistent C: (2026-12-03)

Same setup as adaptation-x32/x64: the disk is provisioned on the host, not formatted on the device.
`os/tools/phorepoc-x86/make_disk.sh` (copied from adaptation-x32: MBR + one FAT32 partition from sector 2048, mtools,
README.TXT + Data\), and estart.txt now mounts C: (and the card F:) with the real EFAT32 (efat32.fsy, the
registry's `efat32` with its sl_vfat.cpp shim, built `--arch i686`, added to the ROM section).
Proof (docs/eshell-persistent-c-i686.png): boot 1 `md keep`; boot 2 (a new QEMU run on the same image) `dir` lists
Data, keep (19:26) and README.TXT.
- eshell's command is `md`, not `mkdir` ("Not found" = unknown command).
- xk_ata.cpp differs from the x64 file in two Caps fields (KMediaAttFormattable on the internal disk, iExtraInfo
  cleared) left from the on-device format attempt; the elocal (FAT16) formatter's KErrArgument is not pursued: C: is FAT32.

ROM: rombuild adds `--xip Sys\Bin\efat32.fsy=...` and `--data Sys\Data\estart.txt=os/board/estart.txt`.
QEMU: `-drive file=disk.img,format=raw,if=ide,index=0`.

Next: secondary CPUs. The 2010 code is complete on the kernel side (nkernsmp/x86/nccpu.cpp NKern::BootAP: warm-reset
vector 0x467 + CMOS 0xF, SApInitInfo at KApBootPage 0xC000, INIT/SIPI, _ApMain expects edi = &SApInitInfo). Missing,
from the bootstrap the 2010 drop does not ship: the 16-bit code in SApInitInfo::iCode (load iTempGdtr, CR4/CR3/CR0, far
jump to 32-bit, edi = iLinAddr, jump iRgs.iEip), a linear mapping of 0xC000-0xFFFF and 0x467 kept past
UnmapIdentityWindow (xmmu.cpp ApTrampolinePage = KApTrampolinePageLin), and GetCpuBootData reporting the MADT CPUs.

## Stage 10 -- secondary CPUs (2026-12-03)

`-smp 4`: all four CPUs come up through the 2010 NKern::BootAP (docs/smp4-boot-i686.txt: "Init: cpu=1..3",
"A::Init2AP()" on each), and eshell runs on top with C: persistent (docs/eshell-persistent-c-i686.png, re-run with
xk_ata.cpp back to the adaptation-x64 Caps reply: boot 1 `md keep`, boot 2 `dir` lists it).
- xboot.cpp `XkApStart`: the real-mode code BootAP expects in SApInitInfo::iCode (the 2010 bootstrap is not in the
  drop) -- from 0C00:0000 lgdt the temporary GDT, CR4/CR3/CR0 (PE+PG together), far jump to its 32-bit half at the
  identity address, segments, edi = KApBootPage, iBootFlag = KBootFlagMagic, jump iRgs.iEip (_ApMain). Copied to
  0xC000 once; the warm-reset page (phys 0) mapped at KApTrampolinePageLin.
- The AP start pages need a linear mapping at 0xC000 when BootAP writes them: a page table in the LAST start page
  (0xF000, low memory outside the RAM bank -- a bank page that nothing maps is handed out again by the RAM allocator,
  which is what the first attempt hit) goes into PDE 0 when A::InitAPs asks for the CPUs (GetCpuBootData).
- CPUs: the RSDP found by scanning the EBDA and 0xE0000-0xFFFFF (Multiboot v1 has no ACPI tag), RSDT -> MADT local
  APICs; the super page's reserved words carry the list (board/xk_board.h).
Next: the per-CPU tick/IPIs under load (only CPU 0 has the PIT), the APIC timer, ATA IRQ instead of polling.

## Stage 11 -- the per-CPU local-APIC timer (2026-12-03)

The 2010 IA-32 SMP kernel already runs each CPU's local-APIC timer itself (nkernsmp/x86/ncirq.cpp HwInit1/HwInit2AP:
divide-by-128, TIMESLICE_VECTOR) as its timeslice timer, scaled by the variant interface block's iMaxTimerClock; the
system tick stays the PIT on CPU 0 (the 2010 design; the amd64 board's per-CPU APIC tick replaces a kernel that has no
such timer). The board now MEASURES the block's clocks instead of nominal values (xk_variant.cpp CalibrateClocks: one
10 ms PIT channel-2 gate counts the APIC timer and the TSC): QEMU TCG -smp 4 reports APIC input 1004019200 Hz, TSC
1995662 kHz; all CPUs online, eshell runs.

## Stage 12 -- the S^3 UI closure with --arch i686 (2026-12-03)

`build_mmp_x32.py --arch i686 --all` after the package pipeline's prep (epoc32_export --all, mbg --all,
build_mmp --rsc --all, casefix --all, --rsc again): **1847 components, 1830 images written, 10 failed**
(estlib, libc, libstdcpp, memman -- Open C/STLport on IA-32: size_t/time_t, "no long long type"; browserlauncher,
podcastengine, bt_v2, mbufmgrimpl, comsdbgsvr -- logging/debug macros; pheeh -- lld wants __stack_chk_fail_local).
First pass, before the fixes: 766 written / 1074 failed, almost all missing headers because the export had aborted.
pdk fixes (fix/i686-userland): i686 DLLs link up_dll_tls/up_dll_file (Dll::Tls was an unimpl stub in 29 images);
casefix skips a link name the build file system cannot hold (a backslash name on an NTFS bind mount aborted the
whole export). Remaining link stubs are mostly providers among the 10 failures. Not yet: the BOOT=ssm ROM, the
framebuffer display HAL and the PS/2 mouse on this board.

## Stage 13 -- UI closure in a Docker volume

The build tree moved from the NTFS bind mount into the Docker volume `build-i686v` (as CI does), so casefix's
case links work again. Full `build_mmp_x32.py --arch i686 --all`: 1847 components = 1838 written + 7 data-only
(`targettype none`, nothing to link: ssmcmdlists, foldersuite, errorresgt, tlsproviderconfig, eshellreg,
securityconfig, tzlocalizationrscfactory) + 2 failures, both since fixed and rebuilt (libstdcpp, memman).
The logging-macro failures of the bind-mount build (DP1, LOG_ENTERFN, RFileLogger, RMBuf, ...) were wrong-case
header lookups -- gone in the volume, no extra -D needed. Fixes (core / pdk `fix/i686-userland`):
- core `os/toolchain/i686/xu_setjmp.cpp`: cdecl setjmp/longjmp for ESTLIB (estlib, libc);
- STLport `stlcomp.h`: the GCC configuration for `__i386__` too (libstdcpp);
- pdk: the self-built non-PIC `libgcc_eh.a`/`libsupc++.a` for i686 (pheeh: `__stack_chk_fail_local`);
- pdk: `-D__NO_ALLOC_DECLARATIONS__` on uc_dll.cpp for own_new components (libstdcpp duplicate new/delete);
- core registry: memman `-Ui386` (fast_malloc's AT&T asm vs -masm=intel).
Next: the framebuffer display HAL + PS/2 mouse from adaptation-x64, the BOOT=ssm ROM.

## Stage 14 -- framebuffer, PS/2 mouse, the BOOT=ssm UI ROM

- `--all` re-run in `build-i686v`: 1840 written, 0 failed (+ 7 data-only components).
- Display: the amd64 board's display HAL (`xk_display.cpp`, renamed X64 -> Xk). The image is Multiboot v1 from QEMU
  `-kernel` (no GRUB framebuffer), so `xk_fb.cpp` finds the Bochs VBE adapter on PCI (1234:1111 / 80ee:beef, BAR0)
  and sets a 32 bpp DISPI mode into the same super-page words (`KXkSuperFb*`); no VMware SVGA (stubs).
  `XKDISP="-DXK_SCREEN_W=360 -DXK_SCREEN_H=640 -DXK_SCALE=1"` = the phone screen. eshell renders through
  CScreenDriverTemplate: docs/eshell-framebuffer-i686.png.
- Input: the amd64 board's i8042 driver (keyboard + PS/2 mouse + the software cursor) over an `XkInterrupt` shim
  (`xk_interrupt.h`, NIrq on IOAPIC pins 1/12); the absolute pointers (VMMDev/vmmouse) are stubs so far:
  docs/eshell-mouse-i686.png (`dir` typed, cursor moved by `mouse_move`).
- Board data: the PC board files come from the adaptation-pc layer (`PHOREPOC_ADAPTATIONS=adaptation-x86:<pc os/>`),
  as on x32; its registry is left out (it EXTENDs components of layers not built here).
- ROM: pdk `make_phorepoc_rom.sh` ARGS_ONLY=1 BOOT=ssm ROM_ARCH=i686 (1740 images, the pc board's CED-built CommsDat)
  + the i686 core images, `PRUNE_UNRESOLVED=1` (7 images need mesa's libEGL/libGLES). 72 MB section; ekern.lds no
  longer confines .uimage to the 30 MB ROMV region. TRACE=0 (KBOOT's per-page lines take minutes on serial).
- Boot (`-m 512 -smp 2`, fresh FAT32 C:): SSM runs (the fake modem TSY answers requests), then
  `FAULT: KERN 0x00000004` after a `2000F8EF:00000001` line; the screen is still black: docs/ssm-fault-i686.png.
  Next: decode that fault (which thread / process, KERN 4) against the x32 image's same boot.

## Stage 15 -- past FBSERV and WSERV

- KERN 4 = ESystemThreadPanic: `fbserv.exe::!Fontbitmapserver Panic FBSERV -15` (TRACE=0x80000000 = KPANIC
  only). A LEAVE_TRACE euser showed CFontStore::ConstructL leaving -5 at `UserHal::MachineInfo`: this variant had no
  EHalGroupVariant. Now it answers EVariantHalVariantInfo (+ debug port get/set), as the amd64 board's.
- Next: `WSERV-INTERNAL 13` (EWsPanicFailedToInitialise, nonnga screen.cpp:1022): the generic draw device allows
  no 90-degree rotation (wsini mode 2). The pc board's registry swaps scdv for the OMAP draw device with its own
  scnew.cpp (adaptation-pc os/src/phescdv). With that registry in the layer view (locally its catalogue_get
  extension commented out: the catalogue layer is not built here) WSERV starts and the screen turns white:
  docs/ssm-white-i686.png. (phesvgatest does not compile for i686; not in the ROM.)
- Now: `sqlsrv.exe::!SQL Server` takes a page fault at EIP=6257097a (a bogus return / call target, EBP=0000013f),
  KERN-EXEC 3; tzserver then dies -2, AknSkins finds no skin, and SSM ends in `FAULT: Power Management 0`.

## Stage 16 -- the catalogue layer; the SQL server

- Layers as on x32: `PHOREPOC_ADAPTATIONS=adaptation-x86:adaptation-pc:catalogue` (catalogue at adaptation-pc's
  board.lock pin 481b82f); adaptation-pc's registry is used whole (its OMAP draw device). `catalogue` (phestore)
  needs its .rsg from the resource prep (not re-run yet); pheget builds.
- pdk: i686 links now end with libgcc.a: GCC 13 calls `__udivmoddi4` / `__divmoddi4`, which the 2010 IA-32 entry
  runtime (uc_exe/uc_dll.cia: __divdi3, __moddi3 ...) lacks; 8 images (sqlite3, sqlsrv, libc, libcrypto ...) had
  them as link stubs.
- sqlsrv still faults. A bring-up stack dump on user exceptions (a local, uncommitted copy of nkernsmp/x86/ncthrd.cpp)
  shows: `sqlite3SymbianLibInit` -> `sqlite3_initialize` returns an error (not NOMEM: the -2 then returned), the
  cleanup runs (RFs::Close, delete), CSqlServer::ConstructL leaves -2, and the thread then returns to a garbage
  address (EBP=0000013f) -- i.e. two problems: why sqlite3_initialize fails on i686, and the leave unwinding through
  this frame. Next: trace sqlite3_initialize's failing step (MallocInit's xInit through sqlite3_config's varargs,
  sqlite3_os_init) and the TRAP/Leave register restore (2010 IA-32 euser) with the leave going through C frames.

## Stage 17 -- VirtualBox: the VMware SVGA II display

- The image boots in VirtualBox from a GRUB ISO (`multiboot /boot/phorepoc.elf`; the Multiboot v1 header needs no
  video request: the board sets the mode itself). VM: 512 MB, 2 CPUs, PIIX4 IDE with the C: disk, `vmsvga`, COM1 to a
  file -- the amd64 test VM's settings.
- With `vboxvga` the boot stalled after the modem registered (window server never drew); with `vmsvga` the board
  found no adapter (VGA text). Fix: the amd64 board's VMware SVGA driver (`xk_vmwsvga.cpp`), xk_fb accepts
  15ad:0405 (framebuffer = BAR1, mode through DISPI), and `XkInterrupt` binds PCI-routed pins level-low + shared.
  The boot then passes the old stall (raster cache, SVGA UPDATEs, display monitor).
- Framebuffer bandwidth in VirtualBox is ~35 MB/s on both boards (amd64 too), so that number is not the cause.
- The second VirtualBox cost: the 2010 SMP nanokernel finds the current CPU by reading the local APIC ID (MMIO) on
  nearly every call, and VirtualBox emulates each read (the amd64 board measured ~27700 cycles vs 173 for STR,
  X4.23). Overlays `nkernsmp/x86/{ncsched,ncthrd,ncutilf,ncutils}.cia` replace the 22 reads with STR + a table from
  the TSS selector to the same APIC ID register value; `ncthrd.cpp` fills it before each CPU's LTR. A 360x360 icon
  rastered in 11.4 s before, 1.35 s after; the image boots to the home screen in VirtualBox (2 CPUs, 512 MB).
