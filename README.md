# ESP32_BACnetIP

A **BACnet/IP server** for the **ESP32‑C6** over Wi‑Fi, built from scratch
(Apache‑2.0, no third‑party/GPL stack). Exposes a fixed object model — **4 each
of AI, AO, AV, BI, BO, BV, MSI, MSO, MSV** plus the Device object — at
**Protocol_Revision 23**, discoverable and read/writable from BACnet tools
(YABE, VTS).

Protocol layers (all in‑house):

```
Wi-Fi station → UDP :47808 → BVLC (Annex J) → NPDU (clause 6) → APDU (Rev 23) → objects
```

The protocol core is pure C and host‑tested; the ESP32 provides only Wi‑Fi/UDP
transport and the point backing. CI runs the host unit tests and compiles the
ESP32‑C6 device image on every push.

## Status

- **Phase 1 (done):** Wi-Fi station + BACnet/IP transport (BVLC/NPDU/UDP), device
  discovery (Who-Is → I-Am). Host-tested; ESP32-C6 image builds in CI.
- **Phase 2 (done):** object server — 36 objects (AI/AO/AV/BI/BO/BV/MSI/MSO/MSV ×4)
  + Device, with typed Present_Value (REAL/ENUMERATED/Unsigned), commandable
  outputs (16-level Priority_Array + Relinquish_Default), and ReadProperty /
  ReadPropertyMultiple / WriteProperty (incl. RPM `all`). Readable/writable from
  YABE/VTS; backed by an in-RAM simulated point store.
- **Phase 3 (done):** device management — DeviceCommunicationControl (with
  timed re-enable), ReinitializeDevice (cold/warm restart), Who-Has → I-Have
  (by object-id or name), and a TimeSync/UTCTimeSync receiver. All the B-ASC
  BIBBs (DS-RP/RPM/WP-B, DM-DDB-B, DM-DOB-B, DM-DCC-B, DM-RD-B, DM-TS-B) are
  now covered, and advertised in Protocol_Services_Supported.
- **Phase 4 (done):** persisted configuration — device instance, UDP port,
  vendor id, Object_Name and Wi-Fi credentials are stored in NVS and loaded at
  boot, seeded from the menuconfig defaults on first boot. (Runtime
  provisioning via SoftAP/BLE is intentionally out of scope — set defaults in
  `menuconfig`, or change NVS values, and reboot.)

See the specification:

- [`docs/SPECIFICATION.md`](docs/SPECIFICATION.md) — architecture, reuse, conformance, phase plan, open decisions
- [`docs/BACNET_IP.md`](docs/BACNET_IP.md) — BVLC / NPDU / services / UDP glue
- [`docs/OBJECTS.md`](docs/OBJECTS.md) — the 37‑object model, properties, datatypes, commandability
- [`docs/PICS.md`](docs/PICS.md) — BACnet PICS (device profile, BIBBs, object types, data link)

Reuses the proven `bacnet_tag` primitive codec and APDU service‑dispatch design
from [`hoonchiat/BACnetModbus_Thermostat`](https://github.com/hoonchiat/BACnetModbus_Thermostat)
(the BACnet MS/TP sibling).
