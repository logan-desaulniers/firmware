#ifdef MESHTASTIC_INCLUDE_INKHUD

#include "./PictureApplet.h"

#include "./PictureImage.h"

using namespace NicheGraphics;

void InkHUD::PictureApplet::onRender(bool full)
{
    drawPicture(*this, 0, 0, width(), height());
}

void InkHUD::drawPicture(GFX &gfx, int16_t left, int16_t top, uint16_t regionW, uint16_t regionH)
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

    // XBM: rows padded to whole bytes, least significant bit is the leftmost
    // pixel, set bit is black
    for (uint32_t y = 0; y < drawH; y++) {
        const uint32_t srcY = y * picture_height / drawH;
        const uint8_t *row = picture_data + srcY * bytesPerRow;
        for (uint32_t x = 0; x < drawW; x++) {
            const uint32_t srcX = x * picture_width / drawW;
            if (row[srcX / 8] & (1 << (srcX % 8)))
                gfx.drawPixel(offsetX + x, offsetY + y, BLACK);
        }
    }
}

#endif
