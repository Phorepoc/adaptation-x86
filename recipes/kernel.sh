#!/usr/bin/env bash
# Copyright The Phorepoc Authors
# SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

# recipes/kernel.sh -- build the i686 (IA-32) kernel of Phorepoc: the 2010 IA-32 EKA2 port (nkernsmp/x86, kernel/x86,
# memmodel/epoc/flexible/x86 + mmu/x86, klib/x86, common/x86), unmodified, compiled with GCC -m32 -masm=intel (their
# asm() bodies are the __GCC32__ branch), plus the portable kernel, klib, common and the flexible memory model.
# Runs on Linux inside the toolchain container (gcc with -m32 support).
#
# Paths: KHS = the 2010 kernelhwsrv checkout (default /w/core/symbian/kernelhwsrv), KOUT = the output directory.
# Settings: ONLY=<regex> limits the compile to matching sources (iteration), KEEP_GOING=1 counts failures instead of
# stopping.
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"
KHS="${KHS:-/w/core/symbian/kernelhwsrv}"
KOUT="${KOUT:-$HERE/../out}"
[ -d "$KHS/kernel/eka" ] || { echo "kernel.sh: missing $KHS/kernel/eka" >&2; exit 1; }
PORT="$HERE/os/kernel/x86/port"
mkdir -p "$KOUT"; t0=$(date +%s)

echo "[view] the 2010 kernel source + this repository's overlays"
EKA="$KOUT/eka"; rm -rf "$EKA"; mkdir -p "$EKA"
cp -r "$KHS/kernel/eka/." "$EKA/"
[ -d "$HERE/os/kernel/eka" ] && cp -r "$HERE/os/kernel/eka/." "$EKA/"

echo "[kinc] kernel include shims + exec tables"
KINC="$KOUT/kinc"; rm -rf "$KINC"; mkdir -p "$KINC/kernel"
echo "#include \"$EKA/include/heap_hybrid.h\"" > "$KINC/kernel/heap_hybrid.h"
echo "#include \"$KHS/halservices/hal/inc/hal_int.h\"" > "$KINC/kernel/hal_int.h"
SHIM="$(mktemp -d)"; trap 'rm -rf "$SHIM"' EXIT
printf '#!/bin/sh\nargs=""\nfor a in "$@"; do case "$a" in -I-|-lang-c++) ;; *) args="$args $a";; esac; done\nexec g++ -E -x c++ $args\n' > "$SHIM/cpp"
chmod +x "$SHIM/cpp"
( cd "$EKA/kernel" && PATH="$SHIM:$PATH" perl genexec.pl -i execs.txt \
    -e "$KINC/kernel/exec_enum.h" -u "$KINC/kernel/exec_user.h" -k "$KINC/kernel/exec_kernel.h" ) || exit 1

CXX="g++ -m32 -march=i686 -masm=intel -ffreestanding -fno-pic -fno-pie -fno-stack-protector -nostdinc -std=gnu++03 \
     -fno-exceptions -fno-rtti -fno-lifetime-dse -fno-strict-aliasing -fno-delete-null-pointer-checks \
     -w -mgeneral-regs-only -O2 -fno-builtin -fno-tree-loop-distribute-patterns -fno-use-cxa-atexit"
DEFS="-D__CPU_X86 -D__X86__ -D__GCC32__ -D__EPOC32__ -D__SYMBIAN32__ -D__KERNEL_MODE__ -D__IN_KERNEL__ -D_UNICODE \
      -D__SMP__ -DMONITOR_THREAD_CPU_TIME -D_DEBUG -D__EARLY_DEBUG__ -DXBOOT_TRACE_MASK=${TRACE:-0x80000002} -D__MEMMODEL_FLEXIBLE__ -DMM_FLEXIBLE"
MM="-I $EKA/include/memmodel/epoc/flexible -I $EKA/memmodel/epoc/flexible -I $EKA/memmodel/epoc/flexible/mmu \
    -I $EKA/include/memmodel/epoc/mmubase -I $EKA/memmodel/epoc/mmubase"
