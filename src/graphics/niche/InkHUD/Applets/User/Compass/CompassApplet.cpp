#ifdef MESHTASTIC_INCLUDE_INKHUD

#include "./CompassApplet.h"

#include "graphics/niche/InkHUD/Applets/User/BigClock/BigClockApplet.h"

#include "NodeDB.h"
#include "gps/GeoCoord.h"
#include <math.h>

using namespace NicheGraphics;

static constexpr uint32_t MIN_SPEED_KMH = 2; // Below this, GPS course is mostly noise

namespace
{

struct CompassState {
    bool haveFix = false;
    int16_t heading = -1; // Degrees, or -1 if not moving
    int16_t bearing = -1; // Degrees to the target, or -1 if no target
    uint32_t distanceM = 0;
    meshtastic_NodeInfoLite *target = nullptr;
};

CompassState readState()
{
    CompassState s;
    const meshtastic_NodeInfoLite *ourNode = nodeDB->getMeshNode(nodeDB->getNodeNum());
    s.haveFix = ourNode && nodeDB->hasValidPosition(ourNode);
    if (!s.haveFix)
        return s;

    if (localPosition.ground_speed >= MIN_SPEED_KMH && localPosition.ground_track > 0)
        s.heading = (localPosition.ground_track / 100000) % 360;

    meshtastic_PositionLite pos;
    if (!nodeDB->copyNodePosition(ourNode->num, pos))
        return s;
    const double lat = pos.latitude_i * 1e-7, lon = pos.longitude_i * 1e-7;
    float best = INFINITY;
    for (size_t i = 0; i < nodeDB->getNumMeshNodes(); i++) {
        meshtastic_NodeInfoLite *node = nodeDB->getMeshNodeByIndex(i);
        if (!node || node->num == nodeDB->getNodeNum() || !nodeInfoLiteIsFavorite(node) || !nodeDB->hasValidPosition(node))
            continue;
        meshtastic_PositionLite nPos;
        if (!nodeDB->copyNodePosition(node->num, nPos))
            continue;
        const double nLat = nPos.latitude_i * 1e-7, nLon = nPos.longitude_i * 1e-7;
        const float d = GeoCoord::latLongToMeter(lat, lon, nLat, nLon);
        if (d < best) {
            best = d;
            s.target = node;
            s.distanceM = d;
            s.bearing = ((int16_t)lroundf(GeoCoord::bearing(lat, lon, nLat, nLon) * 180 / (float)M_PI) + 360) % 360;
        }
    }
    return s;
}

std::string formatDistance(uint32_t meters)
{
    char buf[16];
    if (config.display.units == meshtastic_Config_DisplayConfig_DisplayUnits_IMPERIAL) {
        const float miles = meters / 1609.34f;
        if (miles < 0.1f)
            snprintf(buf, sizeof(buf), "%u ft", (unsigned)lroundf(meters * 3.28084f));
        else
            snprintf(buf, sizeof(buf), miles < 10 ? "%.1f mi" : "%.0f mi", miles);
    } else if (meters < 1000)
        snprintf(buf, sizeof(buf), "%u m", (unsigned)meters);
    else
        snprintf(buf, sizeof(buf), meters < 10000 ? "%.1f km" : "%.0f km", meters / 1000.0f);
    return buf;
}

const char *cardinal(int16_t deg)
{
    static const char *const NAMES[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return NAMES[((deg + 22) % 360) / 45];
}

void kite(GFX &gfx, float cx, float cy, float angle, float tip, float width, float tail)
{
    const float sx = sinf(angle), sy = -cosf(angle), px = -sy, py = sx;
    const int16_t pts[4][2] = {
        {(int16_t)lroundf(cx + sx * tip), (int16_t)lroundf(cy + sy * tip)},
        {(int16_t)lroundf(cx + px * width), (int16_t)lroundf(cy + py * width)},
        {(int16_t)lroundf(cx - sx * tail), (int16_t)lroundf(cy - sy * tail)},
        {(int16_t)lroundf(cx - px * width), (int16_t)lroundf(cy - py * width)},
    };
    InkHUD::fillConvexPolygon(gfx, pts, 4);
}

} // namespace

InkHUD::CompassApplet::CompassApplet() : concurrency::OSThread("CompassApplet")
{
    OSThread::setIntervalFromNow(10 * 1000UL);
}

void InkHUD::CompassApplet::onForeground()
{
    drawnHeading = drawnBearing = -2;
}

int32_t InkHUD::CompassApplet::runOnce()
{
    if (!isForeground())
        return 10 * 1000UL;

    // Redraw only for a visible change: 10 degrees, or 10% distance
    const CompassState s = readState();
    const bool headingMoved = (s.heading < 0) != (drawnHeading < 0) || abs(s.heading - drawnHeading) % 350 >= 10;
    const bool bearingMoved = (s.bearing < 0) != (drawnBearing < 0) || abs(s.bearing - drawnBearing) % 350 >= 10;
    const bool distanceMoved = s.distanceM > drawnDistance * 11 / 10 || s.distanceM < drawnDistance * 9 / 10;
    if (headingMoved || bearingMoved || (s.bearing >= 0 && distanceMoved))
        requestUpdate();

    return 10 * 1000UL;
}

void InkHUD::CompassApplet::onRender(bool full)
{
    const CompassState s = readState();
    drawnHeading = s.heading;
    drawnBearing = s.bearing;
    drawnDistance = s.distanceM;

    const int16_t lineH = fontSmall.lineHeight();
    const int16_t radius = min(width(), (uint16_t)(height() - 2 * lineH - 12)) / 2 - 2;
    const int16_t cx = X(0.5), cy = lineH + 6 + radius;

    drawCompassDial(*this, cx, cy, radius, s.heading, s.bearing);

    // Cardinal letters inside the dial
    setFont(fontSmall);
    const float lr = radius * 0.72f;
    printAt(cx, cy - lr, "N", CENTER, MIDDLE);
    printAt(cx + lr, cy, "E", CENTER, MIDDLE);
    printAt(cx, cy + lr, "S", CENTER, MIDDLE);
    printAt(cx - lr, cy, "W", CENTER, MIDDLE);

    // Top line: heading, or why there is none
    std::string top;
    if (!s.haveFix)
        top = "Waiting for GPS";
    else if (s.heading < 0)
        top = "Walk to show heading";
    else
        top = std::string("Heading ") + cardinal(s.heading) + " " + std::to_string(s.heading) + "\xB0";
    printAt(X(0.5), 0, parse(top), CENTER, TOP);

    // Bottom line: nearest favorite
    std::string bottom;
    if (s.target)
        bottom = parseShortName(s.target) + "  " + formatDistance(s.distanceM) + " " + cardinal(s.bearing);
    else if (s.haveFix)
        bottom = "Favorite a node to track it";
    printAt(X(0.5), height(), bottom, CENTER, BOTTOM);
}

void InkHUD::CompassHelpApplet::onRender(bool full)
{
    static const char *const PARAGRAPHS[] = {
        "The needle shows which way you are walking. North is always up.",
        "It comes from GPS, so it needs a fix and a walking pace. The M1 has no magnetic sensor, so the needle hides "
        "when you stand still.",
        "The hollow arrow points to your nearest favorite node, with its name and distance below. Favorite a node in the "
        "Meshtastic app to track it.",
        "Walk so the needle lines up with the arrow to head toward it.",
    };

    setFont(fontSmall);
    drawHeader("Compass: how it works");
    int16_t y = fontSmall.lineHeight() + 8;
    for (const char *p : PARAGRAPHS) {
        printWrapped(0, y, width(), p);
        y += getWrappedTextHeight(0, width(), p) + 4;
    }
}

void InkHUD::drawCompassDial(GFX &gfx, int16_t cx, int16_t cy, int16_t radius, int16_t headingDeg, int16_t targetDeg)
{
    const float step = (float)M_PI / 8;

    // Sixteen-sided ring, two pixels thick
    for (uint8_t i = 0; i < 16; i++) {
        const float a0 = i * step + step / 2, a1 = a0 + step;
        for (int16_t inset = 0; inset < 2; inset++)
            gfx.drawLine(lroundf(cx + (radius - inset) * sinf(a0)), lroundf(cy - (radius - inset) * cosf(a0)),
                         lroundf(cx + (radius - inset) * sinf(a1)), lroundf(cy - (radius - inset) * cosf(a1)), BLACK);
    }

    // Ticks every 22.5 degrees, a solid triangle at north
    for (uint8_t i = 0; i < 16; i++) {
        const float a = i * step, sx = sinf(a), sy = -cosf(a);
        const float inner = radius * (i % 4 == 0 ? 0.82f : 0.88f);
        if (i == 0) {
            const int16_t pts[3][2] = {
                {(int16_t)lroundf(cx), (int16_t)lroundf(cy - radius * 0.97f)},
                {(int16_t)lroundf(cx + radius * 0.07f), (int16_t)lroundf(cy - radius * 0.82f)},
                {(int16_t)lroundf(cx - radius * 0.07f), (int16_t)lroundf(cy - radius * 0.82f)},
            };
            fillConvexPolygon(gfx, pts, 3);
            continue;
        }
        gfx.drawLine(lroundf(cx + sx * inner), lroundf(cy + sy * inner), lroundf(cx + sx * radius * 0.95f),
                     lroundf(cy + sy * radius * 0.95f), BLACK);
    }

    // Target: a hollow arrowhead near the rim
    if (targetDeg >= 0) {
        const float a = targetDeg * (float)M_PI / 180, sx = sinf(a), sy = -cosf(a), px = -sy, py = sx;
        const float tip = radius * 0.78f, base = radius * 0.56f, w = radius * 0.13f;
        const int16_t t[2] = {(int16_t)lroundf(cx + sx * tip), (int16_t)lroundf(cy + sy * tip)};
        const int16_t l[2] = {(int16_t)lroundf(cx + sx * base + px * w), (int16_t)lroundf(cy + sy * base + py * w)};
        const int16_t r[2] = {(int16_t)lroundf(cx + sx * base - px * w), (int16_t)lroundf(cy + sy * base - py * w)};
        for (int16_t o = 0; o < 2; o++) { // Two pixels thick
            gfx.drawLine(t[0] + o, t[1], l[0] + o, l[1], BLACK);
            gfx.drawLine(t[0] + o, t[1], r[0] + o, r[1], BLACK);
            gfx.drawLine(l[0], l[1] + o, r[0], r[1] + o, BLACK);
        }
    }

    // Heading: a long faceted needle, black toward travel and outlined behind
    if (headingDeg >= 0) {
        const float a = headingDeg * (float)M_PI / 180;
        kite(gfx, cx, cy, a, radius * 0.62f, radius * 0.11f, 0);
        const float sx = sinf(a), sy = -cosf(a), px = -sy, py = sx, w = radius * 0.11f, tail = radius * 0.45f;
        gfx.drawLine(lroundf(cx + px * w), lroundf(cy + py * w), lroundf(cx - sx * tail), lroundf(cy - sy * tail), BLACK);
        gfx.drawLine(lroundf(cx - px * w), lroundf(cy - py * w), lroundf(cx - sx * tail), lroundf(cy - sy * tail), BLACK);
    }

    // Hub
    for (int16_t dy = -3; dy <= 3; dy++)
        for (int16_t dx = -3; dx <= 3; dx++)
            if (dx * dx + dy * dy <= 9)
                gfx.drawPixel(cx + dx, cy + dy, BLACK);
}

#endif
