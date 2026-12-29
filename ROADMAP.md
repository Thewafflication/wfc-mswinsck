# wfc-mswinsck roadmap

**Planning update (2026-12-03):** The proposed
[completion plan](COMPLETION-PLAN.md) controls the next milestones and
increments. The older tracks and checklists below are historical context;
verify their version and status claims against current evidence.


Library: **Winsock** (`mswinsck.ocx`), the WFC replacement for `mswinsck.ocx`.
Current version **0.6.6**, targeting **MSWINSCK.OCX 6.1.98 (Visual Basic 6.0 SP6)**.

The version stays `0.<target major>.<target minor>` until the library matches
the Microsoft one functionally; then it takes the Microsoft version. A checked
item is present, tested and passing in CI; an unchecked one is planned.

## Tracks

| Track | Goal |
| --- | --- |
| Microsoft compatibility | the member table and the behaviour match the Microsoft component; measured in [COMPATIBILITY.md](COMPATIBILITY.md) |
| Packaging | a WPM package of its own, registered with Windows |
| Platforms | Windows x86, x64 and ARM64; Linux (x86, x64, ARM) through Winelib; WebAssembly |
| Toolchain | built with WFC's own C++ compiler and C++ library |
| WSP | the WSP baseline: requirements, style, hardening, traceability |

## 0.6.x: where it is

- [x] Version and target stamped into the DLL resource (0.6.2).
- [x] `DllRegisterServer` and `DllUnregisterServer` (WFC ProgIDs and class ids;
      the Microsoft ids on request).
- [x] A C program tests the DLL (exports, version, registration round trip).
- [x] Standalone build (tested locally on x64).
- [x] CI on Windows x86, x64 and ARM64, static and as a DLL.
- [x] WSP baseline as a submodule, WSP hardening flags in the build.
- [ ] Screenshots and an example program in the README (done for the
      controls; see below).

## 0.7: the library creates its own controls

- [x] `DllGetClassObject` returns a class factory; its objects are
      late-bound (IDispatch) controls built from the member table,
      without the WFC evaluator (`include/wfc/ocx/class_factory.hpp`):
      rules that moved into the library (below) apply to both; members
      without one keep their value.
- [x] The rules that need no window or socket moved into the library
      (`include/wfc/mswinsck/states.hpp`): which methods each State allows (Listen, Bind, Connect, Accept, SendData,
      Protocol, GetData), the types that travel, and the errors 40006, 40018
      and 40020.
- [x] Arrays of bytes and the other types in `SendData` and `GetData`,
      `SendProgress`, the search for an address without stopping the program,
      and the order of the events, as measured with Visual Basic 6.
- [x] The rest of the behaviour moved out of the evaluator into
      `src/engine.cpp`: the sockets, the events and the data. The COM objects
      (`src/com_winsock.hpp`) use the same engine, so their methods and events
      work without a form.
- [x] Socket options, the handle, ports, `Bind` and wrong arguments as
      measured with Visual Basic 6.
- [x] Windows tells the control when a socket has news; `SendData` does not
      wait, and large transfers go in the parts measured with Visual Basic 6.
- [x] A refused call tells a COM client the text of the error.
- [x] A C test creates the control through COM and calls a few members
      (`wfc_check_create` in `tests/dll_check.h`) and lets controls talk to
      each other.

## 0.8: Microsoft ids verified

- [ ] Every class id and ProgID checked against a machine with the Microsoft
      component installed.
- [ ] Registration over the Microsoft ids restores what was there (tested for
      `mswinsck` against the real component).
- [ ] A program built against the Microsoft type library loads this library.

## 0.9: behaviour parity

- [ ] Every member of [COMPATIBILITY.md](COMPATIBILITY.md) marked *done* or
      *not applicable*, each with a test.
- [ ] Differences from the Microsoft behaviour documented.

## 1.0: Microsoft parity

- [ ] Version takes the Microsoft version number.
- [ ] Signed release, WPM package and release notes.

## Platform track

- [x] Windows x86, x64, ARM64 (MSVC) passing in CI.
- [ ] Linux x86, x64 and ARM through Winelib (`cmake/winelib.cmake`): x64 and x86
      build and pass in CI; arm64 builds, but Wine 9 hangs when it runs the
      tests, so they are not run there yet.
- [ ] WebAssembly with Emscripten: the member table and its test (`emcmake cmake`); the browser host follows once the behaviour is out of the evaluator.
- [ ] A browser demo of the example program.

## Toolchain track

- [ ] Build with WFC's own C++ compiler and C++ library. Blocked: neither
      exists yet. Until then the library builds with MSVC, and with GCC or
      Clang through Winelib and Emscripten.

## WSP track

- [x] WSP 1.4.0 as a submodule (`wsp/`), adoption record in
      [docs/WSP-ADOPTION.md](docs/WSP-ADOPTION.md).
- [x] WSP hardening flags (WSP-SEC-0015) in the standalone build.
- [ ] 80-column source style (WSP-STYLE-0001) for the library sources; the
      generated tables are exempt. CI reports the findings meanwhile.
- [x] The requirements are here (`requirements/`, `REQ-NNNN` numbered from 0001) with their test case specifications (`tests/tc-NNNN-*.tex`), CTest tests `TC-NNNN-*` and the corpus case (`tests/corpus/`); `docs/id-map.md` maps the identifiers they had in WFC.
- [ ] A traceability check (`wsp/tools/Test-Traceability.ps1`) in CI.
- [ ] Windows code signing and the version resource review.
