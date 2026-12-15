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

struct CanSprava {
  uint32_t id = 0;
  uint8_t dlzka = 0;
  uint8_t data[8] = {0};
};

static const char *const POMOC =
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
inline bool cislo(const std::string &s, long min, long max, long &von, int zaklad = 10) {
  if (s.empty() || !isxdigit((unsigned char) s[0])) return false;
  char *koniec;
  von = strtol(s.c_str(), &koniec, zaklad);
  return *koniec == 0 && von >= min && von <= max;
}

// Vrati true a naplni spravu, alebo false a naplni text chyby.
inline bool prelozPrikaz(std::string riadok, CanSprava &s, std::string &chyba) {
  for (char &c : riadok) c = (char) tolower((unsigned char) c);
  std::istringstream vstup(riadok);
  std::vector<std::string> a;
  for (std::string slovo; vstup >> slovo;) a.push_back(slovo);
  s = CanSprava();
  if (a.empty()) { chyba = "Prazdny prikaz"; return false; }
  const std::string &p = a[0];

  if (p == "raw") {
    long id, b;
    if (a.size() < 2 || !cislo(a[1], 0, 0x7FF, id, 16)) { chyba = "ID musi byt hex 000-7FF, napr. raw 101 01 01"; return false; }
    if (a.size() > 10) { chyba = "CAN sprava ma najviac 8 bajtov"; return false; }
    s.id = id;
    for (size_t i = 2; i < a.size(); i++) {
      if (!cislo(a[i], 0, 0xFF, b, 16)) { chyba = "Zly bajt '" + a[i] + "', ma byt hex 00-FF"; return false; }
      s.data[s.dlzka++] = (uint8_t) b;
    }
    return true;
  }

  const bool vyp = p == "vypinac" || p == "v", tep = p == "teplota" || p == "t", pir = p == "pir" || p == "p",
             rel = p == "rele" || p == "r", pri = p == "prikaz" || p == "c", hb = p == "heartbeat" || p == "h";
  if (!(vyp || tep || pir || rel || pri || hb)) { chyba = "Nepoznam prikaz '" + p + "', napis pomoc"; return false; }

  long uzol, n;
  if (a.size() < 2 || !cislo(a[1], 1, 15, uzol)) { chyba = "Uzol musi byt cislo 1-15"; return false; }
  const size_t maxSlov = (vyp || tep) ? 4 : 3;
  if (a.size() > maxSlov) { chyba = "Prilis vela hodnot, napis pomoc"; return false; }

  if (hb) {
    // Tri cisla verzie firmveru, hlavna doska ich ukaze v HA ako Firmware
    const std::string verzia = a.size() > 2 ? a[2] : "1.0.0";
    unsigned v[3];
    char navyse;
    if (verzia.find_first_not_of("0123456789.") != std::string::npos ||
        sscanf(verzia.c_str(), "%3u.%3u.%3u%c", &v[0], &v[1], &v[2], &navyse) != 3 || v[0] > 255 || v[1] > 255 || v[2] > 255) {
      chyba = "Verzia musi byt v tvare 1.2.0";
      return false;
    }
    s.id = 0x700 + uzol;
    s.dlzka = 3;
    for (int i = 0; i < 3; i++) s.data[i] = (uint8_t) v[i];
    return true;
  }
  if (a.size() < 3) { chyba = "Chyba hodnota, napis pomoc"; return false; }

  if (vyp) {
    const std::string akcia = a.size() > 3 ? a[3] : "press";
    int k = akcia == "press" || akcia == "1" ? 1 : akcia == "double_press" || akcia == "2" ? 2 : akcia == "hold" || akcia == "3" ? 3 : 0;
    if (!cislo(a[2], 1, 4, n)) { chyba = "Tlacidlo musi byt 1-4"; return false; }
    if (!k) { chyba = "Akcia musi byt press, double_press alebo hold"; return false; }
    s.id = 0x100 + uzol;
    s.dlzka = 2;
    s.data[0] = (uint8_t) n;
    s.data[1] = (uint8_t) k;
  } else if (tep) {
    std::string t = a[2];
    for (char &c : t) if (c == ',') c = '.';
    char *koniec;
    double st = strtod(t.c_str(), &koniec);
    if (*koniec != 0 || !(st >= -55 && st <= 125)) { chyba = "Teplota musi byt cislo -55 az 125"; return false; }
    int16_t x = (int16_t) lround(st * 100);       // 21.5 -> 2150, dva bajty
    s.id = 0x200 + uzol;
    s.dlzka = 2;
    s.data[0] = (uint8_t) ((uint16_t) x >> 8);    // horny bajt ide prvy
    s.data[1] = (uint8_t) (x & 0xFF);
    if (a.size() >= 4) {                          // volitelna vlhkost v %
      std::string h = a[3];
      for (char &c : h) if (c == ',') c = '.';
      double vl = strtod(h.c_str(), &koniec);
      if (*koniec != 0 || !(vl >= 0 && vl <= 100)) { chyba = "Vlhkost musi byt cislo 0 az 100"; return false; }
      uint16_t y = (uint16_t) lround(vl * 100);   // 45.2 -> 4520
      s.dlzka = 4;
      s.data[2] = (uint8_t) (y >> 8);
      s.data[3] = (uint8_t) (y & 0xFF);
    }
  } else if (pir) {
    if (a[2] != "pohyb" && a[2] != "klud" && a[2] != "1" && a[2] != "0") { chyba = "Napis pohyb alebo klud"; return false; }
    s.id = 0x300 + uzol;
    s.dlzka = 1;
    s.data[0] = a[2] == "pohyb" || a[2] == "1";
  } else {
    const bool on = a[2] == "on" || a[2] == "1";
    if (!on && a[2] != "off" && a[2] != "0") { chyba = "Napis on alebo off"; return false; }
    s.id = (pri ? 0x400 : 0x500) + uzol;
    s.dlzka = 2;
    s.data[0] = 1;                                // kanal, rele modul ma zatial len jeden
    s.data[1] = on;
  }
  return true;
}

