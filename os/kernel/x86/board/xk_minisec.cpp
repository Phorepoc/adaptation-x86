// Copyright The Phorepoc Authors
// SPDX-License-Identifier: EPL-2.0 OR GPL-2.0-or-later

// xk_minisec.cpp -- Phorepoc i686: the first ring-3 program, the ROM's secondary process until a real ROM (efile.exe)
// exists. No euser: it makes the 2010 IA-32 exec calls itself (int 0x20 fast, int 0x21 slow; eax = number, ecx/edx =
// arguments, as include/u32exec.h). Lives in the ROM's .utext (user-readable, global). i686 sibling of the amd64/x32
// minisec. Built with the kernel prelude (e32def.h types).


#define USER	__attribute__((section(".utext")))
#define INL		static inline __attribute__((always_inline))

enum { EFastExecWaitForAnyRequest = 0, EFastExecNTickCount = 14, EExecThreadId = 38, EExecDebugPrint = 86 };
const TUint32 KCurrentThreadHandle = 0xFFFF8001u;

INL TUint32 FastExec(TUint32 aNum, TUint32 a0)
	{
	TUint32 r;
	__asm__ __volatile__("int 0x20" : "=a"(r) : "a"(aNum), "c"(a0) : "edx", "memory");
	return r;
	}
INL TUint32 SlowExec(TUint32 aNum, TUint32 a0, TUint32 a1)
	{
	TUint32 r;
	__asm__ __volatile__("int 0x21" : "=a"(r) : "a"(aNum), "c"(a0), "d"(a1) : "memory");
	return r;
	}

struct SPtrC8 { TUint32 iLengthAndType; const TUint8* iPtr; };

INL void Print(const TUint8* aText, TUint32 aLen)
	{
	volatile SPtrC8 d;
	d.iLengthAndType = aLen | (1u<<28);			// EPtrC
	d.iPtr = aText;
	SlowExec(EExecDebugPrint, (TUint32)&d, 0);
	}
INL TUint32 PutStr(TUint8* aBuf, TUint32 aPos, const char* aStr)
	{
	while (*aStr)
		aBuf[aPos++] = (TUint8)*aStr++;
	return aPos;
	}
INL TUint32 PutHex(TUint8* aBuf, TUint32 aPos, TUint32 aVal)
	{
	for (int i=28; i>=0; i-=4)
		{
		TUint32 n = (aVal>>i)&15;
		aBuf[aPos++] = (TUint8)(n<10 ? '0'+n : 'a'+n-10);
		}
	return aPos;
	}

extern "C" USER void XkMinisecMain(TUint32 aInitialSp)
	{
	volatile TUint8 vbuf[128];
	TUint8* buf = (TUint8*)vbuf;
	TUint32 n, cs = 0;
	__asm__ __volatile__("mov %0, cs" : "=r"(cs));
	n = PutStr(buf, 0, "[USERLAND] hello from ring 3 (i686): cs=");
	n = PutHex(buf, n, cs);
	n = PutStr(buf, n, " sp=");
	n = PutHex(buf, n, aInitialSp);
	Print(buf, n);

	TUint32 t0 = FastExec(EFastExecNTickCount, 0);
	TUint32 id = SlowExec(EExecThreadId, KCurrentThreadHandle, 0);
	n = PutStr(buf, 0, "[USERLAND] fast exec NTickCount=");
	n = PutHex(buf, n, t0);
	n = PutStr(buf, n, "  slow exec ThreadId(current)=");
	n = PutHex(buf, n, id);
	Print(buf, n);

	// a second of ring-3 CPU: only the tick (taken FROM user mode) moves the clock
	volatile TUint32 spins = 0;
	TUint32 t1;
	do	{
		for (TUint32 i=0; i<100000; ++i)
			++spins;
		t1 = FastExec(EFastExecNTickCount, 0);
		} while (t1-t0 < 1000);
	n = PutStr(buf, 0, "[USERLAND] spun in ring 3 for ticks=");
	n = PutHex(buf, n, t1-t0);
	Print(buf, n);

	n = PutStr(buf, 0, "[USERLAND] done -- parking in Exec::WaitForAnyRequest");
	Print(buf, n);
	for (;;)
		FastExec(EFastExecWaitForAnyRequest, 0);
	}

// Process entry point (TRomImageHeader::iEntryPoint), entered on the user stack.
extern "C" USER __attribute__((naked)) void XkMinisecEntry()
	{
	__asm__("mov eax, esp\n"
			"and esp, -16\n"
			"sub esp, 12\n"
			"push eax\n"
			"call XkMinisecMain\n"
			"ud2\n");
	}
