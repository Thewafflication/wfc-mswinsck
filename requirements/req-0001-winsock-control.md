# REQ-0001 — Winsock control (`MSWinsockLib.Winsock`)

**Content type:** Project requirement

**Status:** Proposed (the data, events and errors follow the answers of
MSWINSCK.OCX under Visual Basic 6, `control-probe-7` of the WFC repository)

## Statement

- **Class.** `Begin MSWinsockLib.Winsock` forms (and `As MSWinsockLib.Winsock`)
  resolve to a native non-visual control over WinSock 2; no OCX is needed. The
  `Object=` line of `mswinsck.ocx` is accepted.
- **Members.** Properties `BytesReceived`, `LocalHostName`, `LocalIP`,
  `LocalPort`, `Protocol` (0 TCP, 1 UDP), `RemoteHost`, `RemoteHostIP`,
  `RemotePort`, `SocketHandle`, `State`; methods `Accept`, `Bind`, `Close`,
  `Connect`, `GetData`, `Listen`, `PeekData`, `SendData`; events `Close`,
  `Connect`, `ConnectionRequest`, `DataArrival`, `Error`, `SendComplete`,
  `SendProgress`; constants `sck*`.
- **Dispatch metadata.** The table shall expose all 25 member rows and seven
  events from the MSWinsockLib 1.0 capture with their names, accessor kinds
  and dispatch IDs. This includes `AboutBox` and the default `_RemoteHost`
  property, whose runtime behavior is outside this surface check.
- **States.** 0 closed, 1 open (bound), 2 listening, 4 resolving the name of
  the host, 6 connecting, 7 connected, 8 closing, 9 error. `Connect` and `Bind`
  from a state other than closed raise 40020; `Listen` also works from open and
  does nothing while listening; `SendData` on an unconnected TCP socket raises
  40006; `Protocol` and `LocalPort`, and on TCP `RemoteHost` and `RemotePort`,
  cannot change while open (40020). A port the system chose leaves `LocalPort`
  with `Close`.
- **TCP.** `Connect` starts a non-blocking connection (state 6, or 4 while the
  address of a name is searched) and raises `Connect` when it completes; failure
  raises `Error` with the Winsock number and text, `Scode` (&H800A0000 plus the
  number) and `CancelDisplay` True, and sets state 9. A listening control raises `ConnectionRequest` with a
  request id; `Accept` on a closed control adopts it (state 7); a request not
  accepted by the end of the handler is refused. Incoming bytes are buffered and
  `DataArrival(bytesTotal)` reports the buffered total; the peer closing raises
  `Close` (state 8); what is still in the buffer cannot be read then (40006).
  After `SendData` has returned, one `SendProgress(bytesSent, bytesRemaining)`
  and one `SendComplete` tell of everything sent meanwhile; no bytes raise
  none. `Accept` of an unknown request raises 10038.
- **UDP.** `Bind` opens the socket (state 1); `SendData` sends a datagram to
  `RemoteHost` and `RemotePort`; an arriving datagram sets `RemoteHostIP` and
  `RemotePort` and raises `DataArrival`. What the handler does not read is lost;
  reading a part raises 10040. Datagrams raise no `SendProgress` or
  `SendComplete`.
- **SendData.** A String travels as its ANSI characters, an array of Byte as its
  bytes (the first dimension), Integer, Long, Single, Double, Currency, Date,
  Boolean, Byte and Error as their bytes, Null as none. Other values raise
  40018.
- **GetData.** `GetData var [, type [, maxLen]]` removes bytes from the buffer;
  `PeekData` leaves them. The type is that of a declared variable, else `type`,
  else that of what the Variant holds; an empty Variant takes an array of Byte.
  The types are those of `SendData`, others raise 40018. A value for which the
  bytes do not suffice is zero and leaves them. `maxLen` below 0 raises 10014.
- **Variables.** The events also reach `WithEvents` variables, and
  `ObjectEvent` of a `VBControlExtender`.
- **When events run.** On a real host a timer wakes the loop to poll sockets. A
  scripted headless run polls only in `pump <ms>`, `wait` and DoEvents so that
  event order is deterministic.

## Known limits

IPv4 only; no multicast options. State 5 (host resolved) is not seen by
programs. Data sent just before `Close` is delivered, where the original drops
it. `Source` of `Error` is `Winsock`, not a path. A refused `GetData` leaves the
variable as it was. In compiled programs a `GetData` into a String variable that
names the type Byte array raises error 13, and a read that fails hands nothing
back.

## Verification

**Method:** Test

**References:** `TC-0001`, `TC-0002`, `TC-0003`, `TC-0005`

- `TC-0001` checks the class and every captured member and event dispatch ID.
- `TC-0002` checks the state and type rules (errors 40006, 40018 and 40020).
- `TC-0003` checks the socket layer over loopback (TCP and UDP) and the search
  for the address of a name.
- WFC runs `control-probe-7` (`TC-MP0010-control-probe-7-interpret` and
  `-native`) against the answers of Visual Basic 6.
- `TC-0005` runs the corpus program `196-ocx-winsock-dialog` (TCP and UDP
  over loopback through the control) with WFC.

## Relationships

- **Formerly:** `REQ-0305` of the WFC repository (see `docs/id-map.md`).
- **Related:** `REQ-0002` (the library DLL that carries the member table).