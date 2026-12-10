#ifdef MESHTASTIC_INCLUDE_INKHUD

#include "./PictureApplet.h"

#include "./PictureImage.h"

#include "RTC.h"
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
}

#endif
