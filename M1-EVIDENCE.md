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
table lists 22 members and seven events; state, error and event parity is not
measured. REQ-0001 records the current network behavior and limitations.
The [surface comparison](TYPELIB-COMPARISON.md) records the captured member
and event names, types and dispatch IDs against the current library table.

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
