// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_media.cpp -- the REAL local-media stack as built-in kernel extensions (Phorepoc i686).
// In a ROM these are ELOCD.LDD (drivers/locmedia: an extension that is also an LDD) and MEDINT.PDD
// (drivers/medint/iram.cpp: an extension that is also a PDD). Here they are linked into the kernel image,
// unmodified, with their entry symbols renamed at compile time (recipes/kernel.sh), and started in ROM order:
//   1. locmedia InitExtension  -- Kern::AddHalEntry(EHalGroupMedia): UserHal::DriveInfo() (ESTART_7 without it)
//   2. the 'LocDrv' LDD factory (F32's User::LoadLogicalDevice("ELOCD") finds no file and tolerates that)
//   3. the 'Media.IRam' PDD factory
//   4. medint InitExtension    -- the internal RAM drive on local drive 0 = C:
#include <kernel/kern_priv.h>

TInt InitExtension_locmedia();
DLogicalDevice* CreateLogicalDevice_locmedia();
TInt InitExtension_medint();
DPhysicalDevice* CreatePhysicalDevice_medint();

void XkStartMedia()
	{
	TInt r = InitExtension_locmedia();
	Kern::Printf("[media] locmedia (ELOCD) InitExtension -> %d", r);
	DLogicalDevice* ld = CreateLogicalDevice_locmedia();
	r = ld ? Kern::InstallLogicalDevice(ld) : KErrNoMemory;
	Kern::Printf("[media] InstallLogicalDevice(LocDrv) -> %d", r);
	DPhysicalDevice* pd = CreatePhysicalDevice_medint();
	r = pd ? Kern::InstallPhysicalDevice(pd) : KErrNoMemory;
	Kern::Printf("[media] InstallPhysicalDevice(Media.IRam) -> %d", r);
	r = InitExtension_medint();
	Kern::Printf("[media] medint InitExtension (RAM drive = local drive 0) -> %d", r);
	}
