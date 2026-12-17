# wfc-mswinsck: compatibility with mswinsck.ocx

Target: **MSWINSCK.OCX 6.1.98 (Visual Basic 6.0 SP6)**. Library version: **0.6.6**.

Generated from the captured MSWinsockLib 1.0 type library in Microsoft
MSWINSCK.OCX 6.00.8169. The socket layer is `src/winsock_io.cpp`.

## Surface

| Class | Members | Events | Table | Behaviour |
| --- | ---: | ---: | --- | --- |
| Winsock | 25 | 7 | listed | in the WFC evaluator |

1 class(es), 25 members and 7 events are in
the table. *Table* means the member exists with the Microsoft name, kind, type
and dispatch id. *Behaviour* is implemented by the WFC evaluator and covered by
its corpus and GUI tests (WFC test names `TC-MP0006-*`, `TC-MP0002-corpus-*`; the corpus program of this library is `TC-0005`); per-member behaviour
status is tracked in WFC until the behaviour moves into this library (see the
[roadmap](ROADMAP.md), 0.7).

## Registration

| Item | WFC | Microsoft |
| --- | --- | --- |
| ProgID and class id | `WFC.MSWinsockLib.<Class>`, a fixed UUID per class | `MSWinsock.Winsock.1`, the Microsoft class id |
| Selected by | the default | `WFC_REGISTER_MICROSOFT_IDS=1` (the previous server is saved and restored on unregister) |
| COM creation | `DllGetClassObject` returns a class factory for listed classes; objects are `IDispatch` controls with the endpoint rules, without sockets | n/a |

The standalone COM object shares one String between `RemoteHost` and
the default `_RemoteHost` member. TC-0004 verifies both directions through
the captured dispatch IDs. It also verifies the Long defaults and range
errors for `Protocol`, `LocalPort`, and `RemotePort`. Protocol accepts
0 and 1. Both port properties accept 0 through 65535. Invalid Protocol
and LocalPort writes return 380. Invalid RemotePort writes return 40014.

The [hosted TCP fixture](evidence/reference/6.00.8169-tcp-loopback.txt)
records a local connection, text send, binary receive, close and a
send-after-close error against the installed Microsoft reference.
TC-0003 separately checks that the native TCP layer preserves binary
data and rejects invalid endpoint ports and closed socket handles.

## Known gaps

- The scalar properties are measured: WFC compares them with MSWINSCK.OCX
  under Visual Basic 6 (`control-probe-4` in its `evidence/reference`) and no
  difference is known. The data, events and errors over the loopback address
  are measured as well (`control-probe-7`); the few differences are listed in
  [REQ-0001](requirements/req-0001-winsock-control.md). The speed of
  connections is not measured.
- Microsoft identifiers were checked against the installed x86
  MSWINSCK.OCX 6.00.8169: its class ID is
  `{248DD896-BB45-11CF-9ABC-0080C7E7B78D}` and its registered ProgID is
  `MSWinsock.Winsock.1`. The target label 6.1.98 still needs reconciliation
  with that reference version.
- COM-created objects expose the member table, but do not provide the full
  control behavior of the WFC evaluator; see `src/registration.cpp` and
  `tests/dll_check.h`.

## How it is checked

- A C program (`tests/mswinsck_dll_test.c`, `TC-0004`) loads the DLL, checks its COM entry
  points and version resource, and registers and unregisters it.
- A table test (`tests/mswinsck_tables_test.cpp`, `TC-0001`) checks the classes and the
  member kinds.
- WFC compares the table with the type-library evidence
  (`TC-MP0006-comctl-tables-current` for the generated tables) and runs its
  corpus programs against the controls.
