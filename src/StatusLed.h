#pragma once

// Connection status on a WS2812 RGB LED (the C3-Zero's onboard one sits on GPIO10).
//
//   green           ESP-NOW connected to a gateway
//   blue            Wi-Fi connected, no ESP-NOW link (yet)
//   amber, blinking connecting: nothing up yet, still inside the grace period
//   red             failed: ESP-NOW gave up, or nothing connected after the grace period
//   magenta         firmware update in progress (set by the OTA handler)
//
// Built only when WATSON_STATUS_LED_PIN is defined (platformio.ini, per environment): on the classic
// ESP32 GPIO10 is a flash pin and must not be driven.

namespace watson
{
    namespace statusled
    {
        void begin();
        // Call from loop(); cheap, and writes the LED only when the colour changes.
        void tick();
        void setUpdating(bool updating);
    } // namespace statusled
} // namespace watson
