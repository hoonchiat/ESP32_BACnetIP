# BACnet/IP link layer — BVLC, NPDU, services

Detail for the two new pure layers (`bacnet_bvlc`, `bacnet_npdu`) and how the
reused APDU layer sits on top. References ASHRAE 135 **Annex J** (BACnet/IP) and
**clause 6** (network layer), **Protocol_Revision 23**.

A BACnet/IP datagram is:

```
UDP payload:
┌──────── BVLC ────────┬──────────── NPDU ────────────┬──── APDU ────┐
│ 0x81 │ func │ length │ ver │ ctrl │ [routing...]     │ service...   │
│  1B  │  1B  │  2B    │ 1B  │ 1B   │ (absent locally) │              │
└──────────────────────┴──────────────────────────────┴──────────────┘
         └─ length = total octets incl. the BVLC header
```

---

## 1. BVLC (Annex J)

### 1.1 Header
Every BACnet/IP message begins with:
- **Type** = `0x81` (BACnet/IP). Anything else → drop.
- **Function** = 1 byte (table below).
- **Length** = 2 bytes, big‑endian, *total* BVLC message length including these 4
  header bytes. Validate against the UDP payload length; mismatch → drop.

### 1.2 Functions

| Func | Name | Direction | v1 behavior |
|------|------|-----------|-------------|
| `0x00` | BVLC‑Result | tx/rx | Emit on error or where a NAK is required; ignore inbound results. |
| `0x01` | Write‑Broadcast‑Distribution‑Table | rx | NAK (not a BBMD). |
| `0x02` | Read‑Broadcast‑Distribution‑Table | rx | NAK. |
| `0x03` | Read‑BDT‑Ack | rx | ignore. |
| `0x04` | **Forwarded‑NPDU** | rx | Accept: skip the 6‑byte B/IP address of the originating device, process the inner NPDU. Replies go unicast to that origin. |
| `0x05` | **Register‑Foreign‑Device** | tx (opt) | **[DECIDE]** client role only; see §1.4. As a server we do not accept registrations (not a BBMD). |
| `0x06` | Read‑Foreign‑Device‑Table | rx | NAK. |
| `0x08` | Delete‑Foreign‑Device‑Table‑Entry | rx | NAK. |
| `0x09` | Distribute‑Broadcast‑To‑Network | rx | NAK (not a BBMD). |
| `0x0A` | **Original‑Unicast‑NPDU** | tx/rx | Primary path: inner NPDU is for us; reply unicast. |
| `0x0B` | **Original‑Broadcast‑NPDU** | rx/tx | Inbound broadcasts (Who‑Is); outbound I‑Am and unsolicited broadcasts. |

### 1.3 Encoding rules
- **Receiving**: parse header, switch on function. For `0x0A`/`0x0B` the payload
  after the 4‑byte header is the NPDU. For `0x04`, the payload is `6‑byte origin
  B/IP (4 IP + 2 port) + NPDU`; remember the origin for the reply.
- **Sending a unicast reply**: wrap NPDU in `0x0A`, send to the requester's
  IP:port (or, for a forwarded request, the original origin address).
- **Sending a broadcast** (I‑Am): wrap in `0x0B`, send to the local IP broadcast
  address on port 47808.

### 1.4 Foreign Device registration — [DECIDE]
To be reachable from another IP subnet without a local BBMD, the device registers
with a remote BBMD via `0x05` (IP, port, TTL) and periodically re‑registers
before TTL expiry; the BBMD then forwards broadcasts to us as `0x04`. This is the
only part that needs an outbound timer + config (BBMD IP/port/TTL). **Default:
off in v1** (local broadcast domain only). Turn on in Phase 2 if cross‑subnet
discovery is required.

### 1.5 Host test plan (`test_bacnet_bvlc`)
Encode/decode each handled function; verify length field; verify Forwarded‑NPDU
origin extraction; verify a malformed header (wrong type, short length, length
mismatch) is rejected; round‑trip Original‑Unicast wrap/unwrap.

---

## 2. NPDU (clause 6)

