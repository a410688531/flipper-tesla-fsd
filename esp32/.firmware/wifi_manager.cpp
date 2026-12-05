#include "wifi_manager.h"
#include "config.h"
#include <WiFi.h>
#include <Arduino.h>

// ── On-demand hotspot state ──────────────────────────────────────────────────
static bool     g_hotspot_on      = false;  // AP deliberately up
static uint32_t g_last_client_ms  = 0;      // last time a client was associated
static uint32_t g_last_poll_ms    = 0;      // last driver query (rate limit)
static int      g_last_clients    = 0;      // last observed client count

static void wifi_print_urls(const String &ip) {
    Serial.printf("[WiFi] Dashboard: http://%s\n", ip.c_str());
    Serial.printf("[WiFi] HTTP CAN stream: http://%s:82/stream\n", ip.c_str());
}

bool wifi_ap_init(const FSDState *state) {
    WiFi.mode(WIFI_AP);
    // softAP(ssid, password, channel, hidden, max_connection)
    bool ok = WiFi.softAP(state->wifi_ssid, state->wifi_pass, 1, state->wifi_hidden);
    if (ok) {
        String ip = WiFi.softAPIP().toString();
        Serial.printf("[WiFi] AP: \"%s\"%s IP: %s\n",
            state->wifi_ssid,
            state->wifi_hidden ? " (HIDDEN)" : "",
            ip.c_str());
        wifi_print_urls(ip);
    } else {
        Serial.println("[WiFi] AP start FAILED — continuing without web");
    }
    return ok;
}

static bool wifi_sta_init(const FSDState *state) {
    if (state->wifi_sta_ssid[0] == '\0') {
        Serial.println("[WiFi] STA SSID not configured — starting AP");
        return false;
    }

    // The name the router lists for this device. The core applies it when the
    // station interface comes up, so it has to be set before WiFi.mode().
    if (state->wifi_hostname[0]) WiFi.setHostname(state->wifi_hostname);
    WiFi.mode(WIFI_STA);
    WiFi.begin(state->wifi_sta_ssid,
               state->wifi_sta_pass[0] == '\0' ? nullptr : state->wifi_sta_pass);
    Serial.printf("[WiFi] Connecting to \"%s\" as %s", state->wifi_sta_ssid, WiFi.getHostname());

    uint32_t start_ms = millis();
    while (WiFi.status() != WL_CONNECTED &&
           (uint32_t)(millis() - start_ms) < WIFI_STA_CONNECT_TIMEOUT_MS) {
        delay(250);
        Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        String ip = WiFi.localIP().toString();
        Serial.printf("[WiFi] STA connected: \"%s\"\n", state->wifi_sta_ssid);
        Serial.printf("[WiFi] Device IP address: %s\n", ip.c_str());
        wifi_print_urls(ip);
        return true;
    }

    Serial.printf("[WiFi] STA connect failed status=%d — falling back to AP\n",
                  (int)WiFi.status());
    WiFi.disconnect(true);
    delay(100);
    return false;
}

bool wifi_init(const FSDState *state) {
    if (wifi_sta_init(state)) return true;
    return wifi_ap_init(state);
}

// ── On-demand hotspot ────────────────────────────────────────────────────────
// The AP is the expensive part of this firmware (constant beacons, radio never
// dozes) and it is only useful while somebody is actually looking at the
// dashboard.  So it starts on request and stops itself when the last client
// has been gone for HOTSPOT_IDLE_OFF_MS.

bool wifi_hotspot_start(const FSDState *state) {
    if (g_hotspot_on) return true;

    // AP only, never the station path: wifi_sta_init() blocks loop() for up to
    // WIFI_STA_CONNECT_TIMEOUT_MS waiting for a router, which would starve CAN
    // RX/TX — unacceptable when the trigger is a button press in the car.
    if (!wifi_ap_init(state)) return false;

    g_hotspot_on     = true;
    g_last_client_ms = millis();
    g_last_poll_ms   = millis();
    g_last_clients   = 0;
    return true;
}

void wifi_hotspot_stop() {
    if (!g_hotspot_on) return;
    g_hotspot_on   = false;
    g_last_clients = 0;
    // true = also power the interface down; the radio stops beaconing here.
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    Serial.println("[WiFi] Hotspot off — radio off (triple click to start it again)");
}

bool wifi_hotspot_is_on() {
    return g_hotspot_on;
}

int wifi_hotspot_clients() {
    return g_last_clients;
}

bool wifi_hotspot_idle() {
    if (!g_hotspot_on) return false;

    uint32_t now = millis();
    if ((uint32_t)(now - g_last_poll_ms) < HOTSPOT_POLL_MS) return false;
    g_last_poll_ms = now;

    // A phone that is merely asleep stays associated, so "connected" is the
    // right test here: the AP only goes away when nobody is on it at all.
    int clients = WiFi.softAPgetStationNum();
    if (clients != g_last_clients) {
        Serial.printf("[WiFi] Clients: %d\n", clients);
        g_last_clients = clients;
    }
    if (clients > 0) {
        g_last_client_ms = now;
        return false;
    }
    return (uint32_t)(now - g_last_client_ms) >= HOTSPOT_IDLE_OFF_MS;
}

void wifi_print_status() {
    wifi_mode_t mode = WiFi.getMode();

    if (mode == WIFI_OFF) {
        Serial.println("[WiFi] Radio OFF — triple click, or 'ap' in the serial "
                       "monitor, to start the hotspot");
        return;
    }

    if ((mode == WIFI_MODE_STA || mode == WIFI_MODE_APSTA) &&
        WiFi.status() == WL_CONNECTED) {
        String ip = WiFi.localIP().toString();
        Serial.printf("[WiFi] Mode: STA connected to \"%s\"\n", WiFi.SSID().c_str());
        Serial.printf("[WiFi] Device IP address: %s\n", ip.c_str());
        wifi_print_urls(ip);
        return;
    }

    if (mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA) {
        String ip = WiFi.softAPIP().toString();
        Serial.printf("[WiFi] Mode: AP \"%s\"\n", WiFi.softAPSSID().c_str());
        Serial.printf("[WiFi] Device IP address: %s\n", ip.c_str());
        wifi_print_urls(ip);
        return;
    }

    Serial.printf("[WiFi] Not connected. mode=%d status=%d\n",
                  (int)mode, (int)WiFi.status());
}
