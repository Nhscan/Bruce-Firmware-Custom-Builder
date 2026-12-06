#ifndef __SMART_HOME_MENU_H__
#define __SMART_HOME_MENU_H__

#include "MenuItemInterface.h"

class SmartHomeMenu : public MenuItemInterface {
public:
    SmartHomeMenu() : MenuItemInterface("Smart Home") {}

    void optionsMenu(void);
    void drawIcon(float scale);
    bool hasTheme() { return false; }
    const String &themePath() override {
        static String empty;
        return empty;
    }
};

#endif
