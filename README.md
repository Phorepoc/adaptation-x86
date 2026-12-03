# adaptation-x86

The i686 (32-bit IA-32) kernel of Phorepoc, for older PCs: the 2010 IA-32 EKA2 port (SMP nanokernel, kernel, flexible
memory model), compiled with GCC `-m32`, with a Phorepoc PC board. The userland is the x86 (x32) one rebuilt with
`-m32`.

## Layout

- `os/kernel/eka/` -- whole-file overlays of 2010 `kernel/eka` files, each with the smallest change modern GCC needs
  (listed in `NOTES.md`). Every other kernel source is the unmodified 2010 file.
- `os/kernel/x86/` -- the Multiboot entry `boot.S`, the link script `ekern.lds`, `board/` (the PC board) and `port/`
  (the toolchain prelude).
- `recipes/kernel.sh` -- the build: the kernel view (2010 source + overlays), the exec tables, the kernel object, the
  board and the link.

## Status

Early bring-up. See `NOTES.md`.
