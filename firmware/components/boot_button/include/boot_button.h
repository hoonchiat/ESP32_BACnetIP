/*
 * boot_button — the onboard BOOT button as BACnet points. The button state is
 * published to a Binary Input (BI) Present_Value (1 = pressed) and a press
 * counter to an Analog Input (AI) Present_Value, both via the bacnet_objects
 * simulation/firmware hook. ESP-only; debounced in a small polling task.
 */
#ifndef BOOT_BUTTON_H
#define BOOT_BUTTON_H

#ifdef __cplusplus
extern "C" {
#endif

/* Configure the button GPIO and start the debounce task. Call once at startup,
 * AFTER the BACnet object store is initialised (i.e. after bacnet_ip_start()),
 * so the BI/AI points exist when the task drives them. */
void boot_button_init(void);

#ifdef __cplusplus
}
#endif

#endif /* BOOT_BUTTON_H */
