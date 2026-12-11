#ifdef MESHTASTIC_INCLUDE_INKHUD

#include "./BigClockApplet.h"

#include "RTC.h"

using namespace NicheGraphics;

static constexpr uint32_t EPOCH_2024 = 1704067200UL; // Anything earlier: the clock was never set

InkHUD::BigClockApplet::BigClockApplet() : concurrency::OSThread("BigClockApplet")
{
    OSThread::setIntervalFromNow(60 * 1000UL);
}

void InkHUD::BigClockApplet::onForeground()
{
    // Resync to the minute boundary whenever the clock comes into view
    OSThread::setIntervalFromNow(1000UL);
}

int32_t InkHUD::BigClockApplet::runOnce()
{
    if (isForeground())
        requestUpdate();

    const uint32_t now = getValidTime(RTCQuality::RTCQualityDevice, true);
    return (60 - (now % 60)) * 1000UL + 500;
}

void InkHUD::BigClockApplet::onRender(bool full)
{
    static const char *const DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

    const uint32_t now = getValidTime(RTCQuality::RTCQualityDevice, true);
    const bool valid = now >= EPOCH_2024;

    char hhmm[6] = "--:--";
    std::string dateLine = "Clock not set";
    const char *suffix = "";

    if (valid) {
        const uint32_t days = now / 86400UL;
        const uint32_t secs = now % 86400UL;
        uint32_t hour = secs / 3600;
        const uint32_t minute = (secs % 3600) / 60;

        if (config.display.use_12h_clock) {
            suffix = hour < 12 ? "AM" : "PM";
            hour = hour % 12 == 0 ? 12 : hour % 12;
            snprintf(hhmm, sizeof(hhmm), "%2u:%02u", (unsigned)hour, (unsigned)minute);
        } else
            snprintf(hhmm, sizeof(hhmm), "%02u:%02u", (unsigned)hour, (unsigned)minute);

        // Civil date from days since 1970-01-01 (Howard Hinnant's algorithm)
        const int32_t z = days + 719468;
        const int32_t era = z / 146097;
        const uint32_t doe = z - era * 146097;
        const uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
        const uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
        const uint32_t mp = (5 * doy + 2) / 153;
        const uint32_t day = doy - (153 * mp + 2) / 5 + 1;
        const uint32_t month = mp < 10 ? mp + 3 : mp - 9;

        dateLine = std::string(DAYS[(days + 4) % 7]) + " " + std::to_string(day) + " " + MONTHS[month - 1];
    }

    // Digits fill most of the tile; text sits underneath
    const uint16_t digitsH = height() * 55 / 100;
    const uint16_t digitsTop = height() * 12 / 100;
    drawBigDigits(*this, X(0.04), digitsTop, X(0.92), digitsH, hhmm);

    setFont(fontMedium);
    printAt(X(0.5), digitsTop + digitsH + Y(0.08), dateLine, CENTER, TOP);

    if (*suffix) {
        setFont(fontSmall);
        printAt(X(0.96), Y(0.02), suffix, RIGHT, TOP);
    }
}