INCS="-I $EKA/nkernsmp/x86 -I $EKA/include/nkernsmp -I $EKA/include/nkernsmp/x86 -I $EKA/include -I $EKA/include/kernel \
      -I $EKA/include/kernel/x86 -I $EKA/include/memmodel/epoc $MM -I $EKA/include/memmodel/epoc/flexible/x86 \
      -I $EKA/memmodel/epoc/flexible/mmu/x86 -I $EKA/memmodel/epoc -I $EKA/klib -I $EKA/common \
      -I $KHS/halservices/hal/inc -I $KINC -I $KINC/kernel -I $PORT"
PRE="-include $PORT/port_prelude.h -include e32def.h"
OBJ="$KOUT/obj"; rm -rf "$OBJ"; mkdir -p "$OBJ/k"
fails=0
cc() {	# cc <obj dir> <extra flags> <source>
  local o="$1/$(echo "${3#$EKA/}" | tr '/' '_' | sed 's/\.[^.]*$//').o"
  [ "${3##*.}" = cia ] && o="${o%.o}_cia.o"
  $CXX $DEFS $INCS $PRE $2 -x c++ -c "$3" -o "$o" 2>"$o.log" || { echo "FAIL ${3#$EKA/}: $(grep -m1 'error' "$o.log" | cut -c1-220)"; fails=$((fails+1)); }
}

echo "[ekern] kernel, klib, common, flexible memory model, nkernSMP + the 2010 IA-32 back end"
TUS="$(cd "$EKA" && ls kernel/*.cpp klib/*.cpp klib/x86/*.cia klib/x86/*.cpp kernel/x86/*.cpp kernel/x86/*.cia \
        memmodel/epoc/flexible/mmu/x86/*.cpp memmodel/epoc/flexible/mmu/x86/*.cia \
        memmodel/epoc/flexible/x86/*.cpp memmodel/epoc/flexible/x86/*.cia common/x86/*.cia common/x86/*.cpp \
        nkernsmp/x86/*.cpp nkernsmp/x86/*.cia 2>/dev/null)
common/alloc.cpp common/array.cpp common/des8.cpp common/mem.cpp common/heap_hybrid.cpp common/debugfunction.cpp common/secure.cpp
nkern/nklib.cpp nkernsmp/nkern.cpp nkernsmp/nkerns.cpp nkernsmp/sched.cpp nkernsmp/dfcs.cpp nkernsmp/nk_timer.cpp nkernsmp/nk_irq.cpp nkernsmp/nk_bal.cpp
$(cd "$EKA" && ls memmodel/epoc/*.cpp memmodel/epoc/flexible/*.cpp memmodel/epoc/flexible/mmu/*.cpp \
  memmodel/epoc/mmubase/kblockmap.cpp memmodel/epoc/mmubase/ramalloc.cpp memmodel/epoc/mmubase/defragbase.cpp)"
for tu in $TUS; do
  case "$tu" in kernel/exstart.cpp|kernel/x86/cmon*|kernel/x86/[dlvx]_entry*|kernel/crash*|kernel/smon*|kernel/kdebug.cpp|kernel/array_eabi.cpp|*monitor.c*|*/ncmonitor.c*|kernel/x86/boot*|nkernsmp/x86/nk_entry*) continue;; esac
  [ -n "${ONLY:-}" ] && ! echo "$tu" | grep -Eq "$ONLY" && continue
  f=""
  # GCC 2.9x did not check access in this _DEBUG-only friend use (DPager::iDebugFailContext)
  case "$tu" in */mpager.cpp) f="-fno-access-control";; esac
  cc "$OBJ/k" "$f" "$EKA/$tu"
