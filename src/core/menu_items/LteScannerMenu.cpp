#include "LteScannerMenu.h"

#include "core/display.h"
#include "modules/lte_scanner/lte_scanner.h"

void LteScannerMenu::optionsMenu() { lte_scanner_menu(); }

void LteScannerMenu::drawIcon(float scale) {
    clearIconArea();
    const int s = (int)(scale * 22);
    const int cx = iconCenterX;
    const int cy = iconCenterY;
    // Signal-strength bars
    const int barW = s / 4;
    for (int i = 0; i < 4; i++) {
        const int h = (i + 1) * s / 2;
        const int x = cx - 2 * s + i * (barW + 3);
        tft.fillRect(x, cy + s - h, barW, h, bruceConfig.priColor);
    }
}
