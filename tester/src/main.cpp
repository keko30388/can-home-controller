// CAN tester: prikaz z PC (webstranka alebo USB) -> sprava na CAN zbernicu
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <deque>
#include "driver/twai.h"   // CAN radic zabudovany v ESP32 (Espressif ho vola TWAI)

#include "settings.h"
#include "protocol.h"
#include "page.h"

WebServer web(80);
std::deque<std::string> logLines;   // poslednych 100 riadkov pre webstranku
uint32_t totalLines = 0;              // kolko riadkov vzniklo od startu
bool canRunning = false;

// Kazdy riadok ide na obidva USB porty aj na webstranku
void logLine(const std::string &t) {
  Serial.println(t.c_str());
  Serial0.println(t.c_str());
  logLines.push_back(t);
  totalLines++;
  if (logLines.size() > 100) logLines.pop_front();
}

// ---------- CAN ----------
void canStart() {
  // NORMAL = posiela, prijima a potvrdzuje cudzie spravy
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t) PIN_CAN_TX, (gpio_num_t) PIN_CAN_RX, TWAI_MODE_NORMAL);
  g.alerts_enabled = TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED | TWAI_ALERT_BUS_OFF;
  g.rx_queue_len = 32;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_125KBITS();   // rovnako ako hlavna doska
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  canRunning = twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK;
  logLine(canRunning ? "CAN bezi, 125 kbit/s" : "CHYBA: CAN sa nespustil, skontroluj piny");
}

// Po vela chybach sa radic sam odpoji (bus-off). Toto ho vrati do prevadzky.
void canRecover() {
  twai_status_info_t s;
  if (!canRunning || twai_get_status_info(&s) != ESP_OK) return;
  if (s.state == TWAI_STATE_BUS_OFF) {
    logLine("CAN sa odpojil pre chyby (bus-off), obnovujem");
    twai_initiate_recovery();
  } else if (s.state == TWAI_STATE_STOPPED) {
    twai_start();
  }
}

void canSend(const CanMessage &s) {
  if (!canRunning) { logLine("CHYBA: CAN nebezi"); return; }
  twai_message_t m = {};
  m.identifier = s.id;
  m.data_length_code = s.length;
  m.ss = 1;   // jeden pokus: pri chybe hned vieme, neopakuje sa donekonecna
  memcpy(m.data, s.data, s.length);

  uint32_t a = 0;
  twai_read_alerts(&a, 0);   // zahod stare hlasenia
  a = 0;
  const bool ok = twai_transmit(&m, pdMS_TO_TICKS(50)) == ESP_OK &&
                  twai_read_alerts(&a, pdMS_TO_TICKS(100)) == ESP_OK &&
                  (a & TWAI_ALERT_TX_SUCCESS) && !(a & TWAI_ALERT_TX_FAILED);
  if (ok) logLine("TX OK    " + describeMessage(s));
  else    logLine("TX CHYBA " + describeMessage(s) + "  nikto nepotvrdil: skontroluj CANH/CANL, GND, 120 ohm a ci bezi hlavna doska");
}

void canReceive() {
  twai_message_t m;
  while (canRunning && twai_receive(&m, 0) == ESP_OK) {
    if (m.extd || m.rtr) continue;   // nas protokol ma len bezne 11-bit spravy
    CanMessage s;
    s.id = m.identifier;
    s.length = m.data_length_code > 8 ? 8 : m.data_length_code;
    memcpy(s.data, m.data, s.length);
    logLine("RX       " + describeMessage(s));
  }
}

// ---------- prikazy ----------
std::string address() {
  if (WiFi.status() == WL_CONNECTED) return std::string("http://") + WiFi.localIP().toString().c_str() + " alebo http://can-tester.local";
  if (WiFi.getMode() == WIFI_AP) return "http://192.168.4.1 (siet " AP_SSID ")";
  return "WiFi nepripojena";
}

void printStatus() {
  static const char *const names[] = {"zastaveny", "bezi", "bus-off", "obnovuje sa"};
  twai_status_info_t s;
  if (canRunning && twai_get_status_info(&s) == ESP_OK) {
    char b[120];
    snprintf(b, sizeof b, "CAN: %s, chyby TX %u, RX %u, neodoslane %u", names[s.state],
             (unsigned) s.tx_error_counter, (unsigned) s.rx_error_counter, (unsigned) s.tx_failed_count);
    logLine(b);
  } else {
    logLine("CAN: nebezi");
  }
  logLine("Siet: " + address());
}

void handleCommand(std::string r) {
  while (!r.empty() && isspace((unsigned char) r.back())) r.pop_back();
  while (!r.empty() && isspace((unsigned char) r.front())) r.erase(0, 1);
  if (r.empty()) return;
  if (r.size() > 100) { logLine("Prilis dlhy prikaz"); return; }
  logLine("> " + r);
  if (r == "pomoc" || r == "help" || r == "?") { logLine(HELP); return; }
  if (r == "stav") { printStatus(); return; }
  CanMessage s;
  std::string error;
  if (parseCommand(r, s, error)) canSend(s);
  else logLine("CHYBA: " + error);
}

// Sklada znaky z USB do riadku, po Enteri ho spracuje
void readPort(Stream &port, std::string &buf) {
  while (port.available()) {
    char c = (char) port.read();
    if (c == '\n' || c == '\r') { handleCommand(buf); buf.clear(); }
    else if (c == 8 || c == 127) { if (!buf.empty()) buf.pop_back(); }
    else if (buf.size() < 120) buf += c;
  }
}

// ---------- siet ----------
void wifiStart() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("can-tester");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  for (uint32_t t = millis(); WiFi.status() != WL_CONNECTED && millis() - t < 20000;) delay(200);
  if (WiFi.status() != WL_CONNECTED) {
    logLine("WiFi sa nepripojila, vytvaram siet " AP_SSID);
    WiFi.disconnect();
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
  }
  MDNS.begin("can-tester");   // meno can-tester.local
}

void webStart() {
  web.on("/", HTTP_GET, [] { web.send_P(200, "text/html; charset=utf-8", PAGE); });
  web.on("/cmd", HTTP_POST, [] {
    handleCommand(web.arg("plain").c_str());
    web.send(200, "text/plain", "ok");
  });
  // Stranka si pyta len riadky, ktore este nema
  web.on("/log", HTTP_GET, [] {
    uint32_t from = strtoul(web.arg("from").c_str(), nullptr, 10);
    const uint32_t first = totalLines - logLines.size();
    if (from < first || from > totalLines) from = first;
    std::string t;
    for (uint32_t i = from; i < totalLines; i++) t += logLines[i - first] + "\n";
    web.sendHeader("X-Next", String(totalLines));
    web.send(200, "text/plain; charset=utf-8", t.c_str());
  });
  web.begin();
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);   // necakaj, ked na USB nikto nepocuva
  Serial0.begin(115200);
  delay(500);
  canStart();
  wifiStart();
  webStart();
  logLine("Otvor " + address());
  logLine("Napis pomoc pre zoznam prikazov");
}

void loop() {
  static std::string bufUsb, bufUart;
  static uint32_t lastCheck = 0;
  web.handleClient();
  readPort(Serial, bufUsb);
  readPort(Serial0, bufUart);
  canReceive();
  if (millis() - lastCheck > 500) { lastCheck = millis(); canRecover(); }
  delay(2);
}
