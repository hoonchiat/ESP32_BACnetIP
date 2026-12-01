# ESP32_BACnetIP — Specification

A **BACnet/IP server** (device) built from scratch for the **ESP32‑C6** over
**Wi‑Fi**. It exposes a fixed object model — **4 each of AI, AO, AV, BI, BO,
BV, MSI, MSO, MSV** plus the Device object — and answers the core BACnet data‑
sharing and device‑management services at **Protocol_Revision 23**.

No third‑party BACnet stack and no GPL code: the protocol layers (BVLC, NPDU,
APDU, object server) are implemented in‑house under **Apache‑2.0**, reusing the
`bacnet_tag` primitive encoder and the service‑dispatch design already proven in
`hoonchiat/BACnetModbus_Thermostat` (the MS/TP sibling).

> Status: **DRAFT for review.** Open design decisions are marked **[DECIDE]**.
> Nothing is built until this document is approved.

---

## 1. Goals & non‑goals

**Goals**
- A conformant BACnet/IP server a workstation (YABE, VTS, BACnet Browser) can
  discover, read, write and interrogate.
- A clean, fixed object set: 9 object types × 4 instances = 36 application
  objects, each with its Protocol_Revision 23 required properties.
- Fully host‑testable protocol core (the ESP32 is only the transport + I/O), the
  same philosophy as the MS/TP project: pure C logic, thin hardware layer, host
  unit tests green in CI, device image compiled in CI.
- Device profile target: **B‑ASC** (BACnet Application Specific Controller) — see
  §6 for the BIBB gap list.

**Non‑goals (v1)**
- No routing (the device is a single BACnet node on one IP network, not a
  router).
- No segmentation (responses fit one BACnet/IP APDU; see §4.4).
- No COV subscriptions, alarming/events, trending, file objects, or schedule
  objects.
- No TLS/BACnet‑SC (this is classic BACnet/IP over UDP).

---

## 2. Target hardware

| Item | Choice |
|------|--------|
| MCU | ESP32‑C6 (RISC‑V, Wi‑Fi 6 2.4 GHz) |
| Toolchain | ESP‑IDF ≥ 5.2 (CI pins release‑v5.4, same as MS/TP) |
| Network | Wi‑Fi **station** mode; BACnet/IP over UDP |
| UDP port | 47808 (0xBAC0) default, configurable |
| Persistence | NVS for Wi‑Fi credentials + BACnet config (device instance, port, name) |

The radio is the only peripheral strictly required. Physical I/O to back the
Present_Values is **[DECIDE]** (see §7). The default build backs them with an
in‑RAM simulated point store so the device is fully exercisable on the bench
with no wiring.

---

## 3. Architecture (layers)

```
           ┌──────────────────────────────────────────────┐
           │  Application / object model (37 objects)       │  bacnet_objects  (pure)
           │  present-value store, priority arrays, props   │
           ├──────────────────────────────────────────────┤
           │  APDU — service dispatch (Rev 23)              │  bacnet_apdu     (pure)
           │  Who-Is/I-Am, RP, RPM, WP, (WPM), DCC, RD       │
           │  tag/primitive codec                           │  bacnet_tag      (pure, REUSED)
           ├──────────────────────────────────────────────┤
           │  NPDU — network layer (clause 6)              │  bacnet_npdu     (pure, NEW)
           │  version/control, no routing, APDU in/out       │
           ├──────────────────────────────────────────────┤
           │  BVLC — BACnet/IP virtual link (Annex J)       │  bacnet_bvlc     (pure, NEW)
           │  Original-Unicast/Broadcast, Forwarded, FD reg  │
           ├──────────────────────────────────────────────┤
           │  UDP socket (lwIP) + Wi-Fi station             │  bacnet_ip       (ESP glue, NEW)
           │  rx task → decode → dispatch → encode → tx      │
           └──────────────────────────────────────────────┘
```

A received datagram flows **up** (BVLC → NPDU → APDU → objects) and the response
flows back **down**. Each pure layer is a function over byte buffers with no ESP
dependency, so each is unit‑tested on the host exactly like the MS/TP frame/FSM
layers.

### Reuse map

