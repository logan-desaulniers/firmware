#ifdef MESHTASTIC_INCLUDE_INKHUD

/*

Large clock: low-poly seven-segment digits with the date underneath.
Redraws once a minute, on the minute, while shown.

*/

#pragma once

#include "configuration.h"

#include "concurrency/OSThread.h"
#include "graphics/niche/InkHUD/Applet.h"

namespace NicheGraphics::InkHUD
{

class BigClockApplet : public Applet, public concurrency::OSThread
{
  public:
    BigClockApplet();
    void onRender(bool full) override;
    void onForeground() override;

  protected:
    int32_t runOnce() override;
};

// Draw "HH:MM" as seven-segment digits filling a box. Characters other than 0-9 and ':' draw blank,
// except '-', which draws the middle segment.
void drawBigDigits(GFX &gfx, int16_t left, int16_t top, uint16_t boxW, uint16_t boxH, const char *hhmm);

// Fill a convex polygon, given its corners in order (either winding)
void fillConvexPolygon(GFX &gfx, const int16_t (*pts)[2], uint8_t n);

} // namespace NicheGraphics::InkHUD

#endif
