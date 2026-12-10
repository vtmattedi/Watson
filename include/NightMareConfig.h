#pragma once

// NightMareNetwork feature selection for Watson.
//
// Watson is an acoustic observation device: it publishes two Sensors and one
// Event, and exposes its detector settings as Configs. It needs the Resource
// layer, a network connection, Wi-Fi (broker + OTA) and OTA. It does not need
// HTTP, WebSocket or LVGL.

// NightMare namespace of this installation (docs/architecture/namespaces.md in the library). The
// gateway beacons with its namespace and a device on another one (or on the legacy layout) refuses
// it, so this must match Holmes. Defined here or with -D, not in creds.h: the library reads it in a
// file that never includes creds.h. `NAMESPACE <id>` overrides it at runtime.
#ifndef NM_NAMESPACE
#define NM_NAMESPACE "home"
#endif

#define NM_ENABLE_SETTINGS 1
#define NM_ENABLE_RESOURCES 1
#define NM_ENABLE_NETWORK 1
#define NM_ENABLE_CONSOLE 1
#define NM_ENABLE_WIFI 1
// WATSON_ESPNOW_ONLY (set per environment in platformio.ini) builds MQTT out:
// no MQTT client, no TLS, no failover controller. The ESP32-C3 does not have
// the contiguous heap for a TLS session next to the audio pipeline
// (mbedtls_ssl_setup -0x7F00), so it reports over ESP-NOW alone.
#ifdef WATSON_ESPNOW_ONLY
#define NM_ENABLE_MQTT 0
#else
#define NM_ENABLE_MQTT 1
#endif
#define NM_ENABLE_TELEMETRY 1
#define NM_ENABLE_SCHEDULER 1
#define NM_ENABLE_JOBS 1
// The TLS broker connection validates certificates against the wall clock, so
// SNTP is required even though Watson itself only uses uptime. (Kept in the
// ESP-NOW-only build too: it is cheap and keeps log timestamps meaningful.)
#define NM_ENABLE_TIME_SYNC 1

// OTA is NightMareNetwork's, not a second project-specific ArduinoOTA.
#define NM_ENABLE_OTA 1
// Firmware updates streamed over NightMare Network, through the gateway (docs/architecture/ota.md
// in the library): the only update path an ESP-NOW-only Watson has away from the bench. The image
// must be signed with a key listed here; the private key stays on the PC that runs nm-ota.
#define NM_ENABLE_OTA_STREAM 1
#define NM_OTA_TRUSTED_KEYS {"nm-2026", "c2e8de16d8f58ef16b3603985dfbaca8e8ec83fb39587889a7d5f86dfa7738f9"},
#define NM_ENABLE_HTTP 0
#define NM_ENABLE_WEBSOCKET 0
#define NM_ENABLE_LVGL 0

// Connectivity services. Watson starts ESP-NOW first. Wi-Fi/IP remains up for
// SNTP, OTA and the raw PCM debug server, but MQTT itself stays disabled while
// ESP-NOW is active and is enabled only by Watson's failover controller.
// There is no local broker. ESP-NOW needs NM_ESPNOW_PSK in creds.h.
// The broker profile is a runtime choice (REMOTE, see main.cpp); creds.h has no
// local broker, so only REMOTE exists.
#define NM_NETWORK_ESPNOW 1

// Watson owns MQTT failover timing when both transports are built. Keep
// NightMare from enabling MQTT merely because Wi-Fi/IP is enabled; setup()
// starts Wi-Fi/IP explicitly and enables MQTT only after ESP-NOW fails.
#if NM_ENABLE_MQTT && NM_NETWORK_ESPNOW
#define NM_WIFI_AUTO 0
#endif

#define NM_CONSOLE_BUILTINS 1
// Serial carries the NightMare console (CONFIG ..., > resource ..., and the
// WATSON STATS command registered in main.cpp). It never carries audio.
#define NM_CONSOLE_SERIAL 1

// The Scheduler runs from tickNightMareESP() in loop() rather than in a task
// of its own: loop() spins every few ms, and a task stack is internal RAM that
// the TLS session needs.
#define NM_SCHEDULER_OWN_TASK 0

#define NM_LOG_LEVEL 2

// POSIX TZ for UTC-3 (no DST): the sign is inverted in POSIX notation.
#define NM_TIMEZONE "<-03>3"
