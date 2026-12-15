# ZEXDOC and ZEXALL

Frank D. Cringle's Z80 instruction exerciser, 1994, GPL-2.0-only.
These files are the guest program the ArcadePort tests run. They are not
linked into the library.

Taken from https://github.com/agn453/ZEXALL (the `main` branch copies of
`zexdoc.z80`, `zexall.z80`, `zexdoc.com`, and `zexall.com`). The `.com`
files are the assembled CP/M binaries of those sources. `LICENSE` is the
GPL-2.0 text.

ZEXDOC masks undocumented flag bits. ZEXALL does not. Both compare a CRC
of register and memory results with values taken from a real Z80.
