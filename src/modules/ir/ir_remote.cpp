// IR Remotes: a programmable on-screen remote with premade TV/projector
// layouts and .ir files loaded from the SD card.
#include "ir_remote.h"

#include "custom_ir.h"
#include "ir_remote_data.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/utils.h"

#include <globals.h>

#include <stdio.h>
#include <string.h>
#include <vector>

namespace {

struct RtButton {
    uint8_t slot;
    String protocol;
    String address;
    String command;
};

struct Alias {
    uint8_t slot;
    const char *name;
};

const Alias kAliases[] = {
    {IRSLOT_POWER, "power"},        {IRSLOT_POWER, "pow"},        {IRSLOT_POWER, "standby"},
    {IRSLOT_POWER_ON, "power on"},  {IRSLOT_POWER_ON, "poweron"}, {IRSLOT_POWER_ON, "on"},
    {IRSLOT_POWER_OFF, "power off"}, {IRSLOT_POWER_OFF, "poweroff"}, {IRSLOT_POWER_OFF, "off"},
    {IRSLOT_UP, "up"},              {IRSLOT_DOWN, "down"},
    {IRSLOT_LEFT, "left"},          {IRSLOT_RIGHT, "right"},
    {IRSLOT_OK, "ok"},              {IRSLOT_OK, "okay"},          {IRSLOT_OK, "select"},
    {IRSLOT_OK, "enter"},           {IRSLOT_OK, "ok/enter"},
    {IRSLOT_BACK, "back"},          {IRSLOT_BACK, "return"},      {IRSLOT_BACK, "exit"},
    {IRSLOT_BACK, "prev"},          {IRSLOT_BACK, "previous"},
    {IRSLOT_HOME, "home"},          {IRSLOT_HOME, "smarthub"},
    {IRSLOT_HOME, "smart hub"},     {IRSLOT_HOME, "smart"},
    {IRSLOT_MENU, "menu"},          {IRSLOT_MENU, "settings"},
    {IRSLOT_MENU, "setup"},         {IRSLOT_MENU, "tools"},
    {IRSLOT_INPUT, "input"},        {IRSLOT_INPUT, "source"},
    {IRSLOT_INPUT, "hdmi"},         {IRSLOT_INPUT, "av"},
    {IRSLOT_INPUT, "tv/radio"},     {IRSLOT_INPUT, "tv radio"},
    {IRSLOT_VOL_UP, "vol up"},      {IRSLOT_VOL_UP, "vol+"},
    {IRSLOT_VOL_UP, "volume up"},   {IRSLOT_VOL_UP, "volup"},
    {IRSLOT_VOL_UP, "volume_up"},   {IRSLOT_VOL_DN, "vol dn"},
    {IRSLOT_VOL_DN, "vol-"},        {IRSLOT_VOL_DN, "volume down"},
    {IRSLOT_VOL_DN, "voldown"},     {IRSLOT_VOL_DN, "volume_down"},
    {IRSLOT_VOL_DN, "vol down"},    {IRSLOT_MUTE, "mute"},
    {IRSLOT_CH_NEXT, "ch next"},    {IRSLOT_CH_NEXT, "ch+"},
    {IRSLOT_CH_NEXT, "channel up"}, {IRSLOT_CH_NEXT, "chup"},
    {IRSLOT_CH_NEXT, "program up"}, {IRSLOT_CH_NEXT, "prog up"},
    {IRSLOT_CH_PREV, "ch prev"},    {IRSLOT_CH_PREV, "ch-"},
    {IRSLOT_CH_PREV, "channel down"}, {IRSLOT_CH_PREV, "chdown"},
    {IRSLOT_CH_PREV, "program down"}, {IRSLOT_CH_PREV, "prog down"},
};

String normalise(const String &in) {
    String s = in;
    s.toLowerCase();
    s.replace("_", " ");
    s.trim();
    return s;
}

uint8_t slot_from_name(const String &name) {
    const String n = normalise(name);
    for (const auto &a : kAliases) {
        if (n == a.name) return a.slot;
    }
    return IRSLOT_COUNT;
}

bool protocol_supported(const String &p) {
    return p.equalsIgnoreCase("NEC") || p.equalsIgnoreCase("NECext") ||
           p.equalsIgnoreCase("RC5") || p.equalsIgnoreCase("RC5X") ||
           p.equalsIgnoreCase("RC6") || p.equalsIgnoreCase("Samsung32") ||
           p.equalsIgnoreCase("SIRC") || p.equalsIgnoreCase("SIRC15") ||
           p.equalsIgnoreCase("SIRC20") || p.equalsIgnoreCase("Kaseikyo");
}

bool has_slot(const std::vector<RtButton> &buttons, uint8_t slot) {
    for (const auto &b : buttons)
        if (b.slot == slot) return true;
    return false;
}

String base_name(const String &path) {
    const int slash = path.lastIndexOf('/');
    return slash >= 0 ? path.substring(slash + 1) : path;
}

// ---------------------------------------------------------------------------
// Remote data
// ---------------------------------------------------------------------------

void load_embedded(const IrRemoteDef &def, std::vector<RtButton> &out) {
    out.clear();
    out.reserve(def.count);
    for (uint8_t i = 0; i < def.count; i++) {
        const IrRemoteButton &b = def.buttons[i];
        RtButton r;
        r.slot = b.slot;
        r.protocol = b.protocol;
        char buf[9];
        snprintf(buf, sizeof(buf), "%08X", (unsigned)b.address);
        r.address = buf;
        snprintf(buf, sizeof(buf), "%08X", (unsigned)b.command);
        r.command = buf;
        out.push_back(r);
    }
}

bool read_ir_file(FS *fs, const String &path, std::vector<RtButton> &out) {
    File f = fs->open(path, FILE_READ);
    if (!f) return false;
    out.clear();

    String name, type, protocol, address, command;
    auto commit = [&]() {
        if (type.equalsIgnoreCase("parsed")) {
            const uint8_t slot = slot_from_name(name);
            const String addr = address;
            const String cmd = command;
            if (slot < IRSLOT_COUNT && protocol_supported(protocol) && addr.length() && cmd.length() &&
                !has_slot(out, slot) && out.size() < 32) {
                RtButton b;
                b.slot = slot;
                b.protocol = protocol;
                b.address = addr;
                b.command = cmd;
                out.push_back(b);
            }
        }
        name = "";
        type = "";
        protocol = "";
        address = "";
        command = "";
    };

    while (f.available()) {
        String line = f.readStringUntil('\n');
        if (line.endsWith("\r")) line.remove(line.length() - 1);
        if (line.startsWith("#")) {
            commit();
            continue;
        }
        const int c = line.indexOf(':');
        if (c < 0) continue;
        String k = line.substring(0, c);
        String v = line.substring(c + 1);
        k.trim();
        v.trim();
        if (k == "name") name = v;
        else if (k == "type") type = v;
        else if (k == "protocol") protocol = v;
        else if (k == "address") address = v;
        else if (k == "command") command = v;
    }
    commit();
    f.close();
    return !out.empty();
}

bool slot_is_power(uint8_t slot) {
    return slot == IRSLOT_POWER || slot == IRSLOT_POWER_ON || slot == IRSLOT_POWER_OFF;
}

void send_button(const RtButton &b) {
    IRCode code;
    code.type = "parsed";
    code.protocol = b.protocol;
    code.address = b.address;
    code.command = b.command;
    sendIRCommand(&code, true);
}

// Protocol repeat burst (no data): keeps a held key alive without being a new
// keypress. Used for Power so the LED streams but the TV does not toggle twice.
void send_repeat_only(const RtButton &b) {
    uint16_t raw[4];
    size_t n = 0;
    if (b.protocol.equalsIgnoreCase("Samsung32")) {
        raw[0] = 4500;
        raw[1] = 4500;
        n = 2;
    } else if (b.protocol.equalsIgnoreCase("NEC") || b.protocol.equalsIgnoreCase("NECext")) {
        raw[0] = 9000;
        raw[1] = 2250;
        raw[2] = 560;
        n = 3;
    } else {
        send_button(b);
        return;
    }
    IRsend irsend(bruceConfigPins.irTx);
    irsend.begin();
    irsend.sendRaw(raw, n, 38);
}

// One physical press. Non-power keys get a small burst so a marginal IR link
// still lands; power gets one frame plus repeat bursts so it cannot toggle twice.
void send_press(const RtButton &b) {
    if (slot_is_power(b.slot)) {
        send_button(b);
        delay(20);
        send_repeat_only(b);
        delay(110);
        send_repeat_only(b);
    } else {
        send_button(b);
        delay(100);
        send_button(b);
        delay(100);
        send_button(b);
    }
}

// ---------------------------------------------------------------------------
// Remote UI
// ---------------------------------------------------------------------------

struct Cell {
    int16_t x, y, w, h;
    uint8_t slot;
    uint8_t arrow; // 0 up, 1 down, 2 left, 3 right, 0xFF = text
};

Cell make_cells[17];

void draw_arrow(int cx, int cy, uint8_t dir, int s, uint16_t color) {
    switch (dir) {
        case 0: tft.fillTriangle(cx, cy - s, cx - s, cy + s / 2, cx + s, cy + s / 2, color); break;
        case 1: tft.fillTriangle(cx, cy + s, cx - s, cy - s / 2, cx + s, cy - s / 2, color); break;
        case 2: tft.fillTriangle(cx - s, cy, cx + s / 2, cy - s, cx + s / 2, cy + s, color); break;
        default: tft.fillTriangle(cx + s, cy, cx - s / 2, cy - s, cx - s / 2, cy + s, color); break;
    }
}

const char *slot_label(uint8_t slot) {
    switch (slot) {
        case IRSLOT_POWER: return "POWER";
        case IRSLOT_POWER_ON: return "ON";
        case IRSLOT_POWER_OFF: return "OFF";
        case IRSLOT_OK: return "OK";
        case IRSLOT_BACK: return "BACK";
        case IRSLOT_HOME: return "HOME";
        case IRSLOT_MENU: return "MENU";
        case IRSLOT_INPUT: return "INPUT";
        case IRSLOT_VOL_UP: return "VOL +";
        case IRSLOT_VOL_DN: return "VOL -";
        case IRSLOT_MUTE: return "MUTE";
        case IRSLOT_CH_NEXT: return "CH +";
        case IRSLOT_CH_PREV: return "CH -";
        default: return "";
    }
}

void draw_remote(const String &title, const std::vector<RtButton> &buttons, int selected) {
    const uint16_t bg = bruceConfig.bgColor;
    const uint16_t pri = bruceConfig.priColor;
    tft.fillScreen(bg);
    drawMainBorder();

    tft.setTextSize(1);
    tft.setTextColor(pri, bg);
    tft.setTextDatum(TL_DATUM);
    tft.setCursor(8, 22);
    tft.print(title);

    // Remote body
    tft.fillRoundRect(4, 32, tftWidth - 8, 120, 8, getColorVariation(bg, 6));

    for (int i = 0; i < 17; i++) {
        const Cell &c = make_cells[i];
        const bool enabled = has_slot(buttons, c.slot) && c.slot < IRSLOT_COUNT;
        const bool sel = (i == selected) && enabled;
        const uint16_t fill = sel ? pri : (enabled ? bg : getColorVariation(bg, 10));
        const uint16_t outline =
            sel ? TFT_WHITE : (enabled ? getColorVariation(pri) : TFT_DARKGREY);
        tft.fillRoundRect(c.x, c.y, c.w, c.h, 4, fill);
        tft.drawRoundRect(c.x, c.y, c.w, c.h, 4, outline);

        const uint16_t fg = sel ? bg : (enabled ? pri : TFT_DARKGREY);
        if (c.arrow != 0xFF) {
            draw_arrow(c.x + c.w / 2, c.y + c.h / 2, c.arrow, 6, fg);
        } else {
            tft.setTextDatum(MC_DATUM);
            tft.setTextColor(fg, fill);
            tft.drawString(slot_label(c.slot), c.x + c.w / 2, c.y + c.h / 2);
            tft.setTextDatum(TL_DATUM);
        }
    }

    tft.setTextColor(getColorVariation(pri), bg);
    tft.setCursor(8, tftHeight - 14);
    tft.print("SEL send    ESC back");
}

void setup_cells(const std::vector<RtButton> &buttons) {
    // Base layout: 17 cells, one per slot. Power uses a toggle when present,
    // otherwise the discrete off/on code.
    const Cell base[17] = {
        {40, 48, 32, 24, IRSLOT_UP, 0},
        {8, 76, 32, 24, IRSLOT_LEFT, 2},
        {40, 76, 32, 24, IRSLOT_OK, 0xFF},
        {72, 76, 32, 24, IRSLOT_RIGHT, 3},
        {40, 104, 32, 24, IRSLOT_DOWN, 1},
        {8, 132, 32, 20, IRSLOT_BACK, 0xFF},
        {40, 132, 32, 20, IRSLOT_HOME, 0xFF},
        {72, 132, 32, 20, IRSLOT_MENU, 0xFF},
        {116, 40, 80, 26, IRSLOT_POWER, 0xFF},
        {200, 40, 52, 26, IRSLOT_INPUT, 0xFF},
        {256, 40, 52, 26, IRSLOT_MUTE, 0xFF},
        {116, 72, 92, 22, IRSLOT_VOL_UP, 0xFF},
        {116, 98, 92, 22, IRSLOT_VOL_DN, 0xFF},
        {212, 72, 92, 22, IRSLOT_CH_NEXT, 0xFF},
        {212, 98, 92, 22, IRSLOT_CH_PREV, 0xFF},
        {116, 124, 92, 22, IRSLOT_POWER_ON, 0xFF},
        {212, 124, 92, 22, IRSLOT_POWER_OFF, 0xFF},
    };
    memcpy(make_cells, base, sizeof(base));

    // Resolve the main power cell.
    uint8_t powerSlot = IRSLOT_COUNT;
    if (has_slot(buttons, IRSLOT_POWER)) powerSlot = IRSLOT_POWER;
    else if (has_slot(buttons, IRSLOT_POWER_OFF)) powerSlot = IRSLOT_POWER_OFF;
    else if (has_slot(buttons, IRSLOT_POWER_ON)) powerSlot = IRSLOT_POWER_ON;
    make_cells[8].slot = powerSlot;

    // Hide the discrete on/off cell that the main power button already uses.
    for (int i = 15; i <= 16; i++) {
        if (make_cells[i].slot == powerSlot) make_cells[i].slot = IRSLOT_COUNT;
    }
}

bool slot_repeats(uint8_t slot) {
    (void)slot;
    return true; // every key repeats while held, like a real remote
}

// True while the encoder push button is physically held. Only the T-Embed
// exposes that pin directly; other boards stay one-shot.
bool sel_held() {
#if defined(T_EMBED_1101)
    return digitalRead(0) == LOW;
#else
    return false;
#endif
}

void run_remote(const String &name, std::vector<RtButton> &buttons) {
    if (buttons.empty()) {
        displayError("No usable IR buttons", true);
        return;
    }
    setup_cells(buttons);

    auto enabled = [&](int i) {
        return make_cells[i].slot < IRSLOT_COUNT && has_slot(buttons, make_cells[i].slot);
    };
    // Start on the power button when the remote has one.
    int selected = enabled(8) ? 8 : 0;
    while (selected < 17 && !enabled(selected)) selected++;
    if (selected >= 17) {
        displayError("No usable IR buttons", true);
        return;
    }

    bool redraw = true;
    while (true) {
        if (redraw) {
            draw_remote(name, buttons, selected);
            redraw = false;
        }
        if (check(EscPress)) return;

        bool moved = false;
        if (check(NextPress)) {
            for (int n = 1; n <= 17; n++) {
                int i = (selected + n) % 17;
                if (enabled(i)) { selected = i; moved = true; break; }
            }
        } else if (check(PrevPress)) {
            for (int n = 1; n <= 17; n++) {
                int i = (selected - n + 34) % 17;
                if (enabled(i)) { selected = i; moved = true; break; }
            }
        }
        if (moved) redraw = true;

        if (check(SelPress)) {
            const Cell &c = make_cells[selected];
            const RtButton *btn = nullptr;
            for (const auto &b : buttons) {
                if (b.slot == c.slot) {
                    btn = &b;
                    break;
                }
            }
            if (btn) {
                tft.fillRoundRect(c.x, c.y, c.w, c.h, 4, TFT_GREEN);
                delay(40);
                send_press(*btn);

                // Hold-to-repeat: stream frames at the protocol interval while
                // the button is down, like a real remote.
                if (slot_repeats(btn->slot) && sel_held()) {
                    uint32_t next = millis() + 110;
                    while (sel_held() && !check(EscPress)) {
                        if (millis() >= next) {
                            if (slot_is_power(btn->slot)) send_repeat_only(*btn);
                            else send_button(*btn);
                            next = millis() + 110;
                        }
                        delay(5);
                    }
                }
                // The input task re-asserts SelPress while the button is held.
                // Drain it so a single physical press sends exactly one frame
                // (critical for the Power toggle).
                while (sel_held()) {
                    check(SelPress);
                    if (check(EscPress)) return;
                    delay(5);
                }
                check(SelPress);
                redraw = true;
            }
        }
        delay(10);
    }
}

// ---------------------------------------------------------------------------
// Menus
// ---------------------------------------------------------------------------

void list_embedded(const char *category) {
    while (true) {
        std::vector<const IrRemoteDef *> list;
        int picked = -1;
        options = {};
        for (uint8_t i = 0; i < ir_remotes_count; i++) {
            if (!ir_remotes[i].category || strcmp(ir_remotes[i].category, category) != 0) continue;
            list.push_back(&ir_remotes[i]);
            const int idx = (int)list.size() - 1;
            options.emplace_back(ir_remotes[i].name, [&picked, idx]() { picked = idx; });
        }
        options.emplace_back("Back", [&picked]() { picked = -1; });
        loopOptions(options, MENU_TYPE_SUBMENU, category);
        if (picked < 0) return;

        std::vector<RtButton> buttons;
        load_embedded(*list[picked], buttons);
        run_remote(list[picked]->name, buttons);
    }
}

bool pick_ir_file(FS *fs, String path, String &out) {
    if (path.length() == 0) path = "/";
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
                else if (n.endsWith(".ir") || n.endsWith(".IR")) entries.push_back({n, false});
            }
            e.close();
            delay(1);
            if (entries.size() >= 80) break;
        }
        dir.close();

        if (entries.empty()) {
            displayInfo("No .ir files here", true);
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

} // namespace

void ir_remote_menu() {
    FS *fs = nullptr;
    if (!getFsStorage(fs) || fs == nullptr) {
        displayError("No storage", true);
        return;
    }

    while (true) {
        int choice = 0;
        options = {
            {"TVs", [&]() { choice = 1; }},
            {"Projectors", [&]() { choice = 2; }},
            {"Load .ir from SD", [&]() { choice = 3; }},
            {"Back", [&]() { choice = 0; }},
        };
        addOptionToMainMenu();
        loopOptions(options, MENU_TYPE_SUBMENU, "IR Remotes");

        if (choice == 0) return;
        if (choice == 1) list_embedded("TV");
        else if (choice == 2) list_embedded("Projector");
        else if (choice == 3) {
            String path;
            if (!pick_ir_file(fs, "/BruceIR", path)) continue;
            std::vector<RtButton> buttons;
            if (!read_ir_file(fs, path, buttons)) {
                displayError("No parsed IR buttons", true);
                continue;
            }
            String name = base_name(path);
            if (name.endsWith(".ir") || name.endsWith(".IR")) name.remove(name.length() - 3);
            run_remote(name, buttons);
        }
    }
}
