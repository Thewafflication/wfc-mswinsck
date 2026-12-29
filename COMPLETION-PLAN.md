# wfc-mswinsck: compatibility completion plan

**Status:** Proposed; baseline 2026-12-03. **Version:** 0.6.7.

**Reference target:** MSWINSCK.OCX 6.1.98.

## Baseline and scope

The WFC evaluator uses a nonblocking socket layer with loopback tests and
follows the measured data, events, errors and socket options of the original.
COM-created objects use the same engine, with sockets and events. Large
transfers and the time of an answer are measured (`control-probe-12` of WFC).

This plan defines proposed work, not a claim that compatibility has been
measured. Scope changes and variances require the relevant owner decision.
The library version and release schedule are not changed by this plan.

## Milestones and increments

Complete increments in order within a milestone; milestones may overlap when
their dependencies and files permit. Each increment produces a reviewable
change with requirements, tests and evidence updated together.

### M1: Surface and baseline

- [x] **M1.1** Confirm Microsoft class identity and reconcile factory
  documentation with DLL tests.
- [x] **M1.2** Inventory the 25 member rows, seven events, state transitions and
  errors against requirements and tests.
- [x] **M1.3** Classify WFC and standalone COM behavior separately.

**Exit recorded 2026-12-05.** The [M1 evidence inventory](M1-EVIDENCE.md)
links the captured surface and current tests. Runtime comparisons and
the target/reference version distinction carry forward to M2.

**Exit:** All increments have linked evidence or an explicitly approved
variance; the milestone status and remaining work are recorded.

### M2: Reference networking probes

- [x] **M2.1** Compare TCP and UDP operations, event ordering, state changes
  and error paths. The first [TCP fixture][tcp-reference] captures defaults,
  range errors, connect, transfer and close; `control-probe-7` of WFC
  captures data types, events, errors and UDP.
- [x] **M2.2** Probe byte arrays, name resolution, send progress and socket
  options. `control-probe-11` of WFC (2026-12-28) has the options, the handle,
  ports, `Bind` and arguments.
- [x] **M2.3** Store fixtures and expected results with reference environment
  identity.

**Exit:** All increments have linked evidence or an explicitly approved
variance; the milestone status and remaining work are recorded.

### M3: Networking completion

- [x] **M3.1** Implement prioritized gaps and add error, ordering and loopback
  regression cases. TC-0004 verifies standalone Protocol and port ranges;
  TC-0006 verifies the errors and the order of the events.
- [x] **M3.2** Support byte-array transfer, asynchronous resolution and events
  within approved scope.
- [x] **M3.3** Implement functional socket and event behavior for standalone
  COM clients. TC-0004 lets three controls talk to each other.

**Exit:** All increments have linked evidence or an explicitly approved
variance; the milestone status and remaining work are recorded.

### M4: Client interoperability

- [ ] **M4.1** Exercise a Microsoft-compiled client, activation and
  registration restoration.
- [ ] **M4.2** Test WFC programs over TCP and UDP and include failure and
  cancellation paths.
- [x] **M4.3** Document address-family and option limits or disposition them
  explicitly. REQ-0001 has them: IPv4 only, and the options of the system.

**Exit:** All increments have linked evidence or an explicitly approved
variance; the milestone status and remaining work are recorded.

### M5: Release readiness

- [ ] **M5.1** Close or disposition in-scope behavior and update compatibility
  records.
- [ ] **M5.2** Verify packaging, traceability and supported platform CI.
- [ ] **M5.3** Publish release readiness and outstanding approved variances.

**Exit:** All increments have linked evidence or an explicitly approved
variance; the milestone status and remaining work are recorded.

## Verification and completion gate

- Every in-scope requirement has a status and linked test or reference
  evidence; unknowns and unsupported behavior are not counted as passing.
- Record reference component, environment, expected and actual behavior,
  and a disposition for each difference. Update compatibility documentation
  in the same increment as behavior or evidence changes.
- Run the library commit gate and x64 verification locally; use CI for x86
  and ARM64. Validate standalone and WFC integration when each is claimed.
- Record approved exclusions, platform results, package verification and
  release readiness before declaring the agreed scope complete.

[tcp-reference]: evidence/reference/6.00.8169-tcp-loopback.txt

## Dependencies and decisions

Reference systems, test fixtures, provider availability and any foreign
client or host support must be identified before their corresponding
increments can close. Existing approved WFC deferrals remain in force.
Library changes that require WFC integration are coordinated separately;
this plan does not authorize changes to the parent WFC repository.
