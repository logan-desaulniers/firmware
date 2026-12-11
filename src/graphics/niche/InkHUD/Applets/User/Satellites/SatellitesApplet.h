#ifdef MESHTASTIC_INCLUDE_INKHUD

/*

GPS status page: satellites in use, fix, accuracy, position, time since the last fix,
and whether the GPS chip is sending data, with a tip while there is no fix.

*/

#pragma once

#include "configuration.h"

#include "concurrency/OSThread.h"
#include "graphics/niche/InkHUD/Applet.h"

namespace NicheGraphics::InkHUD
{

class SatellitesApplet : public Applet, public concurrency::OSThread
{
  public:
    SatellitesApplet();
    void onRender(bool full) override;
    void onForeground() override;

  protected:
    int32_t runOnce() override;
    std::string statusText(); // Every line shown, "label\tvalue" per line; a change means a redraw

    uint32_t lastBytes = 0;
    bool talking = false;
    std::string drawn;
};

} // namespace NicheGraphics::InkHUD

#endif
