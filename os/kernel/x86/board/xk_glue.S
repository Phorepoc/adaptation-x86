// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later
/* xk_glue.S -- symbol-name glue for the 2010 IA-32 asm. Its .cia files were built by a toolchain with
 * leading-underscore C symbols (PE/COFF); a few asm() bodies call C functions by that spelling. ELF has no
 * prefix: these tail-jump to the real functions, leaving registers and stack exactly as the caller set them. */
.text
.macro glue name
.global _\name
_\name: jmp \name
.endm
glue spin_lock_entry_check
glue spin_lock_mark_acq
glue spin_unlock_entry_check
glue rwspin_rlock_entry_check
glue rwspin_rlock_mark_acq
glue rwspin_runlock_entry_check
glue rwspin_wlock_entry_check
glue rwspin_wlock_mark_acq
glue rwspin_wunlock_entry_check
.section .note.GNU-stack,"",@progbits
