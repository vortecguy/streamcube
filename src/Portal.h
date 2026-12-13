// The device's web server: settings page, status API and firmware upload. In setup mode the device also
// runs its own hotspot with a captive portal, so a phone that joins it lands on the settings page.
#pragma once

#include <Arduino.h>

#include <functional>

namespace portal {

constexpr const char* SETUP_SSID = "StreamCube-Setup";

void begin(bool setupHotspot, std::function<String()> statusJson);
// Called after "Sign out" or a new YouTube app (OAuth client) on the settings page, so the device
// starts the sign-in again.
void setYouTubeHook(std::function<void()> hook);
// Called when brightness settings change from the page: previewLevel >= 0 shows that level for a
// short while; -1 means "apply the (possibly new) schedule now".
void setBrightnessHook(std::function<void(int previewLevel)> hook);
void startHotspot();
void stopHotspot();
void loop();
bool restartRequested();

}  // namespace portal
