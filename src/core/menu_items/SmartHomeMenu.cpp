#include "SmartHomeMenu.h"

#include "core/display.h"
#include "modules/smarthome/smarthome.h"

void SmartHomeMenu::optionsMenu() { smart_home_menu(); }

void SmartHomeMenu::drawIcon(float scale) {
    clearIconArea();
    const int s = (int)(scale * 26);
    const int cx = iconCenterX;
    const int cy = iconCenterY;

    // Roof
    tft.fillTriangle(cx - s, cy - 2, cx, cy - s, cx + s, cy - 2, bruceConfig.priColor);
    // Body
    tft.fillRect(cx - s + 4, cy - 2, 2 * s - 8, s - 4, bruceConfig.priColor);
    // Door
    tft.fillRect(cx - s / 5, cy + s / 4, s / 2, s / 2, bruceConfig.bgColor);
}
