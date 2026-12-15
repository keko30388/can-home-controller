#pragma once
// Preklad textoveho prikazu na CAN spravu a naspat.
// Ziadny hardver, len text -> bajty. Protokol: repo can-home-controller.
//   ID = 0xTNN   T = typ spravy, NN = cislo uzla
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

struct CanMessage {
  uint32_t id = 0;
  uint8_t length = 0;
  uint8_t data[8] = {0};
};

static const char *const HELP =
    "vypinac <uzol> <tlacidlo 1-4> [press|double_press|hold]\n"
    "teplota <uzol> <stupne> [vlhkost]  napr. teplota 1 21.5 45\n"
    "pir <uzol> <pohyb|klud>            napr. pir 5 pohyb\n"
    "rele <uzol> <on|off>               rele modul hlasi svoj stav (0x5NN)\n"
    "prikaz <uzol> <on|off>             prikaz pre skutocny rele modul (0x4NN)\n"
    "heartbeat <uzol> [verzia]          uzol zije, napr. heartbeat 5 1.2.0\n"
    "raw <ID hex> [bajty hex...]        napr. raw 101 01 01\n"
    "stav                               stav CAN zbernice a siete\n"
    "pomoc                              tento zoznam\n"
    "Skratky: v, t, p, r, c, h. Uzol je 1-15.";

// Cele cislo v rozsahu, inak false. Zaklad 10 alebo 16.
inline bool parseNumber(const std::string &s, long min, long max, long &out, int base = 10) {
  if (s.empty() || !isxdigit((unsigned char) s[0])) return false;
  char *end;
  out = strtol(s.c_str(), &end, base);
  return *end == 0 && out >= min && out <= max;
}

// Vrati true a naplni spravu, alebo false a naplni text chyby.
inline bool parseCommand(std::string line, CanMessage &s, std::string &error) {
  for (char &c : line) c = (char) tolower((unsigned char) c);
  std::istringstream input(line);
  std::vector<std::string> a;
  for (std::string word; input >> word;) a.push_back(word);
  s = CanMessage();
  if (a.empty()) { error = "Prazdny prikaz"; return false; }
  const std::string &p = a[0];

  if (p == "raw") {
    long id, b;
    if (a.size() < 2 || !parseNumber(a[1], 0, 0x7FF, id, 16)) { error = "ID musi byt hex 000-7FF, napr. raw 101 01 01"; return false; }
    if (a.size() > 10) { error = "CAN sprava ma najviac 8 bajtov"; return false; }
    s.id = id;
    for (size_t i = 2; i < a.size(); i++) {
      if (!parseNumber(a[i], 0, 0xFF, b, 16)) { error = "Zly bajt '" + a[i] + "', ma byt hex 00-FF"; return false; }
      s.data[s.length++] = (uint8_t) b;
    }
    return true;
  }

  const bool isSwitch = p == "vypinac" || p == "v", isTemp = p == "teplota" || p == "t", isPir = p == "pir" || p == "p",
             isRelay = p == "rele" || p == "r", isCommand = p == "prikaz" || p == "c", isHeartbeat = p == "heartbeat" || p == "h";
  if (!(isSwitch || isTemp || isPir || isRelay || isCommand || isHeartbeat)) { error = "Nepoznam prikaz '" + p + "', napis pomoc"; return false; }

  long node, n;
  if (a.size() < 2 || !parseNumber(a[1], 1, 15, node)) { error = "Uzol musi byt cislo 1-15"; return false; }
  const size_t maxWords = (isSwitch || isTemp) ? 4 : 3;
  if (a.size() > maxWords) { error = "Prilis vela hodnot, napis pomoc"; return false; }

  if (isHeartbeat) {
    // Tri cisla verzie firmveru, hlavna doska ich ukaze v HA ako Firmware
    const std::string version = a.size() > 2 ? a[2] : "1.0.0";
    unsigned v[3];
    char extra;
    if (version.find_first_not_of("0123456789.") != std::string::npos ||
        sscanf(version.c_str(), "%3u.%3u.%3u%c", &v[0], &v[1], &v[2], &extra) != 3 || v[0] > 255 || v[1] > 255 || v[2] > 255) {
      error = "Verzia musi byt v tvare 1.2.0";
      return false;
    }
    s.id = 0x700 + node;
    s.length = 3;
    for (int i = 0; i < 3; i++) s.data[i] = (uint8_t) v[i];
    return true;
  }
  if (a.size() < 3) { error = "Chyba hodnota, napis pomoc"; return false; }

  if (isSwitch) {
    const std::string action = a.size() > 3 ? a[3] : "press";
    int k = action == "press" || action == "1" ? 1 : action == "double_press" || action == "2" ? 2 : action == "hold" || action == "3" ? 3 : 0;
    if (!parseNumber(a[2], 1, 4, n)) { error = "Tlacidlo musi byt 1-4"; return false; }
    if (!k) { error = "Akcia musi byt press, double_press alebo hold"; return false; }
    s.id = 0x100 + node;
    s.length = 2;
    s.data[0] = (uint8_t) n;
    s.data[1] = (uint8_t) k;
  } else if (isTemp) {
    std::string t = a[2];
    for (char &c : t) if (c == ',') c = '.';
    char *end;
    double deg = strtod(t.c_str(), &end);
    if (*end != 0 || !(deg >= -55 && deg <= 125)) { error = "Teplota musi byt cislo -55 az 125"; return false; }
    int16_t x = (int16_t) lround(deg * 100);       // 21.5 -> 2150, dva bajty
    s.id = 0x200 + node;
    s.length = 2;
    s.data[0] = (uint8_t) ((uint16_t) x >> 8);    // horny bajt ide prvy
    s.data[1] = (uint8_t) (x & 0xFF);
    if (a.size() >= 4) {                          // volitelna vlhkost v %
      std::string h = a[3];
      for (char &c : h) if (c == ',') c = '.';
      double hum = strtod(h.c_str(), &end);
      if (*end != 0 || !(hum >= 0 && hum <= 100)) { error = "Vlhkost musi byt cislo 0 az 100"; return false; }
      uint16_t y = (uint16_t) lround(hum * 100);   // 45.2 -> 4520
      s.length = 4;
      s.data[2] = (uint8_t) (y >> 8);
      s.data[3] = (uint8_t) (y & 0xFF);
    }
  } else if (isPir) {
    if (a[2] != "pohyb" && a[2] != "klud" && a[2] != "1" && a[2] != "0") { error = "Napis pohyb alebo klud"; return false; }
    s.id = 0x300 + node;
    s.length = 1;
    s.data[0] = a[2] == "pohyb" || a[2] == "1";
  } else {
    const bool on = a[2] == "on" || a[2] == "1";
    if (!on && a[2] != "off" && a[2] != "0") { error = "Napis on alebo off"; return false; }
    s.id = (isCommand ? 0x400 : 0x500) + node;
    s.length = 2;
    s.data[0] = 1;                                // kanal, rele modul ma zatial len jeden
    s.data[1] = on;
  }
  return true;
}

