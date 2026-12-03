# wfc-mswinsck: M1 evidence inventory

**Status:** In progress; source and documentation review, 2026-12-03.

## Scope and evidence

The documented target is MSWINSCK.OCX 6.1.98. The Microsoft class ID and
ProgID in [COMPATIBILITY.md](COMPATIBILITY.md) match the captured type library
and the 32-bit registry of the installed 6.00.8169 control. Its SHA-256 is
`BF7E47C16D7E1C0E88534F4EF95E09D0FD821ED1A06B0D95A389B35364B63FF5`.
The documented 6.1.98 target label still needs reconciliation.
WFC integrates the socket layer; the standalone COM
factory creates table-driven objects without sockets or socket events. The
table lists 25 member rows and seven events; state, error and event parity is not
measured. REQ-0001 records the current network behavior and limitations.
The [surface comparison](TYPELIB-COMPARISON.md) records the old table.
Version 0.6.3 uses the captured names, kinds, types, dispatch IDs and parameter
metadata for all 25 member rows and seven events. TC-0001 checks every
name, accessor kind and dispatch ID.

The evaluator looks up members and events by name. Standalone IDispatch uses
the numeric IDs from the table. Clients that cached or hard-coded WFC-only
IDs from 0.6.2 must resolve them again. `AboutBox` and `_RemoteHost` have
metadata entries, with reference behavior still open.

## Requirement inventory

This list identifies existing records, not a claim of reference parity.
Test IDs are those named in each record; consult its verification section
for scope and the test index for actual execution paths.

| Requirement | Subject | Test IDs named in record |
| --- | --- | --- |
| [REQ-0001](requirements/req-0001-winsock-control.md) | Winsock control (`MSWinsockLib.Winsock`) | TC-0001, TC-0002, TC-0003, TC-0005 |
| [REQ-0002](requirements/req-0002-library-dll-registration.md) | Library DLL and registration with Windows | TC-0004 |

## Remaining M1 work

Complete the member-level and behavior-level matrix, identify reference
fixtures and environment details, and resolve scope decisions in the
[completion plan](COMPLETION-PLAN.md). A test ID in this inventory identifies
an existing test; it does not imply that all associated behavior is verified.
