// TPMS read / relearn helper for RF Tools.
//
// What the CC1101 can do:
//   - receive and decode 315/433/915 MHz TPMS frames (FSK or OOK),
//   - log sensor ID / pressure / temperature,
//   - replay a captured frame while the car is in TPMS relearn mode so the
//     car can learn that sensor ID.
//
// What it cannot do:
//   - generate the 125 kHz LF activation signal used to wake OEM sensors,
//   - program/clone an LF TPMS sensor,
//   - write the car ECU over OBD.
//
// The relearn flow therefore uses the user's existing activation tool to
// trigger each wheel, then replays the captured RF frame to the car.
#include "rft.h"

#include "../protocols/decoders/rf_decoder_citroen_tpms.h"
#include "../protocols/decoders/rf_decoder_ford_tpms.h"
#include "../protocols/decoders/rf_decoder_renault_tpms.h"
#include "../protocols/decoders/rf_decoder_schrader_tpms.h"
#include "../protocols/decoders/rf_decoder_toyota_tpms.h"
#include "../protocols/rf_decoder.h"
#include "../rf_capture_tx.h"
#include "../rf_send.h"
#include "../rf_utils.h"

#include "core/display.h"
#include "core/sd_functions.h"

#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include <globals.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint8_t bruceScriptRxModulation;
extern float bruceScriptRxDataRate;

