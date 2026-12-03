// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_media.cpp -- the REAL local-media stack as built-in kernel extensions (Phorepoc i686).
// In a ROM these are ELOCD.LDD (drivers/locmedia: an extension that is also an LDD) and MEDINT.PDD
// (drivers/medint/iram.cpp: an extension that is also a PDD). Here they are linked into the kernel image,
// unmodified, with their entry symbols renamed at compile time (recipes/kernel.sh), and started in ROM order:
//   1. locmedia InitExtension  -- Kern::AddHalEntry(EHalGroupMedia): UserHal::DriveInfo() (ESTART_7 without it)
//   2. the 'LocDrv' LDD factory (F32's User::LoadLogicalDevice("ELOCD") finds no file and tolerates that)
//   3. the 'Media.IRam' PDD factory
//   4. C: = the ATA disk (xk_ata.cpp) when there is one, else medint InitExtension: the RAM drive on local drive 0
#include <kernel/kern_priv.h>

TInt InitExtension_locmedia();
DLogicalDevice* CreateLogicalDevice_locmedia();
TInt InitExtension_medint();
DPhysicalDevice* CreatePhysicalDevice_medint();
TUint32 XkProbeAtaDisk();					// xk_ata.cpp
void XkStartAtaDisk(TInt aFirstDrive);
void XkStartAtaCard();

void XkStartMedia()
	{
	TInt r = InitExtension_locmedia();
	Kern::Printf("[media] locmedia (ELOCD) InitExtension -> %d", r);
	DLogicalDevice* ld = CreateLogicalDevice_locmedia();
	r = ld ? Kern::InstallLogicalDevice(ld) : KErrNoMemory;
	Kern::Printf("[media] InstallLogicalDevice(LocDrv) -> %d", r);
	// a hard disk, when there is one, is C: -- persistent, like a phone's internal drive -- and the RAM drive is not
	// brought up (its local drive 0 is compiled into the unmodified iram.cpp)
	if (XkProbeAtaDisk())
		{
		Kern::Printf("[media] hard disk present: it is C: (no RAM drive)");
		XkStartAtaDisk(0);
		XkStartAtaCard();
		return;
		}
	DPhysicalDevice* pd = CreatePhysicalDevice_medint();
	r = pd ? Kern::InstallPhysicalDevice(pd) : KErrNoMemory;
	Kern::Printf("[media] InstallPhysicalDevice(Media.IRam) -> %d", r);
	r = InitExtension_medint();
	Kern::Printf("[media] medint InitExtension (RAM drive = local drive 0) -> %d", r);
	}
