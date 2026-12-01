# Pure, host-testable BACnet protocol core (Apache-2.0, no third-party stack).
#   bacnet_tag  — APDU primitive tag codec (reused from the MS/TP sibling)
#   bacnet_bvlc — BACnet/IP Virtual Link Control (Annex J)
#   bacnet_npdu — network layer (clause 6)
#   bacnet_apdu — application layer (Phase 1: Who-Is / I-Am)
idf_component_register(
    SRCS "bacnet_tag.c" "bacnet_bvlc.c" "bacnet_npdu.c" "bacnet_apdu.c"
    INCLUDE_DIRS "include"
)
