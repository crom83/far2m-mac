# far3compat

Builds FAR Manager 3 plugins for far2m (far2mac) from their Windows sources.
The plugin is compiled against the FAR3 SDK (`include/plugin.hpp`) and gets
far2m's entry points from `src/exports.cpp`; the adapter turns FAR3 calls and
structures into far2m's (constants are mapped by name, see
`tools/gen_constmap.py`).

- `include/far3compat.h` is force-included into every plugin source: Win32
  gaps WinPort lacks (`far3compat_win32.h`: threads, mutexes, heap, lstr*;
  `far3compat_serial.h`: COM ports on `/dev/cu.usbmodem*`), MSVC printf
  formats (`far3compat_format.h`), `initguid.h`.
- `%FARPROFILE%` and `%FARLOCALPROFILE%` are set, as FAR3 does, to far2m's
  config and cache folders (the profile's, with `-u`). `AnalyseW` and
  `CloseAnalyseW` work: a plugin can open files by Enter/Ctrl+PgDn.
- `atl/` is a small ATL shim (`CString`, `CSimpleArray`, `CSimpleMap`).
- `test/Far3Test` is a FAR3 plugin that checks the adapter (`-DFAR3TEST=no`
  skips it).

Plugins are built into far2mac's personal plugins folder,
`~/Library/Application Support/far2mac/Plugins/<name>/`.

## A plugin in far2m's build

```sh
cmake -S far2m-mac -B build -DFAR3_PLUGINS="/path/to/plugin1;/path/to/plugin2"
```

Each plugin dir has `far2mac/CMakeLists.txt` calling `far3_add_plugin()`
(see its arguments in `CMakeLists.txt`).

## Building a plugin on its own

A plugin's `far2mac/CMakeLists.txt` can build without far2m: when
`far3_add_plugin` is not defined, it fetches far2m-mac's sources (or takes
`-DFAR2M_SOURCE_DIR`) and includes `far3compat/standalone.cmake`, which builds
only `utils` and `far3compat_core` with far2m's flags. See farflipper's
`far2mac/CMakeLists.txt` for an example.

## Debugging

`F3C_SERIAL_TRACE=1` in far2mac's environment dumps COM port traffic to
stderr.
