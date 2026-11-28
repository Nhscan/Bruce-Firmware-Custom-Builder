// Custom RF remote builder.
//
// A remote is a folder under /BruceRF/Remotes/<name>/ containing remote.txt
// (button label -> .sub file) and the captured .sub files. Buttons can be
// learned live (press the fob) or picked from an existing .sub file. Running a
// remote simply transmits the selected button's .sub through the normal
// Sub-GHz replay path.
#include "rft.h"

#include "../protocols/rf_decoder.h"
#include "../rf_capture_tx.h"
#include "../rf_send.h"
#include "../rf_utils.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"

#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include <globals.h>

#include <stdio.h>
#include <string.h>

namespace {

constexpr const char *REMOTE_ROOT = "/BruceRF/Remotes";

struct RemoteButton {
    String label;
    String file;
};

struct RemoteDef {
    String name;
    std::vector<RemoteButton> buttons;
};

String clean_name(String s) {
    s.trim();
    s.replace(" ", "_");
    s.replace("/", "_");
    s.replace("\\", "_");
    s.replace("|", "_");
    if (!s.length()) s = "remote";
    return s;
}

String base_name(const String &path) {
    const int slash = path.lastIndexOf('/');
    return slash >= 0 ? path.substring(slash + 1) : path;
}

bool ensure_root(FS *fs) {
    if (!fs->exists("/BruceRF")) fs->mkdir("/BruceRF");
    if (!fs->exists(REMOTE_ROOT)) return fs->mkdir(REMOTE_ROOT);
    return true;
}

// Reads a small metadata file. Capped so a corrupt/oversized file on the SD
// card cannot exhaust the heap while the menu is being drawn.
constexpr size_t MAX_META_BYTES = 16384;

String read_text(FS *fs, const String &path) {
    File f = fs->open(path, FILE_READ);
    if (!f) return "";
    const size_t size = min((size_t)f.size(), MAX_META_BYTES);
    String s;
    s.reserve(size + 1);
    char buf[128];
    size_t left = size;
    while (left > 0) {
        const size_t want = min(left, sizeof(buf));
        const int got = f.read((uint8_t *)buf, want);
        if (got <= 0) break;
        s.concat(buf, got);
        left -= (size_t)got;
        delay(1);
    }
    f.close();
    return s;
}

bool write_text(FS *fs, const String &path, const String &text) {
    File f = fs->open(path, FILE_WRITE, true);
    if (!f) return false;
    f.write((const uint8_t *)text.c_str(), text.length());
    f.close();
    return true;
}

String field_value(const String &line) {
    const int c = line.indexOf(':');
    if (c < 0) return "";
    String v = line.substring(c + 1);
    v.trim();
    return v;
}

String remote_folder(const String &name) { return String(REMOTE_ROOT) + "/" + clean_name(name); }

bool remote_load(FS *fs, const String &folder, RemoteDef &def) {
    const String text = read_text(fs, folder + "/remote.txt");
    if (!text.length()) return false;
    constexpr size_t MAX_BUTTONS = 32;
    def = RemoteDef();
    int start = 0;
    while (start < (int)text.length()) {
        int end = text.indexOf('\n', start);
        if (end < 0) end = text.length();
        String line = text.substring(start, end);
        start = end + 1;
        if (line.endsWith("\r")) line.remove(line.length() - 1);
        if (line.startsWith("Name:") && !def.name.length()) def.name = field_value(line);
        else if (line.startsWith("Button:") && def.buttons.size() < MAX_BUTTONS) {
            String v = field_value(line);
            const int bar = v.indexOf('|');
            if (bar > 0) {
                RemoteButton b;
                b.label = v.substring(0, bar);
                b.file = v.substring(bar + 1);
                b.label.trim();
                b.file.trim();
                if (b.label.length() && b.file.length()) def.buttons.push_back(b);
            }
        }
    }
    return def.name.length() > 0;
}

bool remote_save(FS *fs, const String &folder, const RemoteDef &def) {
    if (!ensure_root(fs)) return false;
    if (!fs->exists(folder)) {
        if (!fs->mkdir(folder)) return false;
    }
    String out = "Filetype: Bruce RF Remote\nVersion: 1\nName: ";
    out += def.name;
    out += "\n";
    for (const auto &b : def.buttons) {
        out += "Button: ";
        out += b.label;
        out += "|";
        out += b.file;
        out += "\n";
    }
    return write_text(fs, folder + "/remote.txt", out);
}

String raw_sub_text(const std::vector<int> &raw, float freq) {
    String rawData;
    bool hasCrc = false;
    uint64_t crc = 0;
    std::vector<int> indexed;
    int bits = 0, te = 0;
    rf_build_raw(raw, rawData, hasCrc, crc, indexed, bits, te);

    String out = rf_subghz_header(freq);
    out += "Preset: Ook650Async\n";
    out += "Protocol: RAW\n";
    out += "RAW_Data: " + rawData;
    return out;
}

void apply_agc_local(int agc) {
    if (agc == 1) ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL2, 0xC7);
    else if (agc == 2) ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL2, 0xC3);
    else if (agc == 3) ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL2, 0x07);
}