| Component | Origin | Plan |
|-----------|--------|------|
| `bacnet_tag` | MS/TP project | **Reuse unchanged** — tag/primitive encode+decode (unsigned, enumerated, real, boolean, bitstring, object‑id, char‑string, context tags). |
| `bacnet_apdu` | MS/TP project | **Adapt.** Service parsing (RP/RPM/WP/DCC/RD/Who‑Is) is reused; Present_Value encode/decode becomes **typed by object class** (REAL / ENUMERATED / Unsigned) and gains the commandable‑output path (priority array). |
| `bacnet_bvlc` | — | **New.** Annex J link control. |
| `bacnet_npdu` | — | **New.** Clause‑6 network header (local, no routing). |
| `bacnet_objects` | — | **New.** The 37‑object table + present‑value/priority store. |
| `bacnet_ip` | — | **New.** Wi‑Fi + UDP socket + rx/tx task (ESP glue). |
| `bacnet_crc` | MS/TP project | **Dropped** — MS/TP‑only (IP uses UDP checksums). |

---

## 4. Protocol scope (summary — full detail in BACNET_IP.md)

### 4.1 BVLC (Annex J) — functions handled
- `0x0A` Original‑Unicast‑NPDU — unicast requests/responses.
- `0x0B` Original‑Broadcast‑NPDU — receive Who‑Is etc.; send I‑Am broadcast.
- `0x04` Forwarded‑NPDU — accept (from a BBMD); unwrap and process.
- `0x05` Register‑Foreign‑Device — **[DECIDE]** client role (register to a BBMD to
  work across subnets). v1 default: **respond to BVLC, local broadcast only**;
  FD registration is a Phase‑2 option.
- `0x00` BVLC‑Result — emit on errors / ack where required.
- BBMD tables (WriteBDT/ReadBDT/ReadFDT) — **not** implemented (this device is not
  a BBMD); return BVLC‑Result NAK where a response is required.

### 4.2 NPDU (clause 6)
Local traffic only: version `0x01`, control byte with no DNET/SNET. Decode
incoming (reject/ignore network‑layer messages and routed APDUs destined
elsewhere); encode outgoing with "expecting reply" per service.

### 4.3 Services (server side, Rev 23)
ReadProperty, ReadPropertyMultiple, WriteProperty, DeviceCommunicationControl,
ReinitializeDevice, Who‑Is → I‑Am. **[DECIDE]** add WritePropertyMultiple and
Who‑Has → I‑Have (the latter is required for the B‑ASC profile).

### 4.4 Limits
- Max APDU accepted: **1476** (BACnet/IP MTU class). Segmentation: **not
  supported** — an RPM that would exceed one APDU returns an abort
  (buffer‑overflow) rather than segmenting.
- One outstanding request at a time (no transaction state machine needed for a
  pure server answering confirmed requests synchronously).

---

## 5. Object model (summary — full detail in OBJECTS.md)

36 application objects + 1 Device object:

| Class | Types | Instances | Present_Value datatype | Writable |
|-------|-------|-----------|------------------------|----------|
| Analog | AI(0), AO(1), AV(2) | 0..3 each | REAL | AO/AV yes; AI no |
| Binary | BI(3), BO(4), BV(5) | 0..3 each | ENUMERATED (0/1) | BO/BV yes; BI no |
| Multistate | MSI(13), MSO(14), MSV(19) | 0..3 each | Unsigned (1..N) | MSO/MSV yes; MSI no |
| Device | DEV(8) | = configured device instance | — | — |

