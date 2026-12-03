// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_board.h -- Phorepoc i686: what the bootstrap (xboot.cpp) hands the variant (board/xk_variant.cpp) in the super
// page's reserved words.
#ifndef XK_BOARD_H
#define XK_BOARD_H

const TInt KXkMaxCpus = 8;					// nkernsmp KMaxCpus
const TInt KXkSuperApPt = 1;				// physical page table: KApBootPage..+16K identity (the AP start code)
const TInt KXkSuperCpuCount = 2;			// CPUs found in the MADT, 0 = none (uniprocessor)
const TInt KXkSuperApicIds = 3;				// [3..4]: their local APIC ids as bytes, boot CPU first

#endif