bool learn_signal(std::vector<int> &raw) {
    RfRxSession rx;
    bruceConfigPins.rfFreq = rftSettings.freq;
    if (!rx.begin(false, 2048)) return false;
    ELECHOUSE_cc1101.setRxBW(rftSettings.bw);
    apply_agc_local(rftSettings.agc);

    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorder();
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setCursor(10, 26);
    tft.print("Learn button");
    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    tft.setCursor(10, 48);
    tft.print("Press the remote button...");
    tft.setCursor(10, 64);
    tft.print("ESC: cancel");

    bool got = false;
    uint32_t lastDraw = 0;
    while (!check(EscPress)) {
        if (millis() - lastDraw > 200) {
            int rssi = -127;
            if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) rssi = ELECHOUSE_cc1101.getRssi();
            tft.fillRect(10, 84, tftWidth - 20, 10, bruceConfig.bgColor);
            tft.setCursor(10, 84);
            tft.print("RSSI ");
            tft.print(rssi);
            tft.print(" dBm");
            lastDraw = millis();
        }
        std::vector<int> chunk;
        if (rx.poll(chunk) && chunk.size() > 20) {
            raw = chunk;
            got = true;
            break;
        }
        delay(2);
    }
    rx.end();
    deinitRfModule();
    return got;
}

void add_button(RemoteDef &def, const String &label, const String &file) {
    for (auto &b : def.buttons) {
        if (b.label == label) {
            b.file = file;
            return;
        }
    }
    RemoteButton b;
    b.label = label;
    b.file = file;
    def.buttons.push_back(b);
}

bool pick_sub_file(FS *fs, String path, String &out) {
    if (path.length() == 0) path = "/BruceRF";
    while (true) {
        File dir = fs->open(path);
        if (!dir) return false;

        struct Entry {
            String name;
            bool isDir;
        };
        std::vector<Entry> entries;
        if (path != "/") entries.push_back({"..", true});

        File e;
        while ((e = dir.openNextFile())) {
            String n = base_name(e.name());
            if (n.length() && n[0] != '.') {
                if (e.isDirectory()) entries.push_back({n, true});
                else if (n.endsWith(".sub")) entries.push_back({n, false});
            }
            e.close();
            delay(1);
            if (entries.size() >= 120) break; // keep the list readable
        }
        dir.close();

        if (entries.empty()) {
            displayInfo("No .sub files here", true);
            return false;
        }

        int sel = -1;
        bool selDir = false;
        options = {};
        for (size_t i = 0; i < entries.size(); i++) {
            options.emplace_back(entries[i].name, [&sel, &selDir, i, &entries]() {
                sel = (int)i;
                selDir = entries[i].isDir;
            });
        }
        options.emplace_back("Back", [&sel]() { sel = -1; });
        loopOptions(options, MENU_TYPE_SUBMENU, path.c_str());
        if (sel < 0) return false;
        if (selDir) {
            if (entries[sel].name == "..") {
                const int slash = path.lastIndexOf('/');
                path = slash <= 0 ? String("/") : path.substring(0, slash);
            } else {
                path = path + "/" + entries[sel].name;
            }
            continue;
        }
        out = path + "/" + entries[sel].name;
        return true;
    }
}