// Sprava ako citatelny text, napr. "0x101 [01 01]  vypinac 1: tlacidlo 1 press"
inline std::string describeMessage(const CanMessage &s) {
  char b[64];
  snprintf(b, sizeof b, "0x%03X [", (unsigned) s.id);
  std::string v = b;
  for (int i = 0; i < s.length; i++) {
    snprintf(b, sizeof b, i ? " %02X" : "%02X", s.data[i]);
    v += b;
  }
  v += "]";
  const unsigned node = s.id & 0xFF, type = s.id >> 8;
  static const char *const actions[] = {"press", "double_press", "hold"};
  b[0] = 0;
  if (type == 1 && s.length >= 2 && s.data[1] >= 1 && s.data[1] <= 3)
    snprintf(b, sizeof b, "  vypinac %u: tlacidlo %u %s", node, s.data[0], actions[s.data[1] - 1]);
  else if (type == 2 && s.length >= 4)
    snprintf(b, sizeof b, "  teplota %u: %.2f C, vlhkost %.2f %%", node, (int16_t) ((s.data[0] << 8) | s.data[1]) / 100.0,
             (uint16_t) ((s.data[2] << 8) | s.data[3]) / 100.0);
  else if (type == 2 && s.length >= 2)
    snprintf(b, sizeof b, "  teplota %u: %.2f C", node, (int16_t) ((s.data[0] << 8) | s.data[1]) / 100.0);
  else if (type == 3 && s.length >= 1)
    snprintf(b, sizeof b, "  pir %u: %s", node, s.data[0] ? "pohyb" : "klud");
  else if ((type == 4 || type == 5) && s.length >= 2)
    snprintf(b, sizeof b, "  %s %u: kanal %u %s", type == 4 ? "prikaz pre rele" : "stav rele", node, s.data[0], s.data[1] ? "on" : "off");
  else if (type == 7 && s.length >= 3)
    snprintf(b, sizeof b, "  heartbeat %u: verzia %u.%u.%u", node, s.data[0], s.data[1], s.data[2]);
  else if (type == 7)
    snprintf(b, sizeof b, "  heartbeat %u", node);
  return v + b;
}
