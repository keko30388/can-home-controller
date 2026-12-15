// CAN tester: prikaz z PC (webstranka alebo USB) -> sprava na CAN zbernicu
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <deque>
#include "driver/twai.h"   // CAN radic zabudovany v ESP32 (Espressif ho vola TWAI)

#include "nastavenia.h"
#include "protokol.h"
#include "stranka.h"

WebServer web(80);
std::deque<std::string> zaznam;   // poslednych 100 riadkov pre webstranku
uint32_t celkom = 0;              // kolko riadkov vzniklo od startu
bool canBezi = false;

// Kazdy riadok ide na obidva USB porty aj na webstranku
void vypis(const std::string &t) {
  Serial.println(t.c_str());
  Serial0.println(t.c_str());
  zaznam.push_back(t);
  celkom++;
  if (zaznam.size() > 100) zaznam.pop_front();
}

// ---------- CAN ----------
void canStart() {
  // NORMAL = posiela, prijima a potvrdzuje cudzie spravy
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t) PIN_CAN_TX, (gpio_num_t) PIN_CAN_RX, TWAI_MODE_NORMAL);
  g.alerts_enabled = TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED | TWAI_ALERT_BUS_OFF;
  g.rx_queue_len = 32;
  twai_timing_config_t t = TWAI_TIMING_CONFIG_125KBITS();   // rovnako ako hlavna doska
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  canBezi = twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK;
  vypis(canBezi ? "CAN bezi, 125 kbit/s" : "CHYBA: CAN sa nespustil, skontroluj piny");
}

// Po vela chybach sa radic sam odpoji (bus-off). Toto ho vrati do prevadzky.
void canObnova() {
  twai_status_info_t s;
  if (!canBezi || twai_get_status_info(&s) != ESP_OK) return;
  if (s.state == TWAI_STATE_BUS_OFF) {
    vypis("CAN sa odpojil pre chyby (bus-off), obnovujem");
    twai_initiate_recovery();
  } else if (s.state == TWAI_STATE_STOPPED) {
    twai_start();
  }
}

void canPosli(const CanSprava &s) {
  if (!canBezi) { vypis("CHYBA: CAN nebezi"); return; }
  twai_message_t m = {};
  m.identifier = s.id;
  m.data_length_code = s.dlzka;
  m.ss = 1;   // jeden pokus: pri chybe hned vieme, neopakuje sa donekonecna
  memcpy(m.data, s.data, s.dlzka);

  uint32_t a = 0;
  twai_read_alerts(&a, 0);   // zahod stare hlasenia
  a = 0;
  const bool ok = twai_transmit(&m, pdMS_TO_TICKS(50)) == ESP_OK &&
                  twai_read_alerts(&a, pdMS_TO_TICKS(100)) == ESP_OK &&
                  (a & TWAI_ALERT_TX_SUCCESS) && !(a & TWAI_ALERT_TX_FAILED);
  if (ok) vypis("TX OK    " + popisSpravy(s));
  else    vypis("TX CHYBA " + popisSpravy(s) + "  nikto nepotvrdil: skontroluj CANH/CANL, GND, 120 ohm a ci bezi hlavna doska");
}

void canPrijem() {
  twai_message_t m;
  while (canBezi && twai_receive(&m, 0) == ESP_OK) {
    if (m.extd || m.rtr) continue;   // nas protokol ma len bezne 11-bit spravy
    CanSprava s;
    s.id = m.identifier;
    s.dlzka = m.data_length_code > 8 ? 8 : m.data_length_code;
    memcpy(s.data, m.data, s.dlzka);
    vypis("RX       " + popisSpravy(s));
  }
}

// ---------- prikazy ----------
std::string adresa() {
  if (WiFi.status() == WL_CONNECTED) return std::string("http://") + WiFi.localIP().toString().c_str() + " alebo http://can-tester.local";
  if (WiFi.getMode() == WIFI_AP) return "http://192.168.4.1 (siet " AP_MENO ")";
  return "WiFi nepripojena";
}

void stav() {
  static const char *const mena[] = {"zastaveny", "bezi", "bus-off", "obnovuje sa"};
  twai_status_info_t s;
  if (canBezi && twai_get_status_info(&s) == ESP_OK) {
    char b[120];
    snprintf(b, sizeof b, "CAN: %s, chyby TX %u, RX %u, neodoslane %u", mena[s.state],
             (unsigned) s.tx_error_counter, (unsigned) s.rx_error_counter, (unsigned) s.tx_failed_count);
    vypis(b);
  } else {
    vypis("CAN: nebezi");
  }
  vypis("Siet: " + adresa());
}

void spracuj(std::string r) {
  while (!r.empty() && isspace((unsigned char) r.back())) r.pop_back();
  while (!r.empty() && isspace((unsigned char) r.front())) r.erase(0, 1);
  if (r.empty()) return;
  if (r.size() > 100) { vypis("Prilis dlhy prikaz"); return; }
  vypis("> " + r);
  if (r == "pomoc" || r == "help" || r == "?") { vypis(POMOC); return; }
  if (r == "stav") { stav(); return; }
  CanSprava s;
  std::string chyba;
  if (prelozPrikaz(r, s, chyba)) canPosli(s);
  else vypis("CHYBA: " + chyba);
}

// Sklada znaky z USB do riadku, po Enteri ho spracuje
void citajPort(Stream &port, std::string &buf) {
  while (port.available()) {
    char c = (char) port.read();
    if (c == '\n' || c == '\r') { spracuj(buf); buf.clear(); }
    else if (c == 8 || c == 127) { if (!buf.empty()) buf.pop_back(); }
    else if (buf.size() < 120) buf += c;
  }
}

// ---------- siet ----------
void wifiStart() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname("can-tester");
  WiFi.begin(WIFI_MENO, WIFI_HESLO);
  for (uint32_t t = millis(); WiFi.status() != WL_CONNECTED && millis() - t < 20000;) delay(200);
  if (WiFi.status() != WL_CONNECTED) {
    vypis("WiFi sa nepripojila, vytvaram siet " AP_MENO);
    WiFi.disconnect();
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_MENO, AP_HESLO);
  }
  MDNS.begin("can-tester");   // meno can-tester.local
}

void webStart() {
  web.on("/", HTTP_GET, [] { web.send_P(200, "text/html; charset=utf-8", STRANKA); });
  web.on("/cmd", HTTP_POST, [] {
    spracuj(web.arg("plain").c_str());
    web.send(200, "text/plain", "ok");
  });
  // Stranka si pyta len riadky, ktore este nema
  web.on("/log", HTTP_GET, [] {
    uint32_t od = strtoul(web.arg("od").c_str(), nullptr, 10);
    const uint32_t prvy = celkom - zaznam.size();
    if (od < prvy || od > celkom) od = prvy;
    std::string t;
    for (uint32_t i = od; i < celkom; i++) t += zaznam[i - prvy] + "\n";
    web.sendHeader("X-Dalsi", String(celkom));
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
  vypis("Otvor " + adresa());
  vypis("Napis pomoc pre zoznam prikazov");
}

void loop() {
  static std::string bufUsb, bufUart;
  static uint32_t kontrola = 0;
  web.handleClient();
  citajPort(Serial, bufUsb);
  citajPort(Serial0, bufUart);
  canPrijem();
  if (millis() - kontrola > 500) { kontrola = millis(); canObnova(); }
  delay(2);
}
