# REQ-0002 — Library DLL and registration with Windows

**Content type:** Project requirement

**Status:** Implemented

## Statement

- **Entry points.** With `WFC_MSWINSCK_SHARED` the library is built as
  `mswinsck.ocx`, which exports the four COM entry points
  (`DllRegisterServer`, `DllUnregisterServer`, `DllGetClassObject` and
  `DllCanUnloadNow`); `DllCanUnloadNow` answers `S_OK` when no object is alive.
- **Version resource.** The DLL carries a version resource whose file version
  is the version in `VERSION` and whose `Comments` string names the Microsoft
  component in `TARGET`.
- **Registration.** `DllRegisterServer` writes `Software\WFC\Libraries\mswinsck`
  (the version, the target and the path of the DLL as `Server`) and, for the
  class, a ProgID and a class id of WFC's own (`WFC.MSWinsockLib.Winsock`) with
  the DLL as in-process server. `DllUnregisterServer` removes everything it
  wrote.
- **Microsoft identifiers.** With `WFC_REGISTER_MICROSOFT_IDS=1` the class is
  also served under `MSWinsock.Winsock.1` and the Microsoft class id; what was
  registered
  there before is saved and restored by the unregistration.
- **Scope.** `WFC_REGISTER_SCOPE=user|machine` picks the registry.
- **Class factory.** `DllGetClassObject` answers `CLASS_E_CLASSNOTAVAILABLE`
  for a class id it does not serve; for the class id of `Winsock` it returns a
  class factory whose `CreateInstance` makes a late-bound (`IDispatch`)
  control built from the member table, with the sockets and events of
  `REQ-0001`. The control does not know a name that is not in the
  table, and refuses aggregation (`CLASS_E_NOAGGREGATION`). After the control
  and the factory are released, `DllCanUnloadNow` answers `S_OK`.
- **Default property.** Standalone COM shall expose one RemoteHost String
  via both `_RemoteHost` (dispatch ID 0) and `RemoteHost` (ID 10).
  The property starts empty. Assigning either member changes both reads.

## Known limits

The controls the class factory makes have no window, no type information and no
persistence, and `AboutBox` does nothing. The thread that makes a control has
to run a message loop for its events.

## Verification

**Method:** Test

**References:** `TC-0004`

`TC-0004` loads the DLL from a C program, creates a control through the class
factory and runs the registration round trip in the registry of the current
user, under WFC's own identifiers and the Microsoft ones. It also checks
the empty RemoteHost default, reads each dispatch ID after writing the
other, and lets three controls talk over the loopback address.

## Relationships

- **Related:** `REQ-0001` (the control the DLL describes).

## Implementation Record

Verified by `TC-0004`.

Status set by the MP-0010 requirement triage of WFC
(`planning/MP-0010-requirement-triage.md` in `Thewafflication/wfc`,
2026-12-02).