namespace
{

// Fill a convex polygon by testing each pixel in its bounding box
void fillConvex(GFX &gfx, const int16_t (*pts)[2], uint8_t n)
{
    int16_t minX = pts[0][0], maxX = pts[0][0], minY = pts[0][1], maxY = pts[0][1];
    for (uint8_t i = 1; i < n; i++) {
        minX = min(minX, pts[i][0]);
        maxX = max(maxX, pts[i][0]);
        minY = min(minY, pts[i][1]);
        maxY = max(maxY, pts[i][1]);
    }
    for (int16_t y = minY; y <= maxY; y++) {
        for (int16_t x = minX; x <= maxX; x++) {
            bool pos = false, neg = false; // Inside: on the same side of every edge, either winding
            for (uint8_t i = 0; i < n; i++) {
                const int16_t *a = pts[i], *b = pts[(i + 1) % n];
                const int32_t cross = (int32_t)(b[0] - a[0]) * (y - a[1]) - (int32_t)(b[1] - a[1]) * (x - a[0]);
                pos |= cross > 0;
                neg |= cross < 0;
            }
            if (!(pos && neg))
                gfx.drawPixel(x, y, InkHUD::BLACK);
        }
    }
}

// One beveled segment: a hexagon, horizontal or vertical
void segment(GFX &gfx, int16_t x, int16_t y, int16_t length, int16_t thick, bool horizontal)
{
    const int16_t h = thick / 2;
    int16_t p[6][2];
    if (horizontal) {
        const int16_t pts[6][2] = {{x, y},
                                   {(int16_t)(x + h), (int16_t)(y - h)},
                                   {(int16_t)(x + length - h), (int16_t)(y - h)},
                                   {(int16_t)(x + length), y},
                                   {(int16_t)(x + length - h), (int16_t)(y + h)},
                                   {(int16_t)(x + h), (int16_t)(y + h)}};
        memcpy(p, pts, sizeof(p));
    } else {
        const int16_t pts[6][2] = {{x, y},
                                   {(int16_t)(x - h), (int16_t)(y + h)},
                                   {(int16_t)(x - h), (int16_t)(y + length - h)},
                                   {x, (int16_t)(y + length)},
                                   {(int16_t)(x + h), (int16_t)(y + length - h)},
                                   {(int16_t)(x + h), (int16_t)(y + h)}};
        memcpy(p, pts, sizeof(p));
    }
    fillConvex(gfx, p, 6);
}

} // namespace

void InkHUD::fillConvexPolygon(GFX &gfx, const int16_t (*pts)[2], uint8_t n)
{
    fillConvex(gfx, pts, n);
}

void InkHUD::drawBigDigits(GFX &gfx, int16_t left, int16_t top, uint16_t boxW, uint16_t boxH, const char *hhmm)
{
    // Segment bits: a(top) b(top right) c(bottom right) d(bottom) e(bottom left) f(top left) g(middle)
    static const uint8_t DIGITS[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

    // Four digits and a narrow colon slot
    const int16_t colonW = boxW / 10;
    const int16_t gap = boxW / 30;
    const int16_t digitW = (boxW - colonW - 4 * gap) / 4;
    const int16_t thick = max<int16_t>(3, digitW / 4);
    const int16_t half = boxH / 2;

    int16_t x = left;
    for (const char *c = hhmm; *c; c++) {
        if (*c == ':') {
            const int16_t cx = x + colonW / 2, r = max<int16_t>(2, thick / 2);
            for (int16_t dy = -r; dy <= r; dy++)
                for (int16_t dx = -r; dx <= r; dx++)
                    if (abs(dx) + abs(dy) <= r) { // Diamonds, to match the bevels
                        gfx.drawPixel(cx + dx, top + boxH * 3 / 10 + dy, BLACK);
                        gfx.drawPixel(cx + dx, top + boxH * 7 / 10 + dy, BLACK);
                    }
            x += colonW + gap;
            continue;
        }

        uint8_t bits = 0;
        if (*c >= '0' && *c <= '9')
            bits = DIGITS[*c - '0'];
        else if (*c == '-')
            bits = 0x40;

        const int16_t l = x + thick / 2, r = x + digitW - thick / 2, t = top + thick / 2, b = top + boxH - thick / 2;
        const int16_t m = top + half;
        const int16_t inset = 1; // Small gap where segments meet
        if (bits & 0x01)
            segment(gfx, l + inset, t, r - l - 2 * inset, thick, true);
        if (bits & 0x02)
            segment(gfx, r, t + inset, m - t - 2 * inset, thick, false);
        if (bits & 0x04)
            segment(gfx, r, m + inset, b - m - 2 * inset, thick, false);
        if (bits & 0x08)
            segment(gfx, l + inset, b, r - l - 2 * inset, thick, true);
        if (bits & 0x10)
            segment(gfx, l, m + inset, b - m - 2 * inset, thick, false);
        if (bits & 0x20)
            segment(gfx, l, t + inset, m - t - 2 * inset, thick, false);
        if (bits & 0x40)
            segment(gfx, l + inset, m, r - l - 2 * inset, thick, true);

        x += digitW + gap;
    }
}

#endif
