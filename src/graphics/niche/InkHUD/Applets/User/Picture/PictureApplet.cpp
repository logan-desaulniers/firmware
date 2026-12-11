#ifdef MESHTASTIC_INCLUDE_INKHUD

#include "./PictureApplet.h"

#include "./PictureImage.h"

#include "RTC.h"
#include "graphics/niche/InkHUD/Applets/User/BigClock/BigClockApplet.h"
#include <math.h>

using namespace NicheGraphics;

static constexpr uint32_t SKY_INTERVAL_MS = 15 * 60 * 1000UL;

InkHUD::PictureApplet::PictureApplet() : concurrency::OSThread("PictureApplet")
{
    OSThread::setIntervalFromNow(SKY_INTERVAL_MS);
}

void InkHUD::PictureApplet::onRender(bool full)
{
    drawPicture(*this, 0, 0, width(), height(), pictureMinutesOfDay());
}

int32_t InkHUD::PictureApplet::runOnce()
{
    if (isForeground())
        requestUpdate();
    return SKY_INTERVAL_MS;
}

int16_t InkHUD::pictureMinutesOfDay()
{
    // 2024-01-01: anything earlier means the RTC was never set
    const uint32_t now = getValidTime(RTCQuality::RTCQualityDevice, true);
    if (now < 1704067200UL)
        return -1;
    return (now % 86400UL) / 60;
}

// Sky shapes, in the picture's own 200 x 200 coordinates
namespace
{

struct Sky {
    bool day;
    float cx, cy; // Sun or moon center
};

Sky skyAt(int16_t minutesOfDay)
{
    if (minutesOfDay < 0)
        return {false, 149, 47}; // Clock not set: the moon where the original picture had it

    // Sun 6:00-18:00, moon 18:00-6:00, each crossing left to right along an arc above the ridges
    const bool day = minutesOfDay >= 6 * 60 && minutesOfDay < 18 * 60;
    const int16_t sinceRise = (minutesOfDay - (day ? 6 * 60 : 18 * 60) + 24 * 60) % (24 * 60);
    const float t = sinceRise / (12.0f * 60.0f);
    return {day, 22 + 156 * t, 70 - 44 * sinf((float)M_PI * t)};
}

bool starAt(float x, float y)
{
    static const uint8_t stars[][2] = {{40, 30}, {70, 18}, {95, 45}, {25, 60}, {178, 22}, {120, 14}, {160, 70}};
    for (const auto &s : stars) {
        const float dx = fabsf(x - s[0]), dy = fabsf(y - s[1]);
        if ((dx < 0.6f && dy < 3.0f) || (dy < 0.6f && dx < 3.0f) || dx + dy < 1.6f)
            return true;
    }
    return false;
}

bool skyInk(const Sky &sky, float x, float y)
{
    const float dx = x - sky.cx, dy = y - sky.cy;
    const float d2 = dx * dx + dy * dy;

    if (sky.day) {
        if (d2 <= 12 * 12)
            return true;
        // Eight short rays
        const float d = sqrtf(d2);
        if (d >= 16 && d <= 22) {
            const float sector = atan2f(dy, dx) / ((float)M_PI / 4);
            const float off = fabsf(sector - roundf(sector)) * ((float)M_PI / 4) * d;
            return off < 1.4f;
        }
        return false;
    }

    // Crescent: a disc with an offset disc cut out
    const float cx = dx + 11, cy = dy + 7;
    if (d2 <= 21 * 21 && cx * cx + cy * cy > 20 * 20)
        return true;
    // No stars too near the moon
    return d2 > 28 * 28 && starAt(x, y);
}

// Small surprises that come and go with each 15-minute redraw: a sailboat and gulls by day,
// a shooting star by night, now and then a fish jumping in the lake. Coordinates are the picture's 200 x 200.
struct EggCanvas {
    GFX &gfx;
    int16_t left, top;
    uint32_t w, h;
    int16_t sx(float x) const { return left + (int16_t)lroundf(x * w / 200); }
    int16_t sy(float y) const { return top + (int16_t)lroundf(y * h / 200); }
    void line(float x0, float y0, float x1, float y1) const { gfx.drawLine(sx(x0), sy(y0), sx(x1), sy(y1), InkHUD::BLACK); }
    void clear(float x0, float y0, float x1, float y1) const
    {
        for (int16_t y = sy(y0); y <= sy(y1); y++)
            gfx.drawLine(sx(x0), y, sx(x1), y, InkHUD::WHITE);
    }
    void fill(const float (*pts)[2], uint8_t n) const
    {
        int16_t p[4][2];
        for (uint8_t i = 0; i < n; i++) {
            p[i][0] = sx(pts[i][0]);
            p[i][1] = sy(pts[i][1]);
        }
        InkHUD::fillConvexPolygon(gfx, p, n);
    }
};

void drawSailboat(const EggCanvas &c, float x)
{
    c.clear(x - 11, 170, x + 13, 191);
    const float hull[4][2] = {{x - 10, 185}, {x + 12, 185}, {x + 9, 189}, {x - 7, 189}};
    const float sail[3][2] = {{x + 1, 171}, {x + 1, 184}, {x + 10, 184}};
    c.fill(hull, 4);
    c.fill(sail, 3);
    c.line(x, 170, x, 185);
    c.line(x - 1, 174, x - 7, 184); // Jib, outlined
    c.line(x - 7, 184, x - 1, 184);
    c.line(x - 14, 192, x + 16, 192); // Its own ripple
}

void drawGull(const EggCanvas &c, float x, float y)
{
    for (uint8_t t = 0; t < 2; t++) {
        c.line(x - 6, y - 1 + t, x - 3, y - 3 + t);
        c.line(x - 3, y - 3 + t, x, y + t);
        c.line(x, y + t, x + 3, y - 3 + t);
        c.line(x + 3, y - 3 + t, x + 6, y - 1 + t);
    }
}

void drawFish(const EggCanvas &c, float x)
{
    // Mid-leap, with a dotted arc back to its splash
    c.clear(x - 28, 169, x + 10, 190);
    for (int16_t y = c.sy(170); y <= c.sy(178); y++)
        for (int16_t sx = c.sx(x - 7); sx <= c.sx(x + 7); sx++) {
            const float ex = ((sx - c.left) * 200.0f / c.w - x) / 7, ey = ((y - c.top) * 200.0f / c.h - 174) / 3.6f;
            if (ex * ex + ey * ey <= 1)
                c.gfx.drawPixel(sx, y, InkHUD::BLACK);
        }
    c.gfx.drawPixel(c.sx(x + 4), c.sy(173), InkHUD::WHITE); // Eye
    const float tail[3][2] = {{x - 5, 174}, {x - 11, 169}, {x - 11, 179}};
    c.fill(tail, 3);
    static const uint8_t trail[][2] = {{14, 177}, {17, 180}, {20, 183}, {22, 186}};
    for (const auto &t : trail)
        c.gfx.drawPixel(c.sx(x - t[0]), c.sy(t[1]), InkHUD::BLACK);
    c.line(x - 28, 189, x - 16, 189); // Splash
    c.line(x - 25, 187, x - 26, 185);
    c.line(x - 19, 187, x - 18, 185);
}

void drawShootingStar(const EggCanvas &c, float x, float y)
{
    c.line(x, y, x - 34, y - 13);
    c.line(x - 1, y - 1, x - 22, y - 9);
    c.line(x - 4, y, x + 4, y);
    c.line(x, y - 4, x, y + 4);
}

void drawEggs(const EggCanvas &c, const Sky &sky, int16_t minutesOfDay)
{
    // Which surprises show changes with each 15-minute slot, the same way every day
    const uint32_t slot = minutesOfDay / 15;
    const uint32_t h = (slot + 1) * 2654435761UL;
    const bool skyLeft = sky.cx > 100; // Keep sky surprises clear of the sun or moon
    const float skyX = skyLeft ? 30 + (h >> 8) % 40 : 120 + (h >> 8) % 50;

    const bool boat = sky.day && (h >> 28) % 4 != 0;
    const float boatX = 20 + (minutesOfDay - 6 * 60) * 150 / (12 * 60); // Drifts across the lake through the day
    if (boat)
        drawSailboat(c, boatX);
    if (sky.day && (h >> 24) % 2) {
        const float y = 28 + (h >> 16) % 40;
        drawGull(c, skyX, y);
        drawGull(c, skyX + 14, y + 8);
        if ((h >> 20) % 2)
            drawGull(c, skyX + 6, y + 18);
    }
    if (!sky.day && (h >> 24) % 3 == 0)
        drawShootingStar(c, skyX + 20, 36 + (h >> 16) % 30);
    if ((h >> 12) % 4 == 0) {
        float fishX = 40 + (h >> 4) % 140;
        if (boat && fishX > boatX - 24 && fishX < boatX + 44) // Not on top of the boat
            fishX = boatX < 100 ? boatX + 60 : boatX - 30;
        drawFish(c, fishX);
    }
}

} // namespace

