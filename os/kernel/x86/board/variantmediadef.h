/* Portions Copyright (c) Nokia Corporation and/or its subsidiary(-ies)
 * Copyright The Phorepoc Authors
 * SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later */

// variantmediadef.h -- the Phorepoc i686 board's local-media map (VariantMediaDefIncludePath).
// Derived from Syborg's variantmediadef.h (oss.FCL.sf.adapt.Qemu baseport/syborg/specific, EPL-1.0): the same guard,
// IRAM macro set and values. Read by the unmodified drivers/medint/iram.cpp (the internal RAM drive).
// Local drive 0 = C:: the ATA disk when there is one, else the internal RAM drive. ESTART auto-detect (no ESTART.TXT).
#ifndef __VARIANTMEDIADEF_H__
#define __VARIANTMEDIADEF_H__

#define IRAM_DRIVECOUNT 1
#define IRAM_DRIVELIST  0       // C:
#define IRAM_NUMMEDIA   1
#define IRAM_DRIVENAME "IRam"

// the ATA disk (xk_ata.cpp): with one present it is C: (local drives 0-3, no RAM drive), persistent; the primary
// slave is a removable "memory card" on local drive 4
#define MEDIA_DEVICE_ATA EFixedMedia1
#define ATA_DRIVECOUNT  4
#define ATA_DRIVELIST   0,1,2,3
#define ATA_NUMMEDIA    1
#define MEDIA_DEVICE_CARD EFixedMedia2
#define CARD_DRIVECOUNT 1
#define CARD_DRIVELIST  4

#endif  // __VARIANTMEDIADEF_H__
