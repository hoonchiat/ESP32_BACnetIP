# Object model — ESP32_BACnetIP

37 objects: **4 each** of the nine application types plus the **Device** object.
All property and object‑type numbers are ASHRAE 135. Present_Value datatype and
writability follow the object class.

## 1. Object inventory

| Type (id) | Instances | Present_Value | Class‑specific required props | Writable (v1 proposal) |
|-----------|-----------|---------------|-------------------------------|------------------------|
| Analog‑Input `AI` (0) | 0–3 | REAL | Units(117) | read‑only |
| Analog‑Output `AO` (1) | 0–3 | REAL | Units(117), Priority_Array(87), Relinquish_Default(104) | **commandable** |
| Analog‑Value `AV` (2) | 0–3 | REAL | Units(117) | writable (plain) |
| Binary‑Input `BI` (3) | 0–3 | ENUMERATED {0,1} | Polarity(84) | read‑only |
| Binary‑Output `BO` (4) | 0–3 | ENUMERATED {0,1} | Polarity(84), Priority_Array(87), Relinquish_Default(104) | **commandable** |
| Binary‑Value `BV` (5) | 0–3 | ENUMERATED {0,1} | — | writable (plain) |
| Multistate‑Input `MSI` (13) | 0–3 | Unsigned (1..N) | Number_Of_States(74) | read‑only |
| Multistate‑Output `MSO` (14) | 0–3 | Unsigned (1..N) | Number_Of_States(74), Priority_Array(87), Relinquish_Default(104) | **commandable** |
| Multistate‑Value `MSV` (19) | 0–3 | Unsigned (1..N) | Number_Of_States(74) | writable (plain) |
| Device (8) | = device instance | — | see §4 | — |

Default `Number_Of_States` = 4 for every multistate object (configurable).

## 2. Required properties — every application object (Rev 23)

| Property (id) | Type | Notes |
|---------------|------|-------|
| Object_Identifier (75) | BACnetObjectIdentifier | (type, instance) |
| Object_Name (77) | CharacterString | unique within the device, e.g. `AI-0` |
| Object_Type (79) | Enumerated | the type id |
| Present_Value (85) | per class | see §1 / §3 |
| Status_Flags (111) | BitString(4) | {in‑alarm, fault, overridden, out‑of‑service} |
| Event_State (36) | Enumerated | `normal` (0) — no eventing in v1 |
| Out_Of_Service (81) | Boolean | writable; when true, Present_Value is writable even on inputs and the overridden flag is set |
| Property_List (371) | List of property‑id | excludes the three "special" props (Object_Identifier/Name/Type) per 135 |

Plus the class‑specific rows from §1. (Reliability(103) is optional and reported
as `no‑fault‑detected` if we include it.)

## 3. Present_Value semantics

- **Analog**: IEEE‑754 REAL. Optional `Min_Pres_Value`(69)/`Max_Pres_Value`(65)
  range‑check on write (**[DECIDE]** include or omit; omitted v1 → accept any
  finite REAL).
- **Binary**: Enumerated `0 = inactive`, `1 = active`. `Polarity`(84) `normal`
  (0) by default. Optional `Active_Text`(4)/`Inactive_Text`(46) omitted v1.
- **Multistate**: Unsigned `1..Number_Of_States`. Write outside the range →
  Error(property, value‑out‑of‑range). `State_Text`(110) omitted v1.

### 3.1 Commandable objects (AO, BO, MSO) — [DECIDE]
Proposed proper BACnet behavior:
- `Priority_Array`(87): 16 slots, each the class's PV type or **NULL**.
- `Relinquish_Default`(104): the value used when all 16 slots are NULL.
- **WriteProperty(Present_Value, value, priority P)** sets slot P (P defaults to
  16 if absent). Writing **NULL** clears slot P (relinquish).
- Effective **Present_Value** = highest‑priority (lowest index) non‑NULL slot,
  else Relinquish_Default.
- Priorities 6 and 8 have reserved meanings in full BACnet; v1 treats all 16
  uniformly (no minimum‑on‑off / safety interlocks).

