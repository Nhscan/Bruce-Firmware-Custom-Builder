// Smart Home: Home Assistant dashboard over the local REST API.
//
// Configuration lives on the SD card at /BruceHA/config.json:
//   {"url":"http://192.168.2.186:8123","token":"...","mqtt_host":"...",
//    "mqtt_user":"...","mqtt_pass":"...","wifi_ssid":"...","wifi_pass":"..."}
// Nothing is compiled into the firmware, so builds/releases never contain the
// user's address or keys.
#include "smarthome.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/utils.h"
#include "core/wifi/wifi_common.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <globals.h>

#include <vector>

namespace {

constexpr const char *CONFIG_DIR = "/BruceHA";
constexpr const char *CONFIG_PATH = "/BruceHA/config.json";
constexpr int MAX_ITEMS = 30;

struct HaConfig {
    String url;
    String token;
    String mqttHost;
    String mqttUser;
    String mqttPass;
    String wifiSsid;
    String wifiPass;
};

struct HaEntity {
    String id;
    String name;
    String state;
    String unit;
};

HaConfig cfg;

String read_text(FS *fs, const String &path) {
    File f = fs->open(path, FILE_READ);
    if (!f) return "";
    String s;
    s.reserve(f.size() + 1);
    while (f.available()) s += (char)f.read();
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

bool config_load(FS *fs) {
    cfg = HaConfig();
    const String text = read_text(fs, CONFIG_PATH);
    if (!text.length()) return false;
    JsonDocument doc;
    if (deserializeJson(doc, text)) return false;
    cfg.url = doc["url"] | "";
    cfg.token = doc["token"] | "";
    cfg.mqttHost = doc["mqtt_host"] | "";
    cfg.mqttUser = doc["mqtt_user"] | "";
    cfg.mqttPass = doc["mqtt_pass"] | "";
    cfg.wifiSsid = doc["wifi_ssid"] | "";
    cfg.wifiPass = doc["wifi_pass"] | "";
    return cfg.url.length() > 0;
}

bool config_save(FS *fs) {
    if (!fs->exists(CONFIG_DIR)) fs->mkdir(CONFIG_DIR);
    JsonDocument doc;
    doc["url"] = cfg.url;
    doc["token"] = cfg.token;
    doc["mqtt_host"] = cfg.mqttHost;
    doc["mqtt_user"] = cfg.mqttUser;
    doc["mqtt_pass"] = cfg.mqttPass;
    doc["wifi_ssid"] = cfg.wifiSsid;
    doc["wifi_pass"] = cfg.wifiPass;
    String out;
    serializeJson(doc, out);
    return write_text(fs, CONFIG_PATH, out);
}

bool http_open(HTTPClient &http, const String &url) {
    static WiFiClient client;
    static WiFiClientSecure secure;
    http.setTimeout(12000);
    if (url.startsWith("https://")) {
        secure.setInsecure();
        return http.begin(secure, url);
    }
    return http.begin(client, url);
}

// Home Assistant template API: much smaller than /api/states (which can be
// several MB on a busy install), and it already gives us the fields we draw.
bool ha_template(const String &tmpl, JsonDocument &doc) {
    if (!cfg.url.length() || !cfg.token.length()) return false;

    JsonDocument req;
    req["template"] = tmpl;
    String body;
    serializeJson(req, body);

    HTTPClient http;
    if (!http_open(http, cfg.url + "/api/template")) return false;
    http.addHeader("Authorization", "Bearer " + cfg.token);
    http.addHeader("Content-Type", "application/json");
    const int code = http.POST(body);
    if (code != 200) {
        http.end();
        return false;
    }
    const String payload = http.getString();
    http.end();
    return !deserializeJson(doc, payload);
}

bool ha_service(const String &service, const String &entity) {
    if (!cfg.url.length() || !cfg.token.length()) return false;

    String body = "{\"entity_id\":\"" + entity + "\"}";
    HTTPClient http;
    if (!http_open(http, cfg.url + "/api/services/" + service)) return false;
    http.setTimeout(4000);
    http.addHeader("Authorization", "Bearer " + cfg.token);
    http.addHeader("Content-Type", "application/json");
    const int code = http.POST(body);
    http.end();
    // HA often closes the connection right after a successful service call,
    // which HTTPClient reports as a read timeout (-11) even though the action
    // was applied.
    return (code >= 200 && code < 300) || code == -11;
}

String domain_of(const String &id) {
    const int dot = id.indexOf('.');
    return dot > 0 ? id.substring(0, dot) : String("");
}

void collect(JsonDocument &doc, std::vector<HaEntity> &out) {
    out.clear();
    for (JsonObject e : doc.as<JsonArray>()) {
        HaEntity ent;
        ent.id = e["id"] | "";
        if (!ent.id.length()) continue;
        String name = e["name"] | "";
        ent.name = name.length() ? name : ent.id;
        ent.state = e["state"] | "?";
        ent.unit = e["unit"] | "";
        out.push_back(ent);
        if ((int)out.size() >= MAX_ITEMS) break;
    }
}

void connect_wifi() {
    if (WiFi.isConnected()) return;
    if (cfg.wifiSsid.length()) {
        displayTextLine("WiFi: " + cfg.wifiSsid);
        WiFi.mode(WIFI_STA);
        WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
        const uint32_t start = millis();
        while (!WiFi.isConnected() && millis() - start < 15000) delay(150);
    }
    if (!WiFi.isConnected()) {
        displayTextLine("Scanning WiFi...");
        wifiConnectMenu(WIFI_STA);
    }
}

void dashboard(FS *fs) {
    if (!cfg.token.length()) {
        displayWarning("Set your HA token in Setup", true);
        return;
    }
    static const char *TPL =
        "{% set all = (states.light | list) + (states.switch | list) + (states.scene | list) + (states.script | list) %}"
        "{% set ns = namespace(items=[]) %}"
        "{% for s in all[:40] %}"
        "{% set ns.items = ns.items + [{'id': s.entity_id, 'name': s.name or s.entity_id, "
        "'state': s.state}] %}"
        "{% endfor %}{{ ns.items | tojson }}";

    std::vector<HaEntity> entities;
    bool loaded = false;
    while (true) {
        if (!loaded) {
            displayTextLine("Loading HA...");
            JsonDocument doc;
            if (!ha_template(TPL, doc)) {
                displayError("HA: check URL/token/WiFi", true);
                return;
            }
            collect(doc, entities);
            if (entities.empty()) {
                displayInfo("No lights/switches found", true);
                return;
            }
            loaded = true;
        }

        int picked = -1;
        options = {};
        for (size_t i = 0; i < entities.size(); i++) {
            const String label = "[" + entities[i].state + "] " + entities[i].name;
            options.emplace_back(label, [&picked, i]() { picked = (int)i; });
        }
        options.emplace_back("Refresh", [&picked]() { picked = -2; });
        options.emplace_back("Back", [&picked]() { picked = -1; });
        loopOptions(options, MENU_TYPE_SUBMENU, "Lights & Switches");

        if (picked == -1) return;
        if (picked == -2) {
            loaded = false;
            continue;
        }
        if (picked >= 0) {
            HaEntity &ent = entities[picked];
            const String d = domain_of(ent.id);
            displayTextLine("Sending...");
            bool ok;
            if (d == "scene") ok = ha_service("scene/turn_on", ent.id);
            else if (d == "script") ok = ha_service("script/turn_on", ent.id);
            else ok = ha_service("homeassistant/toggle", ent.id);
            if (!ok) displayError("HA command failed", true);
            else if (d == "light" || d == "switch") {
                // Optimistic update: avoids a second HTTP round trip that can
                // stall the UI on a busy HA install.
                ent.state = (ent.state == "on") ? "off" : "on";
            }
        }
    }
}

void sensor_detail(const HaEntity &e) {
    const uint16_t bg = bruceConfig.bgColor;
    const uint16_t pri = bruceConfig.priColor;
    tft.fillScreen(bg);
    drawMainBorder();
    tft.setTextDatum(TL_DATUM);
    tft.setTextSize(1);
    tft.setTextColor(getColorVariation(pri), bg);
    tft.setCursor(8, 24);
    tft.print("Sensor");

    // Name, wrapped to three lines.
    tft.setTextColor(pri, bg);
    int y = 42;
    String rest = e.name;
    for (int line = 0; line < 3 && rest.length(); line++) {
        int cut = min((int)rest.length(), 50);
        if (cut < (int)rest.length()) {
            int space = rest.lastIndexOf(' ', cut);
            if (space > 10) cut = space;
        }
        tft.setCursor(8, y);
        tft.print(rest.substring(0, cut));
        rest = rest.substring(cut);
        rest.trim();
        y += 12;
    }

    // Value, sized to fit.
    String value = e.state;
    if (e.unit.length()) value += " " + e.unit;
    tft.setTextColor(pri, bg);
    tft.setTextSize(value.length() > 14 ? 2 : 3);
    tft.setCursor(8, 96);
    tft.print(value);

    tft.setTextSize(1);
    tft.setTextColor(getColorVariation(pri), bg);
    tft.setCursor(8, tftHeight - 30);
    tft.print(e.id);
    tft.setCursor(8, tftHeight - 16);
    tft.print("SEL / ESC: back");
    while (!check(EscPress) && !check(SelPress)) delay(20);
}

void stats() {
    if (!cfg.token.length()) {
        displayWarning("Set your HA token in Setup", true);
        return;
    }
    static const char *TPL =
        "{% set all = (states.sensor | list) + (states.binary_sensor | list) %}"
        "{% set ns = namespace(items=[]) %}"
        "{% for s in all[:40] %}"
        "{% set ns.items = ns.items + [{'id': s.entity_id, 'name': s.name or s.entity_id, "
        "'state': s.state, 'unit': s.attributes.unit_of_measurement or ''}] %}"
        "{% endfor %}{{ ns.items | tojson }}";

    displayTextLine("Loading sensors...");
    JsonDocument doc;
    if (!ha_template(TPL, doc)) {
        displayError("HA: check URL/token/WiFi", true);
        return;
    }
    std::vector<HaEntity> entities;
    collect(doc, entities);
    if (entities.empty()) {
        displayInfo("No sensors found", true);
        return;
    }

    // Prefer real measurements (unit present) and binary sensors; hide the
    // version/text sensors that HA exposes for add-ons.
    std::vector<HaEntity> shown;
    for (const auto &e : entities) {
        if (e.state == "unavailable" || e.state == "unknown") continue;
        if (e.unit.length() || e.state == "on" || e.state == "off") shown.push_back(e);
    }
    if (!shown.empty()) entities.swap(shown);

    while (true) {
        int picked = -1;
        options = {};
        for (size_t i = 0; i < entities.size(); i++) {
            String label = "[" + entities[i].state;
            if (entities[i].unit.length()) label += " " + entities[i].unit;
            label += "] " + entities[i].name;
            options.emplace_back(label, [&picked, i]() { picked = (int)i; });
        }
        options.emplace_back("Back", [&picked]() { picked = -1; });
        loopOptions(options, MENU_TYPE_SUBMENU, "Sensors / Stats");
        if (picked < 0) return;

        sensor_detail(entities[picked]);
    }
}

void setup_menu(FS *fs) {
    while (true) {
        int choice = 0;
        options = {
            {"HA URL: " + (cfg.url.length() ? cfg.url : String("not set")), [&]() { choice = 1; }},
            {"HA token: " + String(cfg.token.length() ? "set" : "not set"), [&]() { choice = 2; }},
            {"WiFi SSID: " + (cfg.wifiSsid.length() ? cfg.wifiSsid : String("not set")),
             [&]() { choice = 7; }},
            {"WiFi pass: " + String(cfg.wifiPass.length() ? "set" : "not set"), [&]() { choice = 8; }},
            {"MQTT host: " + (cfg.mqttHost.length() ? cfg.mqttHost : String("not set")),
             [&]() { choice = 3; }},
            {"MQTT user: " + (cfg.mqttUser.length() ? cfg.mqttUser : String("not set")),
             [&]() { choice = 4; }},
            {"MQTT pass: " + String(cfg.mqttPass.length() ? "set" : "not set"), [&]() { choice = 5; }},
            {"Save", [&]() { choice = 6; }},
            {"Back", [&]() { choice = 0; }},
        };
        loopOptions(options, MENU_TYPE_SUBMENU, "Smart Home Setup");
        if (choice == 0) return;
        if (choice == 1) {
            String v = keyboard(cfg.url, 96, "HA URL (http://ip:8123)");
            if (v.length()) cfg.url = v;
        } else if (choice == 2) {
            String v = keyboard(cfg.token, 256, "HA long-lived token");
            if (v.length()) cfg.token = v;
        } else if (choice == 3) {
            String v = keyboard(cfg.mqttHost, 64, "MQTT host");
            if (v.length()) cfg.mqttHost = v;
        } else if (choice == 4) {
            String v = keyboard(cfg.mqttUser, 32, "MQTT user");
            if (v.length()) cfg.mqttUser = v;
        } else if (choice == 5) {
            String v = keyboard(cfg.mqttPass, 64, "MQTT password");
            if (v.length()) cfg.mqttPass = v;
        } else if (choice == 7) {
            String v = keyboard(cfg.wifiSsid, 32, "WiFi SSID");
            if (v.length()) cfg.wifiSsid = v;
        } else if (choice == 8) {
            String v = keyboard(cfg.wifiPass, 64, "WiFi password");
            if (v.length()) cfg.wifiPass = v;
        } else if (choice == 6) {
            if (config_save(fs)) displaySuccess("Saved", true);
            else displayError("Save failed", true);
        }
    }
}

} // namespace

void smart_home_menu() {
    FS *fs = nullptr;
    if (!getFsStorage(fs) || fs == nullptr) {
        displayError("No storage", true);
        return;
    }
    config_load(fs);

    if (!WiFi.isConnected()) {
        connect_wifi();
        if (!WiFi.isConnected()) {
            displayError("WiFi not connected", true);
            return;
        }
    }

    while (true) {
        int choice = 0;
        options = {
            {"Lights & Switches", [&]() { choice = 1; }},
            {"Sensors / Stats", [&]() { choice = 2; }},
            {"Setup", [&]() { choice = 3; }},
            {"Back", [&]() { choice = 0; }},
        };
        addOptionToMainMenu();
        loopOptions(options, MENU_TYPE_SUBMENU, "Smart Home");

        if (choice == 0) return;
        if (choice == 1) dashboard(fs);
        else if (choice == 2) stats();
        else if (choice == 3) setup_menu(fs);
    }
}
