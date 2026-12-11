# qrcodegen (vendored)

QR Code generator library, C version, by Project Nayuki. MIT License (see the
header of `qrcodegen.c` / `qrcodegen.h`).

- Upstream: https://github.com/nayuki/QR-Code-generator (directory `c/`)
- Commit:   9a217d443937f60cc56c1458c39a211d7f2d3af5 (2026-11-03)
- Files:    `qrcodegen.c`, `qrcodegen.h`, copied unmodified.

Build note: with `-fshort-enums` (the arm-none-eabi default) GCC emits two
`-Wtype-limits` warnings in upstream `assert()`s (`0 <= (int)ecl` is always
true for an 8-bit enum). They are harmless; compile this file with
`-Wno-type-limits` instead of patching upstream code.

The library uses no heap; callers pass buffers of
`qrcodegen_BUFFER_LEN_FOR_VERSION(max_version)` bytes (see `src/ui/ui_qr.c`).
