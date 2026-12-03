# Winsock type-library surface comparison

**Status:** Historical baseline for 0.6.2. Version 0.6.3 uses the captured
table recorded in [M1 evidence](M1-EVIDENCE.md). The reference capture is
from MSWINSCK.OCX 6.00.8169, MSWinsockLib 1.0, with file
SHA-256 `BF7E47C16D7E1C0E88534F4EF95E09D0FD821ED1A06B0D95A389B35364B63FF5`.
The reference capture is `mswinsck-1.0-type-library.json` in WFC's evidence.

Rows compare names, accessor kinds, return types and dispatch IDs in the
captured type library with `src/mswinsck_tables.cpp` at this baseline. `g` is
get, `l` is let and `m` is method. Parameter signatures and behavior are not
compared here. A missing row or a different ID is an open compatibility gap;
these values must not be changed without checking dependent hosting paths.

## Members

| Name | Kind | Reference type / ID | WFC type / ID |
| --- | --- | --- | --- |
| AboutBox | m | Void / -552 | Missing |
| Protocol | g | ProtocolConstants / 3 | Long / 5 |
| Protocol | l | ProtocolConstants / 3 | Long / 5 |
| RemoteHostIP | g | String / 4 | String / 7 |
| LocalHostName | g | String / 5 | String / 2 |
| LocalIP | g | String / 6 | String / 3 |
| SocketHandle | g | Long / 7 | Long / 9 |
| _RemoteHost | g | String / 0 | Missing |
| _RemoteHost | l | String / 0 | Missing |
| RemotePort | g | Long / 1 | Long / 8 |
| RemotePort | l | Long / 1 | Long / 8 |
| LocalPort | g | Long / 2 | Long / 4 |
| LocalPort | l | Long / 2 | Long / 4 |
| State | g | Integer / 8 | Long / 10 |
| BytesReceived | g | Long / 9 | Long / 1 |
| Connect | m | Void / 64 | Void / 14 |
| Listen | m | Void / 65 | Void / 16 |
| Accept | m | Void / 66 | Void / 11 |
| SendData | m | Void / 67 | Void / 18 |
| GetData | m | Void / 68 | Void / 15 |
| PeekData | m | Void / 69 | Void / 17 |
| Close | m | Void / 70 | Void / 13 |
| Bind | m | Void / 71 | Void / 12 |
| RemoteHost | g | String / 10 | String / 6 |
| RemoteHost | l | String / 10 | String / 6 |

## Events

| Name | Kind | Reference type / ID | WFC type / ID |
| --- | --- | --- | --- |
| Error | m | Void / 6 | Void / 5 |
| DataArrival | m | Void / 0 | Void / 4 |
| Connect | m | Void / 1 | Void / 2 |
| ConnectionRequest | m | Void / 2 | Void / 3 |
| Close | m | Void / 5 | Void / 1 |
| SendProgress | m | Void / 3 | Void / 7 |
| SendComplete | m | Void / 4 | Void / 6 |

## Findings at baseline

The captured parameter names, types and optional flags match the old
metadata for the overlapping members and events. Standalone COM uses the
dispatch IDs directly, so the mismatches affect clients that pass Microsoft
IDs. The evaluator finds members and events by name.