void remote_run(FS *fs, const String &folder) {
    RemoteDef def;
    if (!remote_load(fs, folder, def)) {
        displayError("Remote file missing", true);
        return;
    }
    if (def.buttons.empty()) {
        displayInfo("No buttons in this remote", true);
        return;
    }

    while (true) {
        int sel = -1;
        options = {};
        for (size_t i = 0; i < def.buttons.size(); i++) {
            options.emplace_back(def.buttons[i].label, [&sel, i]() { sel = (int)i; });
        }
        options.emplace_back("Back", [&sel]() { sel = -1; });
        loopOptions(options, MENU_TYPE_SUBMENU, def.name.c_str());
        if (sel < 0) return;

        const String path = folder + "/" + def.buttons[sel].file;
        RfCodes code;
        if (!readSubFile(fs, path, code)) {
            displayError("Cannot read button file", true);
            continue;
        }
        if (!txSubFile(code, false)) displayError("Send failed", true);
        else displaySuccess("Sent " + def.buttons[sel].label, true);
    }
}

void remote_delete(FS *fs, const String &folder) {
    int confirm = 0;
    options = {
        {"Delete this remote", [&]() { confirm = 1; }},
        {"Cancel", [&]() { confirm = 0; }},
    };
    loopOptions(options, MENU_TYPE_REGULAR, "Delete remote?");
    if (confirm != 1) return;

    File dir = fs->open(folder);
    if (dir) {
        std::vector<String> victims;
        File e;
        while ((e = dir.openNextFile())) {
            if (!e.isDirectory()) victims.push_back(folder + "/" + base_name(e.name()));
            e.close();
        }
        dir.close();
        for (auto &p : victims) fs->remove(p);
    }
    fs->rmdir(folder);
    displaySuccess("Remote deleted", true);
}

void remote_build(FS *fs) {
    String name = keyboard("", 20, "Remote name");
    if (!name.length()) return;
    const String folder = remote_folder(name);
    RemoteDef def;
    def.name = clean_name(name);
    if (!remote_load(fs, folder, def)) {
        def.name = clean_name(name);
        remote_save(fs, folder, def);
    }

    while (true) {
        int choice = 0;
        options = {
            {"Learn a button", [&]() { choice = 1; }},
            {"Add from .sub file", [&]() { choice = 2; }},
            {"Delete last button", [&]() { choice = 3; }},
            {"Save and run", [&]() { choice = 4; }},
            {"Back", [&]() { choice = 0; }},
        };
        loopOptions(options, MENU_TYPE_SUBMENU, ("Build: " + def.name).c_str());
        if (choice == 0) {
            remote_save(fs, folder, def);
            return;
        }

        if (choice == 1) {
            String label = keyboard("", 12, "Button label (Lock/Unlock/...)");
            if (!label.length()) continue;
            label.trim();
            std::vector<int> raw;
            if (!learn_signal(raw)) {
                displayWarning("No signal captured", true);
                continue;
            }
            const String file = clean_name(label) + ".sub";
            if (!write_text(fs, folder + "/" + file, raw_sub_text(raw, rftSettings.freq))) {
                displayError("Save failed", true);
                continue;
            }
            add_button(def, label, file);
            remote_save(fs, folder, def);
            displaySuccess("Button learned", true);
        } else if (choice == 2) {
            String label = keyboard("", 12, "Button label (Lock/Unlock/...)");
            if (!label.length()) continue;
            label.trim();
            String src;
            if (!pick_sub_file(fs, "/BruceRF", src)) continue;
            const String text = read_text(fs, src);
            if (!text.length()) {
                displayError("Empty file", true);
                continue;
            }
            const String file = clean_name(label) + ".sub";
            if (!write_text(fs, folder + "/" + file, text)) {
                displayError("Copy failed", true);
                continue;
            }
            add_button(def, label, file);
            remote_save(fs, folder, def);
            displaySuccess("Button added", true);
        } else if (choice == 3) {
            if (def.buttons.empty()) {
                displayInfo("No buttons", true);
                continue;
            }
            const String file = def.buttons.back().file;
            def.buttons.pop_back();
            const String path = folder + "/" + file;
            if (fs->exists(path)) fs->remove(path);
            remote_save(fs, folder, def);
            displaySuccess("Removed", true);
        } else if (choice == 4) {
            remote_save(fs, folder, def);
            remote_run(fs, folder);
        }
    }
}

} // namespace