// Sprava ako citatelny text, napr. "0x101 [01 01]  vypinac 1: tlacidlo 1 press"
inline std::string popisSpravy(const CanSprava &s) {
  char b[64];
  snprintf(b, sizeof b, "0x%03X [", (unsigned) s.id);
  std::string v = b;
  for (int i = 0; i < s.dlzka; i++) {
    snprintf(b, sizeof b, i ? " %02X" : "%02X", s.data[i]);
    v += b;
  }
  v += "]";
  const unsigned uzol = s.id & 0xFF, typ = s.id >> 8;
  static const char *const akcie[] = {"press", "double_press", "hold"};
  b[0] = 0;
  if (typ == 1 && s.dlzka >= 2 && s.data[1] >= 1 && s.data[1] <= 3)
    snprintf(b, sizeof b, "  vypinac %u: tlacidlo %u %s", uzol, s.data[0], akcie[s.data[1] - 1]);
  else if (typ == 2 && s.dlzka >= 4)
    snprintf(b, sizeof b, "  teplota %u: %.2f C, vlhkost %.2f %%", uzol, (int16_t) ((s.data[0] << 8) | s.data[1]) / 100.0,
             (uint16_t) ((s.data[2] << 8) | s.data[3]) / 100.0);
  else if (typ == 2 && s.dlzka >= 2)
    snprintf(b, sizeof b, "  teplota %u: %.2f C", uzol, (int16_t) ((s.data[0] << 8) | s.data[1]) / 100.0);
  else if (typ == 3 && s.dlzka >= 1)
    snprintf(b, sizeof b, "  pir %u: %s", uzol, s.data[0] ? "pohyb" : "klud");
  else if ((typ == 4 || typ == 5) && s.dlzka >= 2)
    snprintf(b, sizeof b, "  %s %u: kanal %u %s", typ == 4 ? "prikaz pre rele" : "stav rele", uzol, s.data[0], s.data[1] ? "on" : "off");
  else if (typ == 7 && s.dlzka >= 3)
    snprintf(b, sizeof b, "  heartbeat %u: verzia %u.%u.%u", uzol, s.data[0], s.data[1], s.data[2]);
  else if (typ == 7)
    snprintf(b, sizeof b, "  heartbeat %u", uzol);
  return v + b;
}