namespace {

constexpr const char *TPMS_DIR = "/BruceRF/TPMS";
constexpr const char *TPMS_LOG = "/BruceRF/TPMS/relearn_log.txt";

struct TpmsReading {
    String protocol;
    uint32_t id = 0;
    float kpa = 0;
    float psi = 0;
    int tempC = 0;
    bool hasTemp = false;
    uint8_t flags = 0;
    uint16_t count = 1;
    RfCodes code;
    std::vector<int> raw;
};

float g_tpmsFreq = 315.0f;
bool g_tpmsFsk = true;
int g_tpmsWheel = 0;
TpmsReading g_relearn;
bool g_haveRelearn = false;
std::vector<int> g_relearnRaw;

const char *wheel_name(int w) {
    switch (w) {
    case 0: return "Front Left";
    case 1: return "Front Right";
    case 2: return "Rear Left";
    default: return "Rear Right";
    }
}

void ensure_dir(FS *fs) {
    if (!fs->exists("/BruceRF")) fs->mkdir("/BruceRF");
    if (!fs->exists(TPMS_DIR)) fs->mkdir(TPMS_DIR);
}

bool decode_tpms(const std::vector<int> &d, RfCodes &out) {
    if (d.size() < 24) return false;
    if (rf_decode_schrader_tpms(d, out)) return true;
    if (rf_decode_ford_tpms(d, out)) return true;
    if (rf_decode_renault_tpms(d, out)) return true;
    if (rf_decode_citroen_tpms(d, out)) return true;
    if (rf_decode_toyota_tpms(d, out)) return true;
    return false;
}

TpmsReading from_code(const RfCodes &c, const std::vector<int> &raw) {
    TpmsReading r;
    r.code = c;
    r.raw = raw;
    r.protocol = c.protocol;
    r.id = c.serial;
    r.flags = c.btn;
    r.count = c.cnt ? c.cnt : 1;

    const uint32_t low = (uint32_t)(c.key & 0xFFFFFFFFULL);
    const int p10 = (low >> 16) & 0xFFFF;
    const int t = low & 0xFFFF;
    const bool psi_protocol = c.protocol.startsWith("Ford") || c.protocol.startsWith("Toyota");

    if (psi_protocol) {
        r.psi = p10 / 10.0f;
        r.kpa = r.psi * 6.89476f;
        r.hasTemp = false;
        if (c.protocol.startsWith("Toyota")) {
            r.tempC = t - 100;
            r.hasTemp = true;
        }
    } else {
        r.kpa = p10 / 10.0f;
        r.psi = r.kpa * 0.145038f;
        r.tempC = t - 100;
        r.hasTemp = true;
    }
    return r;
}

void draw_tpms_header(bool full) {
    if (full) {
        tft.fillScreen(bruceConfig.bgColor);
        drawMainBorder();
        tft.setTextSize(FP);
        tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
        tft.setCursor(10, 26);
        tft.print("TPMS");
        tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
        tft.setCursor(10, 40);
        tft.print(g_tpmsFreq, 3);
        tft.print(" MHz ");
        tft.print(g_tpmsFsk ? "2-FSK" : "OOK");
    }
}

void draw_tpms_list(const std::vector<TpmsReading> &readings, int rssi, bool full) {
    draw_tpms_header(full);
    tft.setTextSize(FP);
    tft.fillRect(10, 54, tftWidth - 20, 10, bruceConfig.bgColor);
    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    tft.setCursor(10, 54);
    tft.print("RSSI ");
    tft.print(rssi);
    tft.print("  seen ");
    tft.print((int)readings.size());

    int y = 68;
    tft.fillRect(10, y, tftWidth - 20, tftHeight - y - 24, bruceConfig.bgColor);
    if (readings.empty()) {
        tft.setCursor(10, y);
        tft.print("Listening for TPMS...");
    } else {
        const uint16_t accent = TFT_ORANGE;
        for (size_t i = 0; i < readings.size() && i < 2; i++) {
            const auto &r = readings[i];
            const int blockH = 40;
            if (y + blockH > tftHeight - 24) break;

            tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
            tft.setCursor(10, y);
            tft.print(r.protocol);

            char idbuf[24];
            snprintf(idbuf, sizeof(idbuf), " #%08lX", (unsigned long)r.id);
            tft.print(idbuf);
            y += 11;

            tft.setTextColor(accent, bruceConfig.bgColor);
            char buf[48];
            if (r.kpa > 0) {
                snprintf(buf, sizeof(buf), "%.0fkPa/%.1fpsi", r.kpa, r.psi);
                tft.setCursor(16, y);
                tft.print(buf);
            }
            if (r.hasTemp) {
                snprintf(buf, sizeof(buf), " %.0fC", (double)r.tempC);
                tft.print(buf);
            }
            y += 12;

            tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
            snprintf(buf, sizeof(buf), "x%u flags %02X", (unsigned)r.count, r.flags);
            tft.setCursor(16, y);
            tft.print(buf);
            y += 17;
        }
    }
    tft.setTextSize(FP);
    tft.fillRect(10, tftHeight - 24, tftWidth - 20, 16, bruceConfig.bgColor);
    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    tft.setCursor(10, tftHeight - 16);
    tft.print("SEL actions  ESC back");
}

bool reinit_rx(RfRxSession &rx) {
    bruceConfigPins.rfFreq = g_tpmsFreq;
    bruceScriptRxModulation = g_tpmsFsk ? 2 : 1; // 2-FSK / ASK-OOK
    bruceScriptRxDataRate = g_tpmsFsk ? 19.2f : 8.192f;
    if (!rx.begin(false, 2048)) return false;
    ELECHOUSE_cc1101.setRxBW(256.0f);
    ELECHOUSE_cc1101.SpiWriteReg(CC1101_AGCCTRL2, 0x07);
    return true;
}

// Raw replay. OOK uses the normal path; FSK attempts the CC1101 2-FSK async
// transmitter. This is experimental because TPMS FSK deviation/rate varies by
// sensor family.
bool transmit_raw(const std::vector<int> &raw) {
    if (raw.empty()) return false;
    if (!g_tpmsFsk) return rf_transmit_raw(raw, g_tpmsFreq);

    if (!initRfModule("tx", g_tpmsFreq)) return false;
    ELECHOUSE_cc1101.setSidle();
    ELECHOUSE_cc1101.setModulation(0); // 2-FSK
    ELECHOUSE_cc1101.setDRate(19.2f);
    ELECHOUSE_cc1101.setDeviation(2.38f);
    ELECHOUSE_cc1101.SetTx();

    int *buf = (int *)calloc(raw.size() + 1, sizeof(int));
    if (!buf) {
        deinitRfModule();
        return false;
    }
    for (size_t i = 0; i < raw.size(); i++) buf[i] = raw[i];
    buf[raw.size()] = 0;
    rfTransmitRawTimings(buf);
    free(buf);
    deinitRfModule();
    return true;
}

void show_text(const String &title, const String &body) {
    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorder();
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setCursor(10, 26);
    tft.print(title);
    tft.setTextColor(getColorVariation(bruceConfig.priColor), bruceConfig.bgColor);
    tft.setTextWrap(true);
    tft.setCursor(10, 44);
    tft.print(body);
    tft.setTextWrap(false);
    tft.setCursor(10, tftHeight - 18);
    tft.print("Press any key");
    delay(200);
    while (!check(EscPress) && !check(SelPress) && !check(NextPress) && !check(PrevPress)) {
        delay(20);
    }
}

void save_raw_capture(const TpmsReading &r, bool autoName, String *outPath = nullptr) {
    FS *fs = nullptr;
    if (!getFsStorage(fs) || fs == nullptr) return;
    ensure_dir(fs);

    String path;
    if (autoName) {
        char name[64];
        snprintf(
            name,
            sizeof(name),
            "%s/tpms_%08lX_%08lX.sub",
            TPMS_DIR,
            (unsigned long)r.id,
            (unsigned long)millis());
        path = name;
    } else {
        char name[64];
        snprintf(name, sizeof(name), "%s/tpms_%08lX.sub", TPMS_DIR, (unsigned long)r.id);
        path = name;
    }

    String rawData;
    bool hasCrc = false;
    uint64_t crc = 0;
    std::vector<int> indexed;
    int bits = 0, te = 0;
    rf_build_raw(r.raw, rawData, hasCrc, crc, indexed, bits, te);

    String out = rf_subghz_header(g_tpmsFreq);
    out += "Preset: ";
    out += r.code.preset.length() ? r.code.preset : (g_tpmsFsk ? "2FSKDev238Async" : "Ook270Async");
    out += "\nProtocol: RAW\n";
    out += "RAW_Data: " + rawData;

    File f = fs->open(path, FILE_WRITE, true);
    if (!f) return;
    f.write((const uint8_t *)out.c_str(), out.length());
    f.close();
    if (outPath) *outPath = path;
}

void append_relearn_log(const TpmsReading &r) {
    FS *fs = nullptr;
    if (!getFsStorage(fs) || fs == nullptr) return;
    ensure_dir(fs);
    File f = fs->open(TPMS_LOG, FILE_APPEND);
    if (!f) f = fs->open(TPMS_LOG, FILE_WRITE, true);
    if (!f) return;
    char line[160];
    snprintf(
        line,
        sizeof(line),
        "%s  %-14s ID:%08lX  %.0fkPa/%.1fpsi  %s%uC  flags:%02X\n",
        wheel_name(g_tpmsWheel),
        r.protocol.c_str(),
        (unsigned long)r.id,
        r.kpa,
        r.psi,
        r.hasTemp ? "" : "T:-- ",
        r.hasTemp ? (unsigned)r.tempC : 0,
        r.flags);
    f.write((const uint8_t *)line, strlen(line));
    f.close();
}

bool capture_one(TpmsReading &out, bool showProgress) {
    RfRxSession rx;
    if (!reinit_rx(rx)) {
        displayError("CC1101 init failed", true);
        return false;
    }
    if (showProgress) draw_tpms_list(std::vector<TpmsReading>(), -127, true);

    std::vector<int> carry;
    std::vector<int> history;
    bool found = false;
    uint32_t lastDraw = 0;
    while (!check(EscPress)) {
        int rssi = -127;
        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) rssi = ELECHOUSE_cc1101.getRssi();
        if (showProgress && millis() - lastDraw > 200) {
            draw_tpms_list(std::vector<TpmsReading>(), rssi, false);
            lastDraw = millis();
        }
        std::vector<int> chunk;
        if (rx.poll(chunk)) {
            std::vector<int> window;
            window.reserve(carry.size() + chunk.size());
            window.insert(window.end(), carry.begin(), carry.end());
            window.insert(window.end(), chunk.begin(), chunk.end());
            RfCodes code;
            if (decode_tpms(window, code)) {
                out = from_code(code, window);
                found = true;
                break;
            }
            const size_t keep = 512;
            if (window.size() > keep) carry.assign(window.end() - keep, window.end());
            else carry = window;
        }
        delay(2);
    }
    rx.end();
    deinitRfModule();
    return found;
}

