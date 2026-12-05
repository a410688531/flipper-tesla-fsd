#pragma once

/**
 * wifi_manager.h — WiFi initialisation
 *
 * Tries saved infrastructure WiFi first, then falls back to SoftAP.
 *
 * On-demand hotspot (default): the radio is OFF at boot.  wifi_hotspot_start()
 * brings the SoftAP up when the user asks for it (triple click / serial "ap"),
 * wifi_hotspot_idle() reports when it has sat there with no client long enough
 * that it should be shut down again, and wifi_hotspot_stop() turns the radio
 * off.  Turning the radio off saves ~100 mA compared with leaving the AP
 * beaconing in a parked or driving car.
 */

#include "fsd_handler.h"

/** Start the WiFi AP using credentials from the state. Returns true on success. */
bool wifi_ap_init(const FSDState *state);

/** Try infrastructure WiFi when configured; otherwise start AP. */
bool wifi_init(const FSDState *state);

/** Print the current WiFi dashboard and stream URLs to Serial. */
void wifi_print_status();

// ── On-demand hotspot ────────────────────────────────────────────────────────

/**
 * Bring the SoftAP up now, using the credentials in the state.
 * No-op (returns true) when the hotspot is already on.  Does not try
 * infrastructure WiFi: the AP is what the user asked for, and a station
 * connect attempt would block loop() for up to WIFI_STA_CONNECT_TIMEOUT_MS.
 * @return true when the AP is up.
 */
bool wifi_hotspot_start(const FSDState *state);

/** Turn the AP off and the radio with it (WiFi.mode(WIFI_OFF)). No-op if off. */
void wifi_hotspot_stop();

/** Whether the hotspot is currently up. */
bool wifi_hotspot_is_on();

/**
 * Poll the idle timer.  Returns true when the hotspot is up and has had no
 * associated client for HOTSPOT_IDLE_OFF_MS, i.e. the caller should shut it
 * down.  Cheap: the driver is queried at most every HOTSPOT_POLL_MS.
 */
bool wifi_hotspot_idle();

/** Number of clients currently associated with the AP. */
int wifi_hotspot_clients();
