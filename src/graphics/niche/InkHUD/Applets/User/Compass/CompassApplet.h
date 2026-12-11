#ifdef MESHTASTIC_INCLUDE_INKHUD

/*

GPS compass: a north-up dial with a needle for the direction of travel (from GPS course, so only while moving),
and a hollow arrow toward the nearest favorite node with its name and distance.
The M1 has no magnetometer, so there is no heading while standing still.

*/

#pragma once

#include "configuration.h"

#include "concurrency/OSThread.h"
#include "graphics/niche/InkHUD/Applet.h"

namespace NicheGraphics::InkHUD
{

class CompassApplet : public Applet, public concurrency::OSThread
{
  public:
    CompassApplet();
    void onRender(bool full) override;
    void onForeground() override;

  protected:
    int32_t runOnce() override;

    int16_t drawnHeading = -2; // Last values drawn, to skip redraws that change nothing
    int16_t drawnBearing = -2;
    uint32_t drawnDistance = 0;
};

// A page of plain-language help for the compass
class CompassHelpApplet : public Applet
{
  public:
    void onRender(bool full) override;
};

// Dial, needle and target arrow, filling a square. Degrees clockwise from north; negative hides that pointer.
void drawCompassDial(GFX &gfx, int16_t cx, int16_t cy, int16_t radius, int16_t headingDeg, int16_t targetDeg);

} // namespace NicheGraphics::InkHUD

#endif
