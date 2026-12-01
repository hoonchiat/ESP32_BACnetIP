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

**Design phase.** See the specification before any code:

- [`docs/SPECIFICATION.md`](docs/SPECIFICATION.md) — architecture, reuse, conformance, phase plan, open decisions
- [`docs/BACNET_IP.md`](docs/BACNET_IP.md) — BVLC / NPDU / services / UDP glue
- [`docs/OBJECTS.md`](docs/OBJECTS.md) — the 37‑object model, properties, datatypes, commandability

Reuses the proven `bacnet_tag` primitive codec and APDU service‑dispatch design
from [`hoonchiat/BACnetModbus_Thermostat`](https://github.com/hoonchiat/BACnetModbus_Thermostat)
(the BACnet MS/TP sibling).
