#ifndef __LTE_SCANNER_MENU_H__
#define __LTE_SCANNER_MENU_H__

#include "MenuItemInterface.h"

class LteScannerMenu : public MenuItemInterface {
public:
    LteScannerMenu() : MenuItemInterface("LTE Scanner") {}

    void optionsMenu(void);
    void drawIcon(float scale);
    bool hasTheme() { return false; }
    const String &themePath() override {
        static String empty;
        return empty;
    }
};

#endif