void tpms_relearn_instructions() {
    show_text(
        "TPMS Relearn",
        "1. Put the car in TPMS relearn\n"
        "   mode (dash menu, reset\n"
        "   button, or fob sequence).\n"
        "2. Select a wheel.\n"
        "3. Trigger that sensor with\n"
        "   your TPMS activation tool.\n"
        "4. Capture, then Replay to car.\n"
        "5. Repeat for each wheel.\n\n"
        "The T-Embed cannot make the\n"
        "125 kHz activation signal or\n"
        "write the ECU over OBD.");
}

void tpms_relearn() {
    while (true) {
        int choice = 0;
        options = {
            {"Wheel: " + String(wheel_name(g_tpmsWheel)), [&]() { choice = 1; }},
            {"Capture sensor", [&]() { choice = 2; }},
            {"Replay to car", [&]() { choice = 3; }},
            {"Save log line", [&]() { choice = 4; }},
            {"Instructions", [&]() { choice = 5; }},
            {"Back", [&]() { choice = 0; }},
        };
        loopOptions(options, MENU_TYPE_SUBMENU, "TPMS Relearn");
        if (choice == 0) return;

        if (choice == 1) {
            g_tpmsWheel = (g_tpmsWheel + 1) & 3;
        } else if (choice == 2) {
            if (capture_one(g_relearn, true)) {
                g_haveRelearn = true;
                g_relearnRaw = g_relearn.raw;
                String body;
                body += wheel_name(g_tpmsWheel);
                body += "\n";
                body += g_relearn.protocol;
                char buf[64];
                snprintf(buf, sizeof(buf), "\nID: %08lX", (unsigned long)g_relearn.id);
                body += buf;
                snprintf(buf, sizeof(buf), "\n%.0f kPa / %.1f psi", g_relearn.kpa, g_relearn.psi);
                body += buf;
                if (g_relearn.hasTemp) {
                    snprintf(buf, sizeof(buf), "\n%u C", (unsigned)g_relearn.tempC);
                    body += buf;
                }
                show_text("Sensor captured", body);
            } else if (!check(EscPress)) {
                displayWarning("No TPMS frame captured", true);
            }
        } else if (choice == 3) {
            if (!g_haveRelearn) {
                displayWarning("Capture a sensor first", true);
            } else if (transmit_raw(g_relearnRaw)) {
                displaySuccess("Frame replayed - car should learn it", true);
            } else {
                displayError("Replay failed", true);
            }
        } else if (choice == 4) {
            if (!g_haveRelearn) {
                displayWarning("Capture a sensor first", true);
            } else {
                append_relearn_log(g_relearn);
                String saved;
                save_raw_capture(g_relearn, true, &saved);
                displaySuccess("Logged", true);
            }
        } else if (choice == 5) {
            tpms_relearn_instructions();
        }
    }
}