void rf_remote_menu() {
    rft_settings_load();
    FS *fs = nullptr;
    if (!getFsStorage(fs) || fs == nullptr) {
        displayError("No storage", true);
        return;
    }
    ensure_root(fs);

    while (true) {
        struct RemoteEntry {
            String label;
            String folder;
        };
        std::vector<RemoteEntry> remotes;

        // Listing must never touch remote.txt: on a slow/corrupt card, reading a
        // file per folder could block for seconds and let the watchdog reset the
        // app. The folder name is the remote name, so it is enough for the list.
        const uint32_t scanStart = millis();
        File d = fs->open(REMOTE_ROOT);
        if (d) {
            File e;
            while ((e = d.openNextFile())) {
                if (e.isDirectory()) {
                    const String name = base_name(e.name());
                    if (name.length() && name[0] != '.') {
                        remotes.push_back({name, String(REMOTE_ROOT) + "/" + name});
                    }
                }
                e.close();
                delay(1); // keep the watchdog fed on slow/large SD cards
                if (remotes.size() >= 40) break;        // keep the menu responsive
                if (millis() - scanStart > 3000) break; // never hang on a bad card
            }
            d.close();
        }
        Serial.printf(
            "[Remotes] scan %u folders %lums heap=%u\n",
            (unsigned)remotes.size(),
            (unsigned long)(millis() - scanStart),
            (unsigned)ESP.getFreeHeap()
        );

        // Drop any key event left over from the press that opened this menu. A
        // slow scan otherwise lets a stale ESC reach loopOptions, which closes
        // the menu immediately and sends the user back to the main menu.
        delay(40);
        check(EscPress);
        check(SelPress);
        check(PrevPress);
        check(NextPress);
        check(UpPress);
        check(DownPress);

        int sel = -1;
        int action = 0;
        options = {};
        for (size_t i = 0; i < remotes.size(); i++) {
            options.emplace_back(remotes[i].label, [&sel, i]() { sel = (int)i; });
        }
        options.emplace_back("New remote", [&action]() { action = 1; });
        options.emplace_back("Back", [&action]() { action = 0; });
        loopOptions(options, MENU_TYPE_SUBMENU, "Custom Remotes");

        if (action == 1) {
            remote_build(fs);
            continue;
        }
        if (sel < 0) return;

        int pick = 0;
        options = {
            {"Run remote", [&]() { pick = 1; }},
            {"Delete remote", [&]() { pick = 2; }},
            {"Back", [&]() { pick = 0; }},
        };
        loopOptions(options, MENU_TYPE_REGULAR, remotes[sel].label.c_str());
        if (pick == 1) remote_run(fs, remotes[sel].folder);
        else if (pick == 2) remote_delete(fs, remotes[sel].folder);
    }
}
