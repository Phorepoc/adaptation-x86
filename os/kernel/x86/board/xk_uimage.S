/* Copyright The Phorepoc Authors
 * SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later */

/* xk_uimage.S -- Phorepoc i686: carries the prelinked ROM section (pdk tools/rombuild.py --section 0x80400000)
 * inside the kernel image. ekern.lds pins .uimage to that linear address; xboot.cpp reads the section header.
 * Without ROMSECT_BIN the section holds one zero word and minisec is the secondary. */
    .section .uimage, "a"
#ifdef ROMSECT_BIN
    .incbin ROMSECT_BIN
#else
    .long 0
#endif
    .section .note.GNU-stack, "", @progbits