void tpms_monitor() {
    RfRxSession rx;
    if (!reinit_rx(rx)) {
        displayError("CC1101 init failed", true);
        return;
    }
    std::vector<TpmsReading> readings;
    std::vector<int> carry;
    bool bridge = false;
    int rssi = -127;
    uint32_t lastDraw = 0;
    draw_tpms_list(readings, rssi, true);

    while (!check(EscPress)) {
        if (check(SelPress)) {
            int action = 0;
            options = {
                {"Relearn this sensor", [&]() { action = 1; }},
                {"Replay last frame", [&]() { action = 2; }},
                {"Bridge: " + String(bridge ? "ON" : "OFF"), [&]() { action = 3; }},
                {"Save last RAW", [&]() { action = 4; }},
                {"Settings", [&]() { action = 5; }},
                {"Back", [&]() { action = 0; }},
            };
            loopOptions(options, MENU_TYPE_SUBMENU, "TPMS Actions");
            if (action == 1) {
                if (!readings.empty()) {
                    g_relearn = readings[0];
                    g_relearnRaw = g_relearn.raw;
                    g_haveRelearn = true;
                    tpms_relearn();
                }
            } else if (action == 2) {
                if (!readings.empty()) {
                    rx.end();
                    deinitRfModule();
                    const bool ok = transmit_raw(readings[0].raw);
                    if (!reinit_rx(rx)) {
                        displayError("RX re-init failed", true);
                        return;
                    }
                    carry.clear();
                    if (ok) displaySuccess("Replayed", true);
                    else displayError("Replay failed", true);
                }
            } else if (action == 3) {
                bridge = !bridge;
            } else if (action == 4) {
                if (!readings.empty()) {
                    String p;
                    save_raw_capture(readings[0], true, &p);
                    displaySuccess("Saved", true);
                }
            } else if (action == 5) {
                int pick = -1;
                options = {
                    {"315.000 MHz", [&]() { pick = 0; }},
                    {"433.920 MHz", [&]() { pick = 1; }},
                    {"915.000 MHz", [&]() { pick = 2; }},
                    {"Cancel", [&]() { pick = -1; }},
                };
                loopOptions(options);
                const float freqs[] = {315.0f, 433.92f, 915.0f};
                if (pick >= 0) {
                    g_tpmsFreq = freqs[pick];
                    rx.end();
                    deinitRfModule();
                    reinit_rx(rx);
                }
            }
            draw_tpms_list(readings, rssi, true);
        }

        if (bruceConfigPins.rfModule == CC1101_SPI_MODULE) rssi = ELECHOUSE_cc1101.getRssi();

        std::vector<int> chunk;
        if (rx.poll(chunk)) {
            std::vector<int> window;
            window.reserve(carry.size() + chunk.size());
            window.insert(window.end(), carry.begin(), carry.end());
            window.insert(window.end(), chunk.begin(), chunk.end());
            RfCodes code;
            if (decode_tpms(window, code)) {
                TpmsReading r = from_code(code, window);
                bool merged = false;
                for (auto &e : readings) {
                    if (e.protocol == r.protocol && e.id == r.id) {
                        r.count = e.count + 1;
                        e = r;
                        merged = true;
                        break;
                    }
                }
                if (!merged) {
                    readings.insert(readings.begin(), r);
                    if (readings.size() > 6) readings.pop_back();
                }
                if (bridge) {
                    rx.end();
                    deinitRfModule();
                    transmit_raw(r.raw);
                    if (!reinit_rx(rx)) {
                        displayError("RX re-init failed", true);
                        return;
                    }
                    carry.clear();
                }
                draw_tpms_list(readings, rssi, true);
            }
            const size_t keep = 512;
            if (window.size() > keep) carry.assign(window.end() - keep, window.end());
            else carry = window;
        }

        if (millis() - lastDraw > 400) {
            draw_tpms_list(readings, rssi, false);
            lastDraw = millis();
        }
        delay(2);
    }
    rx.end();
    deinitRfModule();
}

} // namespace

