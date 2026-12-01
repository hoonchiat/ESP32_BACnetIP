/*
 * rgb_led — drives the onboard WS2812 (addressable RGB) LED from a BACnet
 * Analog Output. Initialises the RMT transmitter and registers an output
 * observer so writes to the configured AO's Present_Value set the LED colour
 * (hue sweep: Present_Value 0..100 -> full colour wheel). ESP-only.
 */
#ifndef RGB_LED_H
#define RGB_LED_H

#ifdef __cplusplus
extern "C" {
#endif

/* Bring up the WS2812 driver and hook it to the BACnet object store. Call once
 * at startup, before the BACnet/IP server starts handling writes. */
void rgb_led_init(void);

#ifdef __cplusplus
}
#endif

#endif /* RGB_LED_H */
