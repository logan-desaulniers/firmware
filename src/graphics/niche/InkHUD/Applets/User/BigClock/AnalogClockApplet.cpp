#ifdef MESHTASTIC_INCLUDE_INKHUD

#include "./AnalogClockApplet.h"

#include "./BigClockApplet.h"

#include "RTC.h"
#include <math.h>

using namespace NicheGraphics;

static constexpr uint32_t EPOCH_2024 = 1704067200UL; // Anything earlier: the clock was never set

InkHUD::AnalogClockApplet::AnalogClockApplet() : concurrency::OSThread("AnalogClockApplet")
{
    OSThread::setIntervalFromNow(60 * 1000UL);
}

void InkHUD::AnalogClockApplet::onForeground()
{
    // Resync to the minute boundary whenever the clock comes into view
    OSThread::setIntervalFromNow(1000UL);
}

int32_t InkHUD::AnalogClockApplet::runOnce()
{
    if (isForeground())
        requestUpdate();

    const uint32_t now = getValidTime(RTCQuality::RTCQualityDevice, true);
    return (60 - (now % 60)) * 1000UL + 500;
}

namespace
{

// A tapered hand from the center out, as a four-sided kite. Angle in radians, clockwise from 12.
void hand(GFX &gfx, float cx, float cy, float angle, float length, float width, float tail)
{
    const float sx = sinf(angle), sy = -cosf(angle);                          // Unit vector along the hand
    const float px = -sy, py = sx;                                            // Perpendicular
    const float bx = cx + sx * length * 0.18f, by = cy + sy * length * 0.18f; // Widest point, near the center
    const int16_t pts[4][2] = {
        {(int16_t)lroundf(cx + sx * length), (int16_t)lroundf(cy + sy * length)},
        {(int16_t)lroundf(bx + px * width / 2), (int16_t)lroundf(by + py * width / 2)},
        {(int16_t)lroundf(cx - sx * tail), (int16_t)lroundf(cy - sy * tail)},
        {(int16_t)lroundf(bx - px * width / 2), (int16_t)lroundf(by - py * width / 2)},
    };
    InkHUD::fillConvexPolygon(gfx, pts, 4);
}

} // namespace

void InkHUD::AnalogClockApplet::onRender(bool full)
{
    const uint32_t now = getValidTime(RTCQuality::RTCQualityDevice, true);
    const bool valid = now >= EPOCH_2024;

    const float cx = width() / 2.0f, cy = height() / 2.0f;
    const float r = min(width(), height()) / 2.0f - 3;
    const float step = (float)M_PI / 6;

    // Twelve-sided face, drawn as an outline two pixels thick
    for (uint8_t i = 0; i < 12; i++) {
        const float a0 = i * step + step / 2, a1 = a0 + step;
        for (float inset = 0; inset < 2; inset++) {
            drawLine(lroundf(cx + (r - inset) * sinf(a0)), lroundf(cy - (r - inset) * cosf(a0)),
                     lroundf(cx + (r - inset) * sinf(a1)), lroundf(cy - (r - inset) * cosf(a1)), BLACK);
        }
    }

    // Hour marks: long triangles at 12, 3, 6 and 9, short bars elsewhere
    for (uint8_t i = 0; i < 12; i++) {
        const float a = i * step, sx = sinf(a), sy = -cosf(a);
        const bool major = i % 3 == 0;
        const float outer = r * 0.9f, inner = r * (major ? 0.7f : 0.8f), w = major ? r * 0.06f : r * 0.025f;
        const int16_t pts[3][2] = {
            {(int16_t)lroundf(cx + sx * inner), (int16_t)lroundf(cy + sy * inner)},
            {(int16_t)lroundf(cx + sx * outer + sy * w), (int16_t)lroundf(cy + sy * outer - sx * w)},
            {(int16_t)lroundf(cx + sx * outer - sy * w), (int16_t)lroundf(cy + sy * outer + sx * w)},
        };
        fillConvexPolygon(*this, pts, 3);
    }

    if (!valid) {
        setFont(fontSmall);
        printAt(cx, cy + r * 0.35f, "Clock not set", CENTER, MIDDLE);
        return;
    }

    const uint32_t secs = now % 86400UL;
    const float minutes = (secs % 3600) / 60.0f;
    const float hours = (secs / 3600) % 12 + minutes / 60;

    // Day of month in a window at 3 o'clock
    {
        const int32_t z = now / 86400UL + 719468;
        const int32_t era = z / 146097;
        const uint32_t doe = z - era * 146097;
        const uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        const uint32_t mp = (5 * doy + 2) / 153;
        const uint32_t day = doy - (153 * mp + 2) / 5 + 1;

        setFont(fontSmall);
        const std::string dayText = std::to_string(day);
        const int16_t boxW = getTextWidth(dayText) + 6, boxH = getFont().lineHeight() + 4;
        const int16_t boxX = cx + r * 0.52f - boxW / 2, boxY = cy - boxH / 2;
        drawRect(boxX, boxY, boxW, boxH, BLACK);
        printAt(boxX + boxW / 2, cy, dayText, CENTER, MIDDLE);
    }

    hand(*this, cx, cy, hours * step, r * 0.52f, r * 0.13f, r * 0.08f);
    hand(*this, cx, cy, minutes * (float)M_PI / 30, r * 0.82f, r * 0.09f, r * 0.1f);

    // Hub, white ring around a black center
    for (int16_t dy = -4; dy <= 4; dy++)
        for (int16_t dx = -4; dx <= 4; dx++) {
            const int16_t d2 = dx * dx + dy * dy;
            if (d2 <= 16)
                drawPixel(cx + dx, cy + dy, d2 <= 6 ? BLACK : WHITE);
        }
}

#endif