void rf_tpms_menu() {
    bool savedFsk = g_tpmsFsk;
    float savedFreq = g_tpmsFreq;
    (void)savedFsk;
    (void)savedFreq;

    int choice = 0;
    while (true) {
        options = {
            {"TPMS Monitor (read)", [&]() { choice = 1; }},
            {"Relearn sensors to car", [&]() { choice = 2; }},
            {"Bridge (repeat frames)", [&]() { choice = 3; }},
            {"Band / modulation", [&]() { choice = 4; }},
            {"Back", [&]() { choice = 0; }},
        };
        loopOptions(options, MENU_TYPE_SUBMENU, "TPMS");
        if (choice == 0) return;
        if (choice == 1) tpms_monitor();
        else if (choice == 2) tpms_relearn();
        else if (choice == 3) {
            // Bridge is the monitor with automatic re-transmit; open monitor and
            // let the user enable Bridge in its action menu.
            tpms_monitor();
        } else if (choice == 4) {
            int pick = -1;
            options = {
                {"315 MHz / 2-FSK", [&]() { pick = 0; }},
                {"433.920 MHz / 2-FSK", [&]() { pick = 1; }},
                {"915 MHz / 2-FSK", [&]() { pick = 2; }},
                {"315 MHz / OOK", [&]() { pick = 3; }},
                {"433.920 MHz / OOK", [&]() { pick = 4; }},
                {"Cancel", [&]() { pick = -1; }},
            };
            loopOptions(options);
            if (pick >= 0 && pick <= 2) {
                g_tpmsFsk = true;
                const float f[] = {315.0f, 433.92f, 915.0f};
                g_tpmsFreq = f[pick];
            } else if (pick >= 3 && pick <= 4) {
                g_tpmsFsk = false;
                g_tpmsFreq = (pick == 3) ? 315.0f : 433.92f;
            }
        }
    }
}
