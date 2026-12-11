#ifdef MESHTASTIC_INCLUDE_INKHUD

#include "./SatellitesApplet.h"

#include "graphics/niche/InkHUD/Applets/User/BigClock/BigClockApplet.h"

#include "RTC.h"
#include "gps/GPS.h"
#include <math.h>

using namespace NicheGraphics;

static constexpr uint32_t CHECK_INTERVAL_MS = 30 * 1000UL;

InkHUD::SatellitesApplet::SatellitesApplet() : concurrency::OSThread("SatellitesApplet")
{
    OSThread::setIntervalFromNow(CHECK_INTERVAL_MS);
}

void InkHUD::SatellitesApplet::onForeground()
{
    drawn.clear();
}

int32_t InkHUD::SatellitesApplet::runOnce()
{
#if !MESHTASTIC_EXCLUDE_GPS && HAS_GPS
    if (gps) {
        talking = gps->bytesReceived() != lastBytes;
        lastBytes = gps->bytesReceived();
    }
#endif
    if (isForeground() && statusText() != drawn)
        requestUpdate();
    return CHECK_INTERVAL_MS;
}

std::string InkHUD::SatellitesApplet::statusText()
{
#if !MESHTASTIC_EXCLUDE_GPS && HAS_GPS
    if (!gps || !gps->isConnected())
        return "No GPS chip found";
    if (config.position.gps_mode != meshtastic_Config_PositionConfig_GpsMode_ENABLED)
        return "GPS is turned off";

    const meshtastic_Position &p = gps->p;
    const bool imperial = config.display.units == meshtastic_Config_DisplayConfig_DisplayUnits_IMPERIAL;
    char buf[48];
    std::string s;

    // First line: satellite count, then the headline status
    s += std::to_string(p.sats_in_view) + "\n";
    if (gps->hasLock())
        s += p.fix_type == 2 ? "2D fix" : "3D fix";
    else if (p.timestamp && !talking)
        s += "Resting until next fix";
    else if (p.sats_in_view)
        s += "Tracking, no fix yet";
    else if (gps->hasSatelliteTime())
        s += "Hearing sats, no fix yet";
    else
        s += "Searching the sky";
    s += "\n";

    if (p.timestamp) {
        const float hdop = p.HDOP / 100.0f;
        snprintf(buf, sizeof(buf), "Accuracy\t%s (HDOP %.1f)\n",
                 hdop < 2    ? "Great"
                 : hdop < 5  ? "Good"
                 : hdop < 10 ? "Fair"
                             : "Poor",
                 hdop);
        s += buf;
        snprintf(buf, sizeof(buf), "Latitude\t%.4f\nLongitude\t%.4f\n", p.latitude_i * 1e-7, p.longitude_i * 1e-7);
        s += buf;
        snprintf(buf, sizeof(buf), "Altitude\t%ld %s\n", lroundf(p.altitude * (imperial ? 3.28084f : 1.0f)),
                 imperial ? "ft" : "m");
        s += buf;
        const uint32_t now = getValidTime(RTCQuality::RTCQualityDevice);
        if (now >= p.timestamp) {
            const uint32_t mins = (now - p.timestamp) / 60;
            if (mins < 1)
                s += "Last fix\tJust now\n";
            else {
                snprintf(buf, sizeof(buf), mins < 120 ? "Last fix\t%lu min ago\n" : "Last fix\t%lu h ago\n",
                         (unsigned long)(mins < 120 ? mins : mins / 60));
                s += buf;
            }
        }
    } else
        s += "Last fix\tNever\n";

    s += std::string("Sat time\t") + (gps->hasSatelliteTime() ? "Received\n" : "Not yet\n");
    s += std::string("GPS data\t") + (talking ? "Receiving\n" : "Quiet\n");
    return s;
#else
    return "No GPS in this build";
#endif
}

// A small low-poly satellite: a diamond body with two slatted wings
static void drawSatelliteIcon(GFX &gfx, int16_t cx, int16_t cy, int16_t r)
{
    const int16_t body[4][2] = {
        {cx, (int16_t)(cy - r / 3)}, {(int16_t)(cx + r / 3), cy}, {cx, (int16_t)(cy + r / 3)}, {(int16_t)(cx - r / 3), cy}};
    InkHUD::fillConvexPolygon(gfx, body, 4);
    for (int8_t side = -1; side <= 1; side += 2) {
        // Wing along the diagonal, from just off the body out to the tip
        const int16_t ax = cx + side * r / 3, ay = cy + side * r / 3, bx = cx + side * r, by = cy + side * r;
        const int16_t w = r / 5;
        gfx.drawLine(ax + w, ay - w, bx + w, by - w, InkHUD::BLACK);
        gfx.drawLine(ax - w, ay + w, bx - w, by + w, InkHUD::BLACK);
        gfx.drawLine(bx + w, by - w, bx - w, by + w, InkHUD::BLACK);
        for (uint8_t i = 1; i < 4; i++) {
            const int16_t sx = ax + (bx - ax) * i / 4, sy = ay + (by - ay) * i / 4;
            gfx.drawLine(sx + w, sy - w, sx - w, sy + w, InkHUD::BLACK);
        }
    }
    // Antenna, pointing at the ground station
    gfx.drawLine(cx + r / 3, cy - r / 3, cx + r / 2, cy - r / 2, InkHUD::BLACK);
    gfx.drawLine(cx + r / 2 - 2, cy - r / 2 - 2, cx + r / 2 + 2, cy - r / 2 + 2, InkHUD::BLACK);
}

void InkHUD::SatellitesApplet::onRender(bool full)
{
    drawn = statusText();

    setFont(fontSmall);
    drawHeader("Satellites");
    const int16_t lineH = fontSmall.lineHeight();
    const int16_t top = lineH + 6;

    // One-line message, nothing else to show
    const size_t firstBreak = drawn.find('\n');
    if (firstBreak == std::string::npos) {
        drawSatelliteIcon(*this, X(0.5), Y(0.45), 30);
        printAt(X(0.5), Y(0.75), drawn, CENTER, MIDDLE);
        return;
    }

    // Icon, big count, headline
    drawSatelliteIcon(*this, 24, top + 22, 20);
    setFont(fontLarge);
    printThick(68, top + 12, drawn.substr(0, firstBreak), 2, 1);
    setFont(fontSmall);
    printAt(88, top + 12, "in use", LEFT, MIDDLE);
    const size_t secondBreak = drawn.find('\n', firstBreak + 1);
    printAt(52, top + 34, drawn.substr(firstBreak + 1, secondBreak - firstBreak - 1), LEFT, MIDDLE);

    // Label and value rows
    int16_t y = top + 50;
    for (size_t start = secondBreak + 1; start < drawn.size();) {
        const size_t end = drawn.find('\n', start), tab = drawn.find('\t', start);
        printAt(0, y, drawn.substr(start, tab - start));
        printAt(70, y, drawn.substr(tab + 1, end - tab - 1));
        y += lineH + 3;
        start = end + 1;
    }

    // While there is no fix, a hint at the bottom
#if !MESHTASTIC_EXCLUDE_GPS && HAS_GPS
    if (!gps->hasLock() && !gps->p.timestamp) {
        const std::string tip = "Go outside under open sky. A first fix can take 15 minutes.";
        printWrapped(0, height() - getWrappedTextHeight(0, width(), tip), width(), tip);
    }
#endif
}

#endif
