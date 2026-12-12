# SDK toolchain

The supported build environment is Linux x86-64 with GNU Make, Python 3, and
the Linux-hosted DJGPP GCC **12.2.0** cross-toolchain. Use a toolchain directory
and extracted SDK path without spaces.

Use the [pinned DJGPP archive](https://github.com/andrewwutw/build-djgpp/releases/download/v3.4/djgpp-linux64-gcc1220.tar.bz2).
Check its SHA-256 before extracting:

```text
8464f17017d6ab1b2bb2df4ed82357b5bf692e6e2b7fee37e315638f3d505f00
```

Set `DJGPP_ROOT` to the extracted `djgpp` directory. Check the compiler:

```sh
"$DJGPP_ROOT/bin/i586-pc-msdosdjgpp-gcc" -dumpversion
```

The expected result is `12.2.0`. The Make rules also use
`$DJGPP_ROOT/i586-pc-msdosdjgpp/bin/dxe3gen`. The pinned DJGPP archive's
`ar` and `ranlib` use `libfl.so.2`, supplied by `libfl2` on Debian and
`libfl` on Fedora. A DOS Finder installation or DOS emulator is needed
to run the result.
