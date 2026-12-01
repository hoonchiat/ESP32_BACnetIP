# BACnet Protocol Implementation Conformance Statement (PICS)

**Date:** 2026-12-01
**Vendor Name:** DIY Open BAS
**Vendor Identifier:** 0 (unassigned placeholder — bench/evaluation use)
**Product Name:** ESP32_BACnetIP
**Product Model Number:** ESP32-C6
**Application Software Version:** 0.2
**Firmware Revision:** 0.2 (built on ESP-IDF v5.4.4)
**BACnet Protocol Revision:** 23

> Format follows ASHRAE Standard 135 Annex A. The identity fields above match
> the values the Device object reports (Vendor_Name, Model_Name,
> Firmware_Revision, Application_Software_Version). This statement describes the
> protocol conformance of the firmware in this repository; it is not a BTL
> certification. Vendor_Identifier 0 is an unassigned placeholder — a real
> ASHRAE-assigned Vendor ID is required before any certification or deployment.

## 1. Product Description

A BACnet/IP server for the ESP32-C6, implemented from scratch (Apache-2.0, no
third-party/GPL BACnet stack). Wi-Fi station → UDP :47808 → BVLC (Annex J) →
NPDU → APDU. It exposes a fixed object model — 4 each of Analog Input/Output/
Value, Binary Input/Output/Value, and Multi-state Input/Output/Value, plus the
Device object — readable and writable from standard BACnet client tools
(e.g. YABE, VTS). The point backing is an in-RAM simulated store; in this build
a few points are additionally bound to on-board hardware (see §9).

## 2. BACnet Standardized Device Profile (Annex L)

- [ ] BACnet Operator Workstation (B-OWS)
- [ ] BACnet Building Controller (B-BC)
- [ ] BACnet Advanced Application Controller (B-AAC)
- [x] **BACnet Application Specific Controller (B-ASC)**
- [ ] BACnet Smart Sensor (B-SS)
- [ ] BACnet Smart Actuator (B-SA)

## 3. BACnet Interoperability Building Blocks Supported (Annex K)

| BIBB | Name | Role |
|------|------|------|
| DS-RP-B   | Data Sharing — ReadProperty             | B (executes) |
| DS-RPM-B  | Data Sharing — ReadPropertyMultiple     | B (executes) |
| DS-WP-B   | Data Sharing — WriteProperty            | B (executes) |
| DM-DDB-B  | Device Management — Dynamic Device Binding (Who-Is / I-Am) | B |
| DM-DOB-B  | Device Management — Dynamic Object Binding (Who-Has / I-Have) | B |
| DM-DCC-B  | Device Management — DeviceCommunicationControl | B (executes) |
| DM-RD-B   | Device Management — ReinitializeDevice  | B (executes) |
| DM-TS-B   | Device Management — TimeSynchronization | B (receives) |
| DM-UTC-B  | Device Management — UTCTimeSynchronization | B (receives) |

### Application Services detail

| Service | Initiate (A) | Execute (B) |
|---------|:---:|:---:|
| ReadProperty                 |   | ✔ |
| ReadPropertyMultiple (incl. the `all` property reference) |   | ✔ |
| WriteProperty (commandable outputs via 16-level priority array) |   | ✔ |
| DeviceCommunicationControl (with timed re-enable) |   | ✔ |
| ReinitializeDevice (cold/warm restart) |   | ✔ |
| Who-Is / I-Am                | ✔ (I-Am) | ✔ (Who-Is) |
| Who-Has / I-Have             | ✔ (I-Have) | ✔ (Who-Has) |
| TimeSynchronization          |   | ✔ |
| UTCTimeSynchronization       |   | ✔ |

I-Am is transmitted unsolicited at power-up and in response to a matching
Who-Is. I-Have is transmitted in response to a matching Who-Has (by object
identifier or object name). No other services are initiated.

The advertised `Protocol_Services_Supported` bit string sets: readProperty(12),
readPropertyMultiple(14), writeProperty(15), deviceCommunicationControl(17),
reinitializeDevice(20), i-Am(26), i-Have(27), timeSynchronization(32),
who-Has(33), who-Is(34), utcTimeSynchronization(36).

## 4. Segmentation Capability

Segmentation is **not supported** (`Segmentation_Supported` = NO-SEGMENTATION).

- Able to transmit segmented messages: **No**
- Able to receive segmented messages: **No**
- Maximum APDU length accepted: **1476 octets**

## 5. Standard Object Types Supported