void InkHUD::drawPicture(GFX &gfx, int16_t left, int16_t top, uint16_t regionW, uint16_t regionH, int16_t minutesOfDay)
{
    if (picture_width == 0 || picture_height == 0 || regionW == 0 || regionH == 0)
        return;

    // Largest size that fits the region, without changing aspect ratio
    uint32_t drawW = regionW;
    uint32_t drawH = (uint32_t)picture_height * regionW / picture_width;
    if (drawH > regionH) {
        drawH = regionH;
        drawW = (uint32_t)picture_width * regionH / picture_height;
    }

    const int16_t offsetX = left + (int16_t)((regionW - drawW) / 2);
    const int16_t offsetY = top + (int16_t)((regionH - drawH) / 2);
    const uint16_t bytesPerRow = (picture_width + 7) / 8;
    const Sky sky = skyAt(minutesOfDay);
    const float skyScaleX = 200.0f / picture_width, skyScaleY = 200.0f / picture_height;

    // XBM: rows padded to whole bytes, least significant bit is the leftmost pixel, set bit is black
    for (uint32_t y = 0; y < drawH; y++) {
        const uint32_t srcY = y * picture_height / drawH;
        const uint8_t *row = picture_data + srcY * bytesPerRow;
        for (uint32_t x = 0; x < drawW; x++) {
            const uint32_t srcX = x * picture_width / drawW;
            if ((row[srcX / 8] & (1 << (srcX % 8))) || skyInk(sky, srcX * skyScaleX, srcY * skyScaleY))
                gfx.drawPixel(offsetX + x, offsetY + y, BLACK);
        }
    }

    if (minutesOfDay >= 0)
        drawEggs({gfx, offsetX, offsetY, drawW, drawH}, sky, minutesOfDay);
}

#endif
