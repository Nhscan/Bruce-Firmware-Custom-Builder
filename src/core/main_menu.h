#ifndef __MAIN_MENU_H__
#define __MAIN_MENU_H__

#include <MenuItemInterface.h>

#include "app_flags.h"
#if BRUCE_APP_BLE
#include "menu_items/BleMenu.h"
#endif
#if BRUCE_APP_CLOCK
#include "menu_items/ClockMenu.h"
#endif
#include "menu_items/ConfigMenu.h"
#include "menu_items/ConnectMenu.h"
#if BRUCE_APP_ETHERNET
#include "menu_items/EthernetMenu.h"
#endif
#if BRUCE_APP_FM
#include "menu_items/FMMenu.h"
#endif
#if BRUCE_APP_FILES
#include "menu_items/FileMenu.h"
#endif
#if BRUCE_APP_GPS
#include "menu_items/GpsMenu.h"
#endif
#if BRUCE_APP_IR
#include "menu_items/IRMenu.h"
#endif
#if BRUCE_APP_LORA
#include "menu_items/LoRaMenu.h"
#endif
#if BRUCE_APP_NRF24
#include "menu_items/NRF24.h"
#endif
#if BRUCE_APP_OTHERS
#include "menu_items/OthersMenu.h"
#endif
#if BRUCE_APP_RFID
#include "menu_items/RFIDMenu.h"
#endif
#if BRUCE_APP_RF
#include "menu_items/RFMenu.h"
#endif
#if BRUCE_APP_SCRIPTS
#include "menu_items/ScriptsMenu.h"
#endif
#if BRUCE_APP_SMART_HOME
#include "menu_items/SmartHomeMenu.h"
#endif
#if defined(DUAL_BOOT_LTE)
#include "menu_items/LteScannerMenu.h"
#endif
#if BRUCE_APP_WIFI
#include "menu_items/WifiMenu.h"
#endif
#if BRUCE_APP_WIRE_TOOLS
#include "menu_items/WireToolsMenu.h"
#endif
class MainMenu {
public:
#if BRUCE_APP_FILES
    FileMenu fileMenu;
#endif
#if BRUCE_APP_BLE
    BleMenu bleMenu;
#endif
#if BRUCE_APP_CLOCK
    ClockMenu clockMenu;
#endif
    ConnectMenu connectMenu;
    ConfigMenu configMenu;
#if BRUCE_APP_FM
    FMMenu fmMenu;
#endif
#if BRUCE_APP_GPS
    GpsMenu gpsMenu;
#endif
#if BRUCE_APP_IR
    IRMenu irMenu;
#endif
#if BRUCE_APP_NRF24
    NRF24Menu nrf24Menu;
#endif
#if BRUCE_APP_OTHERS
    OthersMenu othersMenu;
#endif
#if BRUCE_APP_RFID
    RFIDMenu rfidMenu;
#endif
#if BRUCE_APP_RF
    RFMenu rfMenu;
#endif
#if BRUCE_APP_SMART_HOME
    SmartHomeMenu smartHomeMenu;
#endif
#if defined(DUAL_BOOT_LTE)
    LteScannerMenu lteScannerMenu;
#endif
#if BRUCE_APP_SCRIPTS
    ScriptsMenu scriptsMenu;
#endif
#if BRUCE_APP_WIFI
    WifiMenu wifiMenu;
#endif
#if !defined(LITE_VERSION) && BRUCE_APP_LORA
    LoRaMenu loraMenu;
#endif
#if !defined(LITE_VERSION) && BRUCE_APP_ETHERNET
    EthernetMenu ethernetMenu;
#endif
#if !defined(LITE_VERSION) && BRUCE_APP_WIRE_TOOLS
    WireToolsMenu wireToolsMenu;
#endif

    MainMenu();
    ~MainMenu();

    void begin(void);
    std::vector<MenuItemInterface *> getItems(void) { return _menuItems; }
    void hideAppsMenu();

    // Grid layout rendering (bruceConfig.mainMenuStyle == MAIN_MENU_GRID)
    void drawGrid(int index);
    int gridIndexOf(MenuItemInterface *item);

    // Registered as gridPageTapHandler (see display.h) so loopOptions() can offer a page-up/down
    // tap zone without depending on this header. Returns true and writes newIndex when (x, y)
    // landed in the zone; currentIndex is used to keep roughly the same column on the new page.
    bool handleGridPageTap(int x, int y, int currentIndex, int &newIndex);

private:
    struct GridLayout {
        int x = 0;
        int y = 0;
        int cellW = 0;
        int cellH = 0;
        int cols = 1;
        int rows = 1;
        int visibleRows = 1;
        int iconBox = 0;
        int labelSize = 1;
    };

    void buildGridLayout(int itemCount);
    void drawGridCell(int index, bool selected);
    void drawGridScrollBar();

    int _currentIndex = 0;
    int _totalItems = 0;
    std::vector<MenuItemInterface *> _menuItems;

    GridLayout _grid;
    int _gridItemCount = 0;
    int _gridScroll = 0;
    int _gridLastIndex = -1;
    uint8_t _gridRotation = ROTATION;
    bool _gridRedrawAll = true;
};
extern MainMenu mainMenu;

#endif
