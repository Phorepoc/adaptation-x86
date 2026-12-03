/* Portions Copyright (c) Nokia Corporation and/or its subsidiary(-ies)
 * Copyright The Phorepoc Authors
 * SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later */

// variantmediadef.h -- the Phorepoc i686 board's local-media map (VariantMediaDefIncludePath).
// Derived from Syborg's variantmediadef.h (oss.FCL.sf.adapt.Qemu baseport/syborg/specific, EPL-1.0): the same guard,
// IRAM macro set and values. Read by the unmodified drivers/medint/iram.cpp (the internal RAM drive).
// The internal RAM drive is LOCAL DRIVE 0: ESTART's auto-detect path (no ESTART.TXT) maps it to C: and formats it.
#ifndef __VARIANTMEDIADEF_H__
#define __VARIANTMEDIADEF_H__

#define IRAM_DRIVECOUNT 1
#define IRAM_DRIVELIST  0       // C:
#define IRAM_NUMMEDIA   1
#define IRAM_DRIVENAME "IRam"

#endif  // __VARIANTMEDIADEF_H__