If you prefer to **simplify**: drop the priority array entirely and make AO/BO/MSO
plain‑writable like the Value objects (one Present_Value, last write wins). That
removes `Priority_Array`/`Relinquish_Default` from those objects. Say which.

### 3.2 Values (AV, BV, MSV) and Inputs (AI, BI, MSI)
- Values: single writable Present_Value, last write wins (no priority).
- Inputs: read‑only; writable only when `Out_Of_Service` = true (test override),
  which also sets the Status_Flags *overridden* bit.

## 4. Device object (instance = configured device id, 0..4194302)

Required properties reported at Rev 23:

| Property (id) | Value |
|---------------|-------|
| Object_Identifier (75) | (device, instance) |
| Object_Name (77) | configurable, e.g. `ESP32-BACnetIP` |
| Object_Type (79) | device (8) |
| System_Status (112) | `operational` (0) |
| Vendor_Name (121) | configurable string |
| Vendor_Identifier (120) | **[DECIDE]** `0` placeholder |
| Model_Name (70) | `ESP32_BACnetIP` |
| Firmware_Revision (44) | build string |
| Application_Software_Version (12) | build string |
| Protocol_Version (98) | 1 |
| Protocol_Revision (139) | 23 |
| Protocol_Services_Supported (97) | BitString — see §5 |
| Protocol_Object_Types_Supported (96) | BitString — AI,AO,AV,BI,BO,BV,Device,MSI,MSO,MSV |
| Object_List (76) | Device + all 36 objects (array; index 0 = count) |
| Max_APDU_Length_Accepted (62) | 1476 |
| Segmentation_Supported (107) | `no‑segmentation` (3) |
| APDU_Timeout (11) | 3000 ms |
| Number_Of_APDU_Retries (73) | 3 |
| Device_Address_Binding (30) | empty list |
| Database_Revision (155) | 1 |

(Optional, **[DECIDE]**: Description(28), Location(58), Max_Segments_Accepted(167),
Local_Time/Date if TimeSync adopted.)

## 5. Protocol_Services_Supported bitstring

Bits set (BACnetServicesSupported bit positions):

| Bit | Service | Set? |
|-----|---------|------|
| 12 | readProperty | ✅ |
| 14 | readPropertyMultiple | ✅ |
| 15 | writeProperty | ✅ |
| 16 | writePropertyMultiple | ☐ [DECIDE] |
| 17 | deviceCommunicationControl | ✅ |
| 20 | reinitializeDevice | ✅ |
| 26 | i‑Am | ✅ |
| 27 | i‑Have | ☐ (needed for B‑ASC / DM‑DOB‑B) |
| 33 | who‑Has | ☐ (needed for B‑ASC / DM‑DOB‑B) |
| 34 | who‑Is | ✅ |
| 32/36 | timeSynchronization / utcTimeSynchronization | ☐ (needed for B‑ASC / DM‑TS‑B) |

## 6. Object‑IO seam (firmware ↔ pure object layer)

The pure `bacnet_objects` owns the point store and property logic; firmware backs
it with either the simulated store (default) or real I/O. The seam (refined from
the MS/TP `bacnet_object_io_t`) carries a **typed** value and a **priority**:

```c
typedef enum { PV_REAL, PV_ENUM, PV_UNSIGNED } pv_kind_t;
typedef struct { pv_kind_t kind; union { float r; uint32_t u; } v; } pv_t;

/* read effective present value (after priority resolution for outputs) */
bool obj_get_pv(uint16_t type, uint32_t inst, pv_t *out, bool *valid);
/* write present value at priority (1..16; 0 = "no priority" for Values);
   null=true relinquishes that slot on commandable objects.
   returns 0 ok, 1 out-of-range, 2 write-access-denied */
int  obj_write_pv(uint16_t type, uint32_t inst, pv_t val, uint8_t priority, bool null);
```

This keeps all BACnet encoding in the pure layer and leaves firmware only the
value backing — the same split that made the MS/TP core fully host‑testable.