All objects are statically instantiated at start-up (instances 0..3 of each
application type). No object is dynamically creatable or deletable via BACnet.
The `Protocol_Object_Types_Supported` bit string sets: Analog-Input(0),
Analog-Output(1), Analog-Value(2), Binary-Input(3), Binary-Output(4),
Binary-Value(5), Device(8), Multi-state-Input(13), Multi-state-Output(14),
Multi-state-Value(19).

| Object Type | Count | Dynamically Creatable/Deletable | Writable properties |
|-------------|:-----:|:-------------------------------:|---------------------|
| Device            | 1 | No | (none) |
| Analog Input      | 4 | No | Present_Value¹, Out_Of_Service |
| Analog Output     | 4 | No | Present_Value² (commandable), Out_Of_Service |
| Analog Value      | 4 | No | Present_Value, Out_Of_Service |
| Binary Input      | 4 | No | Present_Value¹, Out_Of_Service |
| Binary Output     | 4 | No | Present_Value² (commandable), Out_Of_Service |
| Binary Value      | 4 | No | Present_Value, Out_Of_Service |
| Multi-state Input | 4 | No | Present_Value¹, Out_Of_Service |
| Multi-state Output| 4 | No | Present_Value² (commandable), Out_Of_Service |
| Multi-state Value | 4 | No | Present_Value, Out_Of_Service |

¹ Input Present_Value is writable only while `Out_Of_Service` is TRUE.
² Output Present_Value is commandable: writes go to a 16-level priority array
(a write of NULL relinquishes), and the effective value resolves to the highest
non-NULL priority, else `Relinquish_Default`. `Priority_Array` and
`Relinquish_Default` are readable.

Present_Value datatype by class: REAL (analog), ENUMERATED/BinaryPV (binary,
0/1), Unsigned (multi-state, 1..`Number_Of_States`, default 4). All objects
report `Object_Name`, `Object_Type`, `Present_Value`, `Status_Flags`,
`Event_State`, `Out_Of_Service`, `Property_List`, and the type-appropriate
`Units` / `Number_Of_States`. `Polarity` is reported by Binary Input/Output
only (not Binary Value). The `Status_Flags` `overridden` bit is always FALSE
(no local override function); `fault` tracks the point's validity.

The Device object additionally implements the required `Device_Address_Binding`
(an empty list — this node initiates no bindings) and, for DM-TS-B / DM-UTC-B,
`Local_Date`, `Local_Time`, `UTC_Offset` (0) and `Daylight_Savings_Status`
(FALSE); a received TimeSynchronization / UTCTimeSynchronization sets the
device clock, which `Local_Date` / `Local_Time` then read back.

## 6. Data Link Layer Options

- [x] **BACnet/IP (Annex J)** — UDP, default port 0xBAC0 (47808), configurable
- [ ] BACnet/IPv6, MS/TP, ARCNET, Ethernet (ISO 8802-3), Point-To-Point, LonTalk, ZigBee, SC

This device is **not a BBMD** and does **not** perform Foreign Device
registration. BVLC functions other than Original-Unicast, Original-Broadcast,
and Forwarded-NPDU are ignored. Operation is within a single IP subnet.

## 7. Device Address Binding

Static device binding is **not required**. The device answers Who-Is with I-Am
and Who-Has with I-Have so that clients can bind to it dynamically (DM-DDB-B /
DM-DOB-B). The device does not itself initiate bindings to other devices.

## 8. Networking Options

- [ ] Router — not supported
- [ ] Annex H tunneling / BBMD — not supported
- [ ] Foreign Device registration — not supported
- [ ] Network Layer messages — not originated (received NPDU network messages are ignored)

## 9. Character Sets Supported

Indicating support for multiple character sets does not imply simultaneous
support.

- [x] **ANSI X3.4 / UTF-8** (character-set encoding 0)
- [ ] IBM/Microsoft DBCS, JIS X 0208, ISO 8859-1, UCS-2, UCS-4

CharacterString values emitted by this device use encoding 0 and contain ASCII
only (e.g. object names `AI-0`, `AO-1`).

## 10. Gateway / Non-BACnet Equipment

Not a gateway. All objects are native BACnet objects backed by an in-RAM
simulated store. In this firmware build the following points are also bound to
on-board hardware (non-normative, this build only):

- **Analog Output 0** `Present_Value` (0..100) → on-board WS2812 RGB LED (GPIO8),
  mapped as a hue sweep (0 = red, ~33 = green, ~66 = blue).
- **Binary Input 0** `Present_Value` → BOOT button state (1 = pressed).
- **Analog Input 0** `Present_Value` → BOOT-button press counter.
