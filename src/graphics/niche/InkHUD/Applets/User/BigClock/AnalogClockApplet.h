#ifdef MESHTASTIC_INCLUDE_INKHUD

/*

Analog clock: a twelve-sided face with faceted hands, and the date in a window at 3 o'clock.
Redraws once a minute, on the minute, while shown.

*/

#pragma once

#include "configuration.h"

#include "concurrency/OSThread.h"
#include "graphics/niche/InkHUD/Applet.h"

namespace NicheGraphics::InkHUD
{

class AnalogClockApplet : public Applet, public concurrency::OSThread
{
  public:
    AnalogClockApplet();
    void onRender(bool full) override;
    void onForeground() override;

  protected:
    int32_t runOnce() override;
};

} // namespace NicheGraphics::InkHUD

#endif
