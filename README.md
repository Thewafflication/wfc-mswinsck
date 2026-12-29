# wfc-mswinsck


## Current compatibility status

Version 0.6.6. The API table uses the dispatch IDs from the Microsoft
MSWinsockLib 1.0 capture. Microsoft-ID registration uses
`MSWinsock.Winsock.1`. The WFC evaluator uses a nonblocking socket layer
with loopback tests and follows Visual Basic 6 in what `SendData`
and `GetData` do with each type (arrays of bytes included), in the order of
the events (`SendProgress` included), in the errors, and in the search for
the address of a name, which does not stop the program. Ports, `Bind`, the
handle, wrong arguments and the error texts follow Visual Basic 6 as well.
Windows tells the control when a socket has news, so events come at once, and
`SendData` returns without waiting, however much it is given.

The control that a COM client creates from `mswinsck.ocx` has the same sockets:
it connects, listens, accepts, sends and receives (TCP and UDP) and raises
its events, without a form and without the WFC runtime. A refused call tells
its client the number, the text and the source `Winsock`. The thread that made
it has to run a message loop, as with the original.

See the [completion plan](COMPLETION-PLAN.md) for milestones, increments,
evidence and exit criteria; the [M1 evidence inventory](M1-EVIDENCE.md)
records current requirements, tests and open baseline questions. The plan is
proposed; unchecked work and reference behavior are not yet verified.

Winsock for WFC: the native replacement for `mswinsck.ocx` (library MSWinsockLib).

- `src/mswinsck_tables.cpp` the member table of the control.
- `src/winsock_io.cpp` the non-blocking socket layer.
- `src/engine.cpp` and `include/wfc/mswinsck/engine.hpp` the behaviour of the
  control: states, ports, errors and the order of the events. Both files are
  the target `wfc_mswinsck_io`, which is linked into the DLL and into the
  program that hosts the WFC evaluator.
- `src/com_winsock.hpp` the control for COM clients: Variants and event sinks
  around the engine.
- `include/wfc/mswinsck/mswinsck.hpp` the accessor `wfc::ui::mswinsck_classes()`.
- `include/wfc/mswinsck/mswinsck.inc` the control for the WFC evaluator: its
  values and events around the engine. The evaluator includes it
  (`src/interpreter/forms.cpp`); it uses the evaluator's internal types, so it
  builds only inside WFC.
- `include/wfc/ocx/control_class.hpp` the table types, identical in every WFC
  control library (a WFC test checks the copies).
- `VERSION` the library version, stamped into `mswinsck.ocx`.

Target: `wfc_mswinsck` (static library, or `mswinsck.ocx` with `WFC_MSWINSCK_SHARED=ON`;
the parent default is `WFC_OCX_SHARED`).

## Screenshots

<img src="docs/images/winsock-echo.png" width="480" alt="The Winsock echo example: a server and a client on the loopback address, the log of the exchange on a card.">

The Winsock echo example (`examples/winsock-echo`): a server and a client on
the loopback address, with the log of the exchange. Run it with
[WFC](https://github.com/Thewafflication/wfc):

```
wfc run examples/winsock-echo/echo.vbp --gui
```

`scripts/New-Screenshot.ps1` makes the image with `wfc run ... --gui
--screenshots <dir>`; it captures the program's own window.

### Linux (Winelib)

![wfc-mswinsck built and tested on Linux x64 with Winelib](docs/images/linux-winelib-x64.png)

The CI session on Linux x64: the library is built with Wine's `wineg++` and its
test runs. The same session for [x86](docs/images/linux-winelib-x86.png) and
[arm64](docs/images/linux-winelib-arm64.png) (arm64 builds only; Wine hangs
there). These images are rendered from the real CI output by
`scripts/render_terminal.py`.

### WebAssembly

<img src="docs/images/webassembly.png" width="720" alt="The wfc-mswinsck member table in a web page, compiled with Emscripten: the properties, methods and events of Winsock as chips on a card.">

The member table compiled to WebAssembly and listed by a page
(`web/index.html`), captured in Chromium by `scripts/capture_web.py` in CI.

## Roadmap, compatibility and platforms

- [ROADMAP.md](ROADMAP.md): milestones from 0.6.x to Microsoft parity,
  including the platform and toolchain tracks.
- [COMPATIBILITY.md](COMPATIBILITY.md): how far the library matches the
  Microsoft component.
- [docs/WSP-ADOPTION.md](docs/WSP-ADOPTION.md): the WSP baseline the library
  follows (`wsp/` submodule).

| Platform | Status |
| --- | --- |
| Windows x86, x64, ARM64 (MSVC) | built and tested in CI, static and as a DLL |
| Linux x86, x64, ARM through Winelib | x64 and x86 build and test in CI; arm64 builds only (Wine hangs there); `cmake/winelib.cmake` |
| WebAssembly (Emscripten) | experimental CI job (member table) |
| WFC's own C++ compiler and library | planned; neither exists yet |

## Building on its own

```
git clone --recurse-submodules https://github.com/Thewafflication/wfc-mswinsck
cmake -S wfc-mswinsck -B out/build
cmake --build out/build --config Debug
ctest --test-dir out/build -C Debug
```

Under Winelib: `-DCMAKE_TOOLCHAIN_FILE=cmake/winelib.cmake
-DWFC_WARNINGS_AS_ERRORS=OFF`. For WebAssembly use `emcmake cmake`.

## Version and target

The version is in `VERSION` and the Microsoft component it stands in for in
`TARGET`: **mswinsck** targets MSWINSCK.OCX 6.1.98 (Visual Basic 6.0 SP6). The version stays
`0.<target major>.<target minor>` until the library matches the Microsoft one
functionally; then it takes the Microsoft version. Both are stamped into the
DLL's version resource (`FileVersion`, `Comments`).

## Registration with Windows

`regsvr32 mswinsck.ocx` (`/u` to remove) writes `Software\WFC\Libraries\mswinsck`
(version, target, path) and, for every control, a class under WFC's own ProgID and class id (`WFC.<Library>.<Class>`) with the DLL as in-process server. `WFC_REGISTER_SCOPE=user|machine` picks the registry
(default: the machine, the user when that is not writable). With `WFC_REGISTER_MICROSOFT_IDS=1` the controls are also served under the Microsoft ProgIDs and class ids; what was registered there before is saved and restored by `regsvr32 /u`. `DllGetClassObject` returns a class factory whose objects are late-bound (IDispatch)
controls built from the member table, with working sockets and events.

Each library is also a WPM package of its own (`wfc-mswinsck`), whose install script
copies the DLL to `lib\wfcmswinsck\<version>\<arch>` of the WFC installation and
registers it, so dynamically linked programs get an update by installing that
package alone.

Part of [WFC](https://github.com/Thewafflication/wfc), where it is mounted at
`lib/wfc-mswinsck`. Licence: GPL-3.0-or-later (see the WFC `LICENSE`).