### 2.1 Control octet
```
bit7  1 = network-layer message (NSDU), 0 = APDU present        → we only accept 0
bit6  reserved (0)
bit5  1 = DNET/DLEN/DADR present (destination is remote)        → routed; see §2.3
bit4  reserved (0)
bit3  1 = SNET/SLEN/SADR present (source is remote)
bit2  1 = expecting reply
bit1,0 priority (00 normal ... 11 life-safety)
```

### 2.2 Local traffic (the common case)
Inbound local request: version `0x01`, control `0x04` (expecting reply) or `0x00`.
No DNET/SNET. The APDU follows immediately. We encode outgoing replies as version
`0x01`, control `0x00` (no reply expected for a response), APDU after.

### 2.3 Routed / network‑layer messages
- If **bit7 = 1** (network‑layer message, e.g. Who‑Is‑Router‑To‑Network): **ignore**
  (we are not a router). 
- If **DNET present** and it is not our network / not global broadcast: the APDU is
  destined elsewhere — **ignore**. If DNET = global broadcast (`0xFFFF`), process
  the APDU and, when replying, echo the source routing info (SNET/SADR) back so
  the reply can be routed home. **[DECIDE]** v1 can simplify to *local + global‑
  broadcast only*, deferring full SNET echo if no router is in the test setup.
- If **SNET present** on an inbound request we must answer, preserve SNET/SLEN/SADR
  to build the reply's destination routing. (Kept minimal in v1.)

### 2.3 Host test plan (`test_bacnet_npdu`)
Decode local request (ctrl 0x04) → APDU offset + "expecting reply" flag; reject
network‑layer messages (bit7); encode a local response header; (if adopted) a
global‑broadcast request with SNET echoed into the reply.

---

## 3. APDU on top (reused/adapted `bacnet_apdu`)

The APDU layer is unchanged in shape from the MS/TP project: it takes the NPDU
*payload* (the APDU bytes), dispatches by PDU type + service choice, and writes a
response APDU. What changes for this project:

- **Typed Present_Value.** The object‑IO seam returns a *typed* value (REAL for
  analog, ENUMERATED for binary, Unsigned for multistate) instead of a bare
  float, so RP/RPM encode the correct application tag and WP decodes/validates the
  correct tag. See OBJECTS.md §3.
- **Commandable outputs.** WriteProperty to an output's Present_Value carries a
  write *priority* (1..16) and may be NULL (relinquish). The object layer stores
  the priority array and computes the effective Present_Value. RP of
  `Priority_Array` (87) and `Relinquish_Default` (104) is supported for outputs.

### 3.1 PDU types / responses
- Unconfirmed‑Request (Who‑Is) → broadcast Unconfirmed‑Request I‑Am.
- Confirmed‑Request (RP/RPM/WP/DCC/RD) → Complex‑ACK (RP/RPM), Simple‑ACK
  (WP/DCC/RD), or Error/Reject/Abort.
- Error classes used: object (unknown‑object), property (unknown‑property,
  write‑access‑denied), services (value‑out‑of‑range, inconsistent‑parameters),
  abort (buffer‑overflow when an RPM response would exceed one APDU).

### 3.2 Host test plan (`test_bacnet_apdu`)
Extends the MS/TP suite: RP/WP of a REAL (AV), an ENUMERATED (BV), an Unsigned
(MSV); WP at priority N to an AO then RP of Priority_Array; WP NULL relinquish →
Present_Value falls back to Relinquish_Default; WP to an input → write‑access‑
denied; RPM across mixed types; unknown object/property errors; Who‑Is → I‑Am.

---

## 4. UDP / Wi‑Fi glue (`bacnet_ip`, ESP only)

- Wi‑Fi **station**; on `IP_EVENT_STA_GOT_IP`, open a UDP socket bound to
  `0.0.0.0:47808` with `SO_BROADCAST`.
- One rx task: `recvfrom` → `bacnet_bvlc` decode → `bacnet_npdu` decode →
  `bacnet_apdu_process` → encode back down → `sendto` (unicast to sender, or
  broadcast for I‑Am).
- Compute the IPv4 broadcast address from the station IP + netmask for outbound
  `0x0B`.
- Device config (instance, UDP port, object names, optional BBMD) from NVS;
  defaults in `Kconfig.projbuild`.
- Not host‑compiled (pure layers carry the logic + tests); kept thin.
