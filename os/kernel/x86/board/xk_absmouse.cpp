// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_absmouse.cpp -- the IA-32 board's absolute-pointer devices: none yet. The amd64 board drives VirtualBox's VMMDev
// and QEMU's vmmouse here ("mouse integration"); this board has no PCI interrupt routing for them so far, so the
// pointer is the PS/2 mouse's relative stream (xk_keyboard.cpp) and the host clock comes from the RTC alone.
#include <kernel/kern_priv.h>
#include "xk_absmouse.h"

TInt XkAbsMouseInit()								{ return EAbsNone; }
TInt XkAbsMouseRead(SAbsPacket*, TInt)				{ return 0; }
TInt XkAbsMouseBindIrq(TDfc*)						{ return KErrNotSupported; }
TInt XkAbsMouseIrqService()							{ return -1; }
TInt XkVmmHostTimeMs(TInt64&)						{ return KErrNotSupported; }
void XkTimeSyncStart()								{}
