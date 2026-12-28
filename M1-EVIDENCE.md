# wfc-mswinsck: M1 evidence inventory

**Status:** In progress; source and documentation review, 2026-12-03.

## Scope and evidence

The documented target is MSWINSCK.OCX 6.1.98. The Microsoft class ID and
ProgID in [COMPATIBILITY.md](COMPATIBILITY.md) match the captured type library
and the 32-bit registry of the installed 6.00.8169 control. Its SHA-256 is
`BF7E47C16D7E1C0E88534F4EF95E09D0FD821ED1A06B0D95A389B35364B63FF5`.
The documented 6.1.98 target label still needs reconciliation.
WFC and the standalone COM factory share one engine with sockets and events
(since 2026-12-28; before that the COM objects had none). The
table lists 25 member rows and seven events; state, error and event behavior is
measured by `control-probe-7` and `control-probe-11` of WFC. REQ-0001 records the current network behavior and limitations.
The [surface comparison](TYPELIB-COMPARISON.md) records the old table.
Version 0.6.3 uses the captured names, kinds, types, dispatch IDs and parameter
metadata for all 25 member rows and seven events. TC-0001 checks every
name, accessor kind and dispatch ID.

The evaluator looks up members and events by name. Standalone IDispatch uses
the numeric IDs from the table. Clients that cached or hard-coded WFC-only
IDs from 0.6.2 must resolve them again. The standalone COM test covers
`_RemoteHost` and `RemoteHost` sharing one String. The alias follows from
the captured default member type and name. Live reference behavior,
including `AboutBox`, remains open.

## Requirement inventory

This list identifies existing records, not a claim of reference parity.
Test IDs are those named in each record; consult its verification section
for scope and the test index for actual execution paths.

| Requirement | Subject | Test IDs named in record |
| --- | --- | --- |
| [REQ-0001](requirements/req-0001-winsock-control.md) | Winsock control (`MSWinsockLib.Winsock`) | TC-0001, TC-0002, TC-0003, TC-0004, TC-0005, TC-0006 |
| [REQ-0002](requirements/req-0002-library-dll-registration.md) | Library DLL and registration with Windows | TC-0004 |

## State and behavior evidence

The captured member and event rows are listed in the
[type-library comparison](TYPELIB-COMPARISON.md). TC-0001 checks their names,
kinds and dispatch IDs in the current build.

| Boundary | Current evidence | Open reference work |
| --- | --- | --- |
| State guards | TC-0002 checks 40006 and 40020, Listen from Closed/Open, and the Closed guard for Bind, Connect, Accept and Protocol | Compared by `control-probe-11` of WFC (2026-12-28) |
| TCP and UDP transport | TC-0003 exercises the socket layer over loopback | Compared by the probes of WFC; TC-0006 keeps the results |
| Evaluator calls and events | TC-0005 exercises TCP connection and data, UDP exchange and buffer behavior | Compared by `control-probe-7` (2026-12-16) and `control-probe-11` (2026-12-28) of WFC |
| Standalone COM | TC-0004 covers activation, registration, the default host property, sockets and events | A Microsoft-compiled client |

M1 records the installed reference, surface and current evidence.
M2 compares runtime behavior on that reference. See the
[completion plan](COMPLETION-PLAN.md).