done
echo "compiled in $(( $(date +%s) - t0 )) s, $fails failures"
[ "$fails" = 0 ] || { [ "${KEEP_GOING:-0}" = 1 ] || exit 1; }
ld -m elf_i386 -r -o "$KOUT/kernel.o" "$OBJ"/k/*.o 2>"$KOUT/ldr.log" && echo "kernel.o: $(stat -c %s "$KOUT/kernel.o") bytes"

echo "[board] Multiboot entry, bootstrap, variant + link"
B="$HERE/os/kernel/x86"; mkdir -p "$OBJ/b"; rm -f "$OBJ"/b/*
gcc -m32 -c "$B/boot.S" -o "$OBJ/b/boot.o" && gcc -m32 -c "$B/board/xk_glue.S" -o "$OBJ/b/xk_glue.o" || exit 1
# ROMSECT=<romsect.bin>: the prelinked ROM section (Z: + efile.exe as the secondary); unset = minisec
gcc -m32 ${ROMSECT:+-DROMSECT_BIN="\"$ROMSECT\""} -c "$B/board/xk_uimage.S" -o "$OBJ/b/xk_uimage.o" || exit 1
cc "$OBJ/b" "" "$B/xboot.cpp"
cc "$OBJ/b" "" "$B/board/xk_variant.cpp"
# XKDISP: the display HAL's make_ekern.sh-style switches, e.g. "-DXK_SCREEN_W=360 -DXK_SCREEN_H=640 -DXK_SCALE=1"
cc "$OBJ/b" "${XKDISP:-}" "$B/board/xk_display.cpp"
cc "$OBJ/b" "${XKDISP:-}" "$B/board/xk_fb.cpp"
cc "$OBJ/b" "-I $B/board" "$B/board/xk_vmwsvga.cpp"
cc "$OBJ/b" "" "$B/board/xk_media.cpp"
cc "$OBJ/b" "-I $EKA/drivers/locmedia -I $EKA/include/drivers -I $B/board" "$B/board/xk_ata.cpp"
# the PC set-1 -> EPOC standard-key table, verbatim from the Syborg baseport (its header drags in Syborg classes)
SY="${SY:-/w/core/symbian/symbian-2010/oss.FCL.sf.adapt.Qemu/baseport/syborg}"
awk '/KConvertCode\[\] *=/{on=1;next} on&&/^ *};/{print "}";exit} on{print}' "$SY/keyboard/syborg_keyboard.h" > "$OBJ/b/xk_kbdtable.inc"
[ "$(grep -c EStdKey "$OBJ/b/xk_kbdtable.inc")" -gt 50 ] || { echo "kernel.sh: keyboard table extraction failed"; exit 1; }
cc "$OBJ/b" "-I $OBJ/b ${XKDISP:-}" "$B/board/xk_keyboard.cpp"
cc "$OBJ/b" "" "$B/board/xk_absmouse.cpp"
MED="-I $EKA/drivers/locmedia -I $EKA/drivers/locmedia/traces -I $EKA/include/drivers"
cc "$OBJ/b" "$MED -DDbgMemDump=DbgMemDump_locmedia -DInitExtension=InitExtension_locmedia -DKernelModuleEntry=KernelModuleEntry_locmedia -DCreateLogicalDevice=CreateLogicalDevice_locmedia" "$EKA/drivers/locmedia/locmedia.cpp"
cc "$OBJ/b" "$MED" "$EKA/drivers/locmedia/dmasupport.cpp"
cc "$OBJ/b" "$MED -I $EKA/drivers/medint -I $B/board -DInitExtension=InitExtension_medint -DKernelModuleEntry=KernelModuleEntry_medint -DCreatePhysicalDevice=CreatePhysicalDevice_medint" "$EKA/drivers/medint/iram.cpp"
cc "$OBJ/b" "-fno-stack-protector" "$B/board/xk_minisec.cpp"
cc "$OBJ/b" "-DKernelModuleEntry=XkExstartEntry -DInitExtension=XkExstartInit" "$EKA/kernel/exstart.cpp"
[ "$fails" = 0 ] || exit 1
LIBGCC=$(gcc -m32 -print-libgcc-file-name)
ld -m elf_i386 -n -T "$B/ekern.lds" -Map "$KOUT/ekern.map" -o "$KOUT/ekern.elf" "$OBJ"/b/*.o "$KOUT/kernel.o" "$LIBGCC"    2>"$KOUT/ld.log" || { grep -o "undefined reference to .*" "$KOUT/ld.log" | c++filt | sort -u | head -60; grep -v "undefined" "$KOUT/ld.log" | head; exit 1; }
echo "ekern.elf: $(stat -c %s "$KOUT/ekern.elf") bytes"
