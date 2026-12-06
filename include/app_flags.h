#pragma once

// Optional native apps, selectable at build time by the custom builder.
// Defaults keep the full fork build unchanged.
#ifndef BRUCE_APP_WIFI
#define BRUCE_APP_WIFI 1
#endif
#ifndef BRUCE_APP_BLE
#define BRUCE_APP_BLE 1
#endif
#ifndef BRUCE_APP_RF
#define BRUCE_APP_RF 1
#endif
#ifndef BRUCE_APP_NRF24
#define BRUCE_APP_NRF24 1
#endif
#ifndef BRUCE_APP_LORA
#define BRUCE_APP_LORA 1
#endif
#ifndef BRUCE_APP_FM
#define BRUCE_APP_FM 1
#endif
#ifndef BRUCE_APP_IR
#define BRUCE_APP_IR 1
#endif
#ifndef BRUCE_APP_ETHERNET
#define BRUCE_APP_ETHERNET 1
#endif
#ifndef BRUCE_APP_GPS
#define BRUCE_APP_GPS 1
#endif
#ifndef BRUCE_APP_RFID
#define BRUCE_APP_RFID 1
#endif
#ifndef BRUCE_APP_FILES
#define BRUCE_APP_FILES 1
#endif
#ifndef BRUCE_APP_SCRIPTS
#define BRUCE_APP_SCRIPTS 1
#endif
#ifndef BRUCE_APP_CLOCK
#define BRUCE_APP_CLOCK 1
#endif
#ifndef BRUCE_APP_OTHERS
#define BRUCE_APP_OTHERS 1
#endif
#ifndef BRUCE_APP_WIRE_TOOLS
#define BRUCE_APP_WIRE_TOOLS 1
#endif

// Fork apps (depend on the stock menus above).
#ifndef BRUCE_APP_RF_TOOLS
#define BRUCE_APP_RF_TOOLS 1
#endif
#ifndef BRUCE_APP_IR_REMOTES
#define BRUCE_APP_IR_REMOTES 1
#endif
#ifndef BRUCE_APP_SMART_HOME
#define BRUCE_APP_SMART_HOME 1
#endif