**[DECIDE] Commandability.** Proposed: **outputs (AO/BO/MSO) are commandable** —
they carry `Priority_Array` (16 levels) + `Relinquish_Default`, and WriteProperty
to Present_Value writes at a priority (NULL relinquishes). **Values (AV/BV/MSV)
are simply writable** (single Present_Value, no priority array). **Inputs
(AI/BI/MSI) are read‑only** (writable only through `Out_Of_Service` + Present_
Value override, which is standard). Confirm or simplify (e.g. "all writable
points are plain single‑value writes, no priority arrays").

Every object carries its Rev‑23 required set (Object_Identifier, Object_Name,
Object_Type, Present_Value, Status_Flags, Event_State, Out_Of_Service,
Property_List, plus class‑specific Units / Polarity / Number_Of_States). The
Device object reports the full required set incl. Object_List,
Protocol_Services_Supported and Protocol_Object_Types_Supported.

---

## 6. Conformance

- **Protocol_Version** 1, **Protocol_Revision** 23.
- **Protocol_Object_Types_Supported**: AI, AO, AV, BI, BO, BV, Device, MSI, MSO,
  MSV.
- **Protocol_Services_Supported**: readProperty, readPropertyMultiple,
  writeProperty, deviceCommunicationControl, reinitializeDevice, who‑Is, i‑Am
  (+ writePropertyMultiple, who‑Has/i‑Have if adopted).
- **Device profile — B‑ASC.** Required BIBBs: DS‑RP‑B, DS‑RPM‑B, DS‑WP‑B,
  DM‑DDB‑B, DM‑DOB‑B, DM‑DCC‑B, DM‑RD‑B, DM‑TS‑B *or* DM‑UTC‑B. **Gap to close for
  a clean B‑ASC claim:** DM‑DOB‑B (Who‑Has/I‑Have) and a TimeSync receiver
  (DM‑TS‑B/UTC) — both small, scheduled in the phase plan. **[DECIDE]** whether to
  claim B‑ASC (adds those two) or ship a reduced profile (DS + DM‑DDB/DCC/RD).
- **Vendor_Identifier**: placeholder `0` until a real ASHRAE vendor ID is
  assigned. **[DECIDE]** supply one, or keep the placeholder for bench testing.

---

## 7. I/O backing — [DECIDE]

What drives the Present_Values?
- **(A, default)** *Simulated store*: an in‑RAM point table; AO/BO/MSO reflect
  what's written, AI/BI/MSI follow a settable test pattern. Lets the whole stack
  be validated with YABE/VTS and no wiring.
- **(B)** *Real I/O*: map some objects to GPIO/ADC/relays (and optionally the
  SHT40 from the other projects for an AI). Needs a pin map.

Proposed: build (A) first (it's needed for testing regardless), expose a thin
`point hooks` seam so (B) can back specific objects later.

---

## 8. Build, test & CI

Mirrors the MS/TP project (which now builds green in CI on both workflows):
- **Host unit tests** (`firmware/test/host`, `make`): `bacnet_tag`, `bacnet_bvlc`,
  `bacnet_npdu`, `bacnet_apdu` (per object class + commandable path),
  `bacnet_objects`. Each a standalone C program with a `CHECK` harness.
- **`.github/workflows/ci.yml`** — host tests.
- **`.github/workflows/esp-build.yml`** — `espressif/esp-idf-ci-action@v1`,
  `release-v5.4`, target `esp32c6`, compiles the device image. (Lessons already
  folded in: no unresolved managed components; C++ `main/` avoids C‑isms.)
- A loopback integration test on host: feed a captured Who‑Is / RP / WP datagram
  through BVLC→NPDU→APDU→objects and assert the response bytes.

---

## 9. Phase plan

1. **Phase 1 — link layer.** `bacnet_bvlc` + `bacnet_npdu` (pure + host tests);
   `bacnet_ip` Wi‑Fi station + UDP socket + rx/tx task; answer Who‑Is with I‑Am
   (device is discoverable). 
2. **Phase 2 — object server.** `bacnet_objects` (37 objects, typed PV, priority
   arrays per §5 decision) + adapted `bacnet_apdu` (RP/RPM/WP); readable/writable
   from YABE.
3. **Phase 3 — device management.** DCC, ReinitializeDevice, Device object full
   property set, Protocol_*_Supported bitstrings; (optional) WPM, Who‑Has/I‑Have,
   TimeSync for the B‑ASC claim.
4. **Phase 4 — persistence & provisioning.** NVS for Wi‑Fi creds + BACnet config;
   Wi‑Fi provisioning path **[DECIDE]** (hardcoded build‑time creds vs SoftAP/
   captive provisioning vs `idf.py` menuconfig default).

---

## 10. Open decisions (collected)

1. **Commandability** of outputs/values (§5) — priority arrays vs plain writes.
2. **Device profile** — claim B‑ASC (adds Who‑Has/I‑Have + TimeSync) or reduced.
3. **Foreign‑Device registration** (§4.1) — needed only to work across subnets.
4. **I/O backing** (§7) — simulated store vs real pins.
5. **Vendor_Identifier** (§6).
6. **Wi‑Fi provisioning** (§9 Phase 4).

Defaults I'll assume **unless you say otherwise**: commandable outputs +
plain‑writable values; claim B‑ASC and close the two BIBB gaps; no FD
registration in v1; simulated point store; vendor ID 0; Wi‑Fi creds via
menuconfig/NVS for now.
