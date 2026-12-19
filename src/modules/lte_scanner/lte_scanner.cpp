// LTE Cell Scanner launcher (dual-boot companion).
//
// The receive-only LTE scanner is its own ESP-IDF firmware stored in the
// "ota_1" app slot (see custom_16Mb_dual.csv). This menu entry simply selects
// that slot and reboots; the scanner firmware clears the OTA selection on
// startup so the next reset returns to Bruce (ota_0).
#include "lte_scanner.h"

#include "core/display.h"
#include "core/utils.h"

#include <esp_ota_ops.h>
#include <esp_partition.h>

static const esp_partition_t *lte_scanner_slot() {
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
}

static bool lte_scanner_installed(const esp_partition_t *slot) {
    if (slot == nullptr) return false;
    uint8_t magic = 0;
    if (esp_partition_read(slot, 0, &magic, 1) != ESP_OK) return false;
    return magic == 0xE9; // ESP app image magic
}

void lte_scanner_menu() {
    const esp_partition_t *slot = lte_scanner_slot();
    if (!lte_scanner_installed(slot)) {
        displayError("LTE scanner is not installed in slot 2.", true);
        return;
    }

    int choice = 0;
    options = {
        {"Start LTE Cell Scanner", [&]() { choice = 1; }},
        {"Back",                   [&]() { choice = 0; }},
    };
    addOptionToMainMenu();
    loopOptions(options, MENU_TYPE_SUBMENU, "LTE Cell Scanner");

    if (choice != 1) return;

    esp_err_t err = esp_ota_set_boot_partition(slot);
    if (err != ESP_OK) {
        displayError("Could not switch boot slot.", true);
        return;
    }
    displayInfo("Rebooting into the LTE scanner...", false);
    delay(700);
    esp_restart();
}
