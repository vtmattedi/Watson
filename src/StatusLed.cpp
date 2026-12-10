#include "StatusLed.h"

#ifdef WATSON_STATUS_LED_PIN

#include <Arduino.h>
#include <NightMare.h>

// WS2812 order: green byte first. Watson's C3-Zero takes it (RGB order showed green as red); a
// board whose LED swaps red and green needs LED_COLOR_ORDER_RGB here.
#ifndef WATSON_STATUS_LED_ORDER
#define WATSON_STATUS_LED_ORDER LED_COLOR_ORDER_GRB
#endif

// Channel level 0..255. The LED sits next to the microphone and is bright at full power; a status
// light needs little.
#ifndef WATSON_STATUS_LED_LEVEL
#define WATSON_STATUS_LED_LEVEL 24
#endif

namespace watson
{
    namespace statusled
    {
        namespace
        {
            // How long nothing may be connected before connecting counts as failed.
            constexpr uint32_t kGraceMs = 30000;
            constexpr uint32_t kBlinkMs = 500;
            constexpr uint32_t kTickMs = 50;

            struct Rgb
            {
                uint8_t r, g, b;
                bool operator!=(const Rgb &o) const { return r != o.r || g != o.g || b != o.b; }
            };

            constexpr uint8_t L = WATSON_STATUS_LED_LEVEL;
            constexpr Rgb kOff{0, 0, 0};
            constexpr Rgb kGreen{0, L, 0};
            constexpr Rgb kBlue{0, 0, L};
            constexpr Rgb kAmber{L, static_cast<uint8_t>(L / 2), 0};
            constexpr Rgb kRed{L, 0, 0};
            constexpr Rgb kMagenta{L, 0, L};

            bool updating = false;
            uint32_t lastTickMs = 0;
            // The colour on the LED: a write only when it changes.
            Rgb shown{1, 1, 1};

            void show(const Rgb &c)
            {
                if (!(c != shown))
                    return;
                shown = c;
                rgbLedWriteOrdered(WATSON_STATUS_LED_PIN, WATSON_STATUS_LED_ORDER, c.r, c.g, c.b);
            }

            Rgb wanted(uint32_t now)
            {
                if (updating)
                    return kMagenta;

                using NightMare::ConnectivityState;
#if NM_NETWORK_ESPNOW
                const ConnectivityState espnow = NightMare::EspNow_state();
                if (espnow == ConnectivityState::CONNECTED)
                    return kGreen;
#endif
#if NM_ENABLE_WIFI
                const bool wifi = WiFi_state() == NightMare::WiFiState::CONNECTED;
#else
                const bool wifi = false;
#endif
#if NM_ENABLE_MQTT
                // The MQTT failover build: a broker session is a connection too.
                if (NightMare::Mqtt_state() == ConnectivityState::CONNECTED)
                    return kBlue;
#endif
#if NM_NETWORK_ESPNOW
                if (espnow == ConnectivityState::ERROR)
                    return kRed;
#endif
                if (wifi)
                    return kBlue;
                if (now < kGraceMs)
                    return (now / kBlinkMs) % 2 ? kAmber : kOff;
                return kRed;
            }
        } // namespace

        void begin()
        {
            show(kOff);
        }

        void tick()
        {
            const uint32_t now = millis();
            if (now - lastTickMs < kTickMs)
                return;
            lastTickMs = now;
            show(wanted(now));
        }

        void setUpdating(bool on)
        {
            updating = on;
            lastTickMs = 0;
            tick();
        }
    } // namespace statusled
} // namespace watson

#else

namespace watson
{
    namespace statusled
    {
        void begin() {}
        void tick() {}
        void setUpdating(bool) {}
    } // namespace statusled
} // namespace watson

#endif
