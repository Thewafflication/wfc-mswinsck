# wfc-mswinsck: compatibility with mswinsck.ocx

Target: **MSWINSCK.OCX 6.1.98 (Visual Basic 6.0 SP6)**. Library version: **0.6.8**.

Generated from the captured MSWinsockLib 1.0 type library in Microsoft
MSWINSCK.OCX 6.00.8169. The socket layer is `src/winsock_io.cpp`.

## Surface

| Class | Members | Events | Table | Behaviour |
| --- | ---: | ---: | --- | --- |
| Winsock | 25 | 7 | listed | in the library (`src/engine.cpp`) |

1 class(es), 25 members and 7 events are in
the table. *Table* means the member exists with the Microsoft name, kind, type
and dispatch id. *Behaviour* is one engine that WFC programs and COM clients share, covered by
`TC-0006` (the engine), `TC-0004` (COM clients), the corpus program `TC-0005`
and the comparisons with Visual Basic 6 that WFC runs.

## Registration

| Item | WFC | Microsoft |
| --- | --- | --- |
| ProgID and class id | `WFC.MSWinsockLib.<Class>`, a fixed UUID per class | `MSWinsock.Winsock.1`, the Microsoft class id |
| Selected by | the default | `WFC_REGISTER_MICROSOFT_IDS=1` (the previous server is saved and restored on unregister) |
| COM creation | `DllGetClassObject` returns a class factory for listed classes; objects are `IDispatch` controls with sockets and events | n/a |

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
  are measured as well (`control-probe-7`), and so are the socket options, the
  handle, ports, `Bind`, names and wrong arguments (`control-probe-11`, 186 of
  its 189 answers are the same). The few differences are listed in
  [REQ-0001](requirements/req-0001-winsock-control.md). Large transfers
  and `Close` while data are on their way are measured too
  (`control-probe-12`, 36 of 37 answers are the same). An answer over the
  loopback address takes 1.4 ms (1.0 ms with the original).
- `Close` right after `SendData`: the original throws the data away, WFC
  delivers what the system took before it. The rest of a large transfer is
  lost with both.
- After a datagram to a port where nobody listens, the original raises
  `DataArrival` with one byte that `GetData` refuses (10054). WFC raises
  nothing.
- Microsoft identifiers were checked against the installed x86
  MSWINSCK.OCX 6.00.8169: its class ID is
  `{248DD896-BB45-11CF-9ABC-0080C7E7B78D}` and its registered ProgID is
  `MSWinsock.Winsock.1`. The target label 6.1.98 still needs reconciliation
  with that reference version.
- COM-created objects name no help file in their errors. `AboutBox` does
  nothing. They have no window, no type information and no design-time side,
  and only late-bound calls (`IDispatch`) reach them, so a form designer or a
  program compiled against the Microsoft type library cannot host them yet.

## How it is checked

- A C program (`tests/mswinsck_dll_test.c`, `TC-0004`) loads the DLL, checks its COM entry
  points and version resource, registers and unregisters it, and lets three
  controls connect, send, read and end over the loopback address.
- `tests/engine_test.cpp` (`TC-0006`) checks states, errors, ports and the
  order of the events over the loopback address.
- A table test (`tests/mswinsck_tables_test.cpp`, `TC-0001`) checks the classes and the
  member kinds.
- WFC compares the table with the type-library evidence
  (`TC-MP0006-comctl-tables-current` for the generated tables) and runs its
  corpus programs against the controls.
