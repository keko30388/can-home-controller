# CLAUDE.md – kontext pre Clauda

Tento súbor je pre AI asistenta (Claude), ktorý bude na projekte pokračovať.
Ľudský popis projektu je v [README.md](README.md). Tu sú rozhodnutia, dôvody,
pasce, na ktoré sme už narazili, a spôsob práce s majiteľom.

## O projekte v skratke

Smart byt riadený cez **Home Assistant**. Svetlá spínajú relé v rozvádzači,
nástenné vypínače a senzory sú na **CAN zbernici**. Všetko je v **ESPHome**.

- **Hlavná doska** (`main-board/`): Waveshare ESP32-S3-ETH-8DI-8RO-C v rozvádzači.
  Jediné zariadenie pripojené do HA (Ethernet, záloha WiFi). 8 relé na svetlá,
  CAN, bzučiak (siréna), RTC, stavová WS2812 LED.
- **CAN uzly** (`node/`): vlastná doska s ESP32-C3-WROOM-02-N4, CAN transceiver
  odolný voči 24 V, napájanie 24 V, odnímateľné 3,5 mm svorkovnice. Navrhnutá
  v KiCade na osadenie v JLCPCB. Jedna univerzálna doska pre vypínač / teplotu / PIR /
  relé. GPIO sa vyberajú až pri zapájaní (sú voľné), preto sú piny vo `vars`.
  CAN je na doske napevno: TX = GPIO7, RX = GPIO6. KiCad návrh je v `node/pcb/`.
- **CAN tester** (`tester/`): PlatformIO, ESP32-S3 + CAN modul, posiela správy ako
  uzly, ovládaný z PC (web/USB). Vznikol v inom chate.
- Konfigurácia sa nasadzuje v **5 rôznych inštaláciách HA**. Preto je spoločný kód
  na GitHube (remote packages) a v každom HA je len krátky lokálny súbor
  (`main-board/example.yaml`, `node/example-node.yaml`).

## CAN protokol (záväzný, zmeny len so súhlasom)

125 kbit/s, 11-bitové ID `0xTNN` (T = typ, NN = uzol 1–15). Kontrolér má ID `0x010`.

| ID | smer | dáta |
|---|---|---|
| 0x1NN | uzol→doska | [tlačidlo 1–4, akcia 1=press 2=double_press 3=hold] |
| 0x2NN | uzol→doska | [int16 °C×100 BE][uint16 %RH×100 BE] (vlhkosť voliteľná) |
| 0x3NN | uzol→doska | [0/1] PIR |
| 0x4NN | doska→uzol | [kanál=1, 0/1] príkaz relé modulu |
| 0x5NN | uzol→doska | [kanál=1, 0/1] skutočný stav relé |
| 0x6NN | doska→uzol | [príkaz 1 = zapni WiFi, minúty] servis |
| 0x7NN | uzol→doska | [major, minor, patch] heartbeat po štarte a každú minútu |

Uzol je online, ak prišla akákoľvek správa za `node_timeout_ms` (predvolene 180 s).
Pri zmene protokolu treba upraviť: šablóny v `main-board/can/`, časti v `node/parts/`,
`tester/include/protocol.h` (+ `page.h`, `tester/README.md`) a README.

## Architektúra konfigurácie

- `main-board/main-board.yaml` – spoločný kód dosky (bez `name`, `api` kľúča, `ota`, `wifi`).
- `main-board/can/can-*.yaml` – šablóny uzlov na strane dosky. Každá:
  - pridá sub-device `node_${node}` s `relation: via`,
  - pridá handler cez `canbus: - id: !extend can_bus` s `can_id: ${node}`, `can_id_mask: 0x0FF`,
  - entity majú krátke mená („Teplota“) + `device_id`.
- `node/node-base.yaml` + `node/parts/*.yaml` – firmvér uzla skladaný z častí.
- Lokálne súbory v HA obsahujú: `substitutions`, `packages` (url GitHubu, `refresh: 0s`),
  `esphome: name`, `api` kľúč, `ota`, `wifi` (+ `network: priority` pri hlavnej doske).
  `!secret` dávame **len do lokálnych súborov**, nie do remote packages.

## Dôležité rozhodnutia a prečo

- **Priame prepojenie tlačidlo→relé** (`relay_btnX`) beží v hlavnej doske, aby svetlá
  fungovali bez HA. Platí len pre `press`; `double_press`/`hold` idú len do HA.
  Hlavný vypínač: switch „Lokálne ovládanie relé“.
- **Relé modul na CAN** nie je optimistic – stav v HA sa mení až po potvrdení `0x5NN`.
- **WiFi na uzloch** len na OTA/logy. `wifi_always_on` per uzol: `true` = stále, `false` =
  zapne ju servisný príkaz z HA (tlačidlo „Zapnúť WiFi na update“) na 10 min.
  Dôvod: WiFi ohrieva ESP a skresľuje teplotu vo vypínači. Uzol má `api` len kvôli logom
  (`reboot_timeout: 0s`), v HA sa „objavený“ uzol ignoruje.
- **Teplotný senzor**: SHT40/41 (teplota + vlhkosť). Na PCB na okraji, so slotom, bez GND
  pod senzorom, ďaleko od ESP a meniča.
- **Stavová LED** len čisté farby R/G/B + blikanie (zmiešané farby sa na tej LED rozpadajú).
  CAN aktivitu neukazuje – doska má vlastné TX/RX LED.
- **Hlavná doska: Ethernet + záložná WiFi** cez `network: priority` (vyžaduje ESPHome ≥ 2026.8).
- **Uzly ako sub-devices** v HA (vlastné kolónky v HA vytvoriť nejde, toto je náhrada).
- **Identifikátory po anglicky:** názvy súborov a priečinkov, premenné, `id`, substitutions, vars,
  skripty, akcie (`btn1_press`…), C++ premenné v testeri (od verzie 2.0.0, majiteľ to tak chce
  vždy). Po slovensky zostávajú: komentáre, README, názvy entít v HA (`name:`), texty v logoch
  a textové príkazy testera (`vypinac`, `teplota`…).
- 8 relé stačí (4 stropy + závesné nad barom); žalúzie, radiátor a ventilátor sa na
  túto dosku nerátajú. Väčšina svetiel sú Hue → ich relé `ALWAYS_ON`.
- Repo je verejné; žiadne tajomstvá (chráni `.gitignore`), názvy miestností sú len lokálne.

## ESPHome pasce, na ktoré sme už narazili

- Niektoré akcie/podmienky **neprijímajú skrátený zápis** `akcia: id`, treba
  `akcia:` + `id: …` na novom riadku: `rtttl.stop`, `rtttl.is_playing`,
  `pcf85063.read_time`, `pcf85063.write_time`. (`script.execute: x`, `switch.is_on: x` ide.)
- Template switch: `turn_on_action` beží **pred** zmenou stavu → skript, ktorý testuje
  `switch.is_on`, hneď skončí. Použi `on_turn_on` / `on_turn_off`.
- `globals` s `std::array`: `initial_value: "{}"` je nejednoznačné → píš
  `"std::array<uint32_t, 16>{}"`.
- V packages sa položky zoznamu s rovnakým `id` **nespájajú** – na rozšírenie treba `!extend`.
- Sub-device (`esphome: devices:`) vyžaduje `relation: via | child`.
- `rgb_order` je zastarané → `channel_colors` (odstránenie v 2027.3).
- GPIO46 (bzučiak) je strapping pin → `ignore_strapping_warning: true`.
- Validácia (Validate) nekontroluje C++ v lambdách – chyby v nich vyskočia až pri kompilácii.
- Remote package `refresh: 0s`, inak ESPHome drží starú verziu až deň.

## Ako pracovať s majiteľom (Kevin, GitHub keko30388)

- Komunikácia **po slovensky**, neformálne.
- Pri viackrokových úlohách **jeden krok naraz** a počkať, či je hotový.
- Kód **vysvetľovať** (čo robí, prečo, ako) – učí sa; vysvetľovať jednoducho, bez
  zbytočných binárnych detailov, s analógiami.
- **Nemeniť veci, o ktoré nežiadal**, bez opýtania (napr. nenahrádzať premenné, nemeniť
  predvolené hodnoty potichu). Navrhnúť, opýtať sa, potom spraviť.
- Odkazy na produkty len zo **slovenských obchodov**.
- **Pri každej zmene kódu hlavnej dosky zvýš `fw_version` v `main-board/main-board.yaml`
  a rovnaké číslo zapíš do `VERSION`** (semver: patch oprava, minor funkcia, major
  zmena vyžadujúca úpravu lokálnych súborov). Pri zmene firmvéru uzlov zvýš `fw_version`
  v `node/node-base.yaml`. Doska porovnáva svoju verziu s `VERSION` na GitHube.
- Zmeny robiť priamo v repozitári, commit správy po slovensky, push na `main`.
  **README aktualizovať spolu s kódom** – má byť zrozumiteľné aj po 10 rokoch.
- Pred pushom `git fetch` – v repozitári môže pracovať aj iný chat (napr. tester).
- Kontrola: YAML parsovať, C++ testera skúsiť skompilovať (`g++ -std=c++17 -I tester/include`).
  ESPHome kompiláciu tu spustiť nevieme – chyby posiela majiteľ z HA.

## Otvorené veci

- **Doska uzla (`node/pcb/`) – rozpracovaná.** Pevne umiestnené: U4 (hore, anténa pri okraji),
  CN1 (dole), J2/J3 (vľavo). Zvyšok rozmiestňuje a ťahá **Quilter** (job „CAN-node-v1“, spustený
  „Run Full Layout“ 16. 12. 2026). Nastavenia v Quilteri: stackup JLCPCB 2 vrstvy 6/6 mil, diferenciálne
  páry (CAN, USB) **zmazané** (inak job padne na chýbajúci impedančný profil), Floorplanner bez regiónov
  (s regiónmi hlásil „No floorplan satisfies all hard constraints“), šírky ciest +24V 0,4 / +5V 0,5 /
  +3.3V 0,5 / GND 0,5 / USB_5V 0,4 mm. Quilter nevidí texty v potlači – popisy pinov J2/J3 sú preto pri
  okraji; popisy CN1/J1 sú vo footprinte (hýbu sa so súčiastkou). Označenie (Reference) v doske nemeniť,
  inak nesedí so schémou – na popis použiť text. DRC sa dá spustiť cez `kicad-cli pcb drc --schematic-parity`
  (na Windows `S:\softwares\KiCad\bin\kicad-cli.exe`). Ďalej: skontrolovať výsledok Quiltera (anténa,
  tlačidlá dostupné, všetko na vrchnej strane), DRC, potom Gerber/BOM/CPL pre JLCPCB.
  Stav 16. 12.: prvý Full Layout (snapshot 8, 100 % spojené, DRC v Quilteri OK) dal časť súčiastok
  na spodnú stranu. Prepínač „single-sided“ (1 vrstva) je len preferencia; región cez celú dosku
  hlásil „no shape and side satisfies capacity…“ – v regióne boli aj pevné U4/CN1/J2/J3 a presahoval
  dosku; ďalší pokus: región len s neumiestnenými súčiastkami, celý vnútri dosky, rozostup 0,254 mm.
  Plochou sa to zmestí (súčiastky ~410 mm², voľné ~1300 mm²). Doska má 47 × 47 mm.
  **Rozhodnuté (16. 12.) – menšie diely:** D1, D3 SS34/SMA (C8678) → **B5819W SOD-123 (C8598, Basic)**;
  D2 SMBJ24CA/SMB (C113995) → **SMAJ24CA SMA (C113963)**; F1 1812 60 V (C269125) → **BSMD1206-020-30V
  1206 (C883118)**; D2 a F1 boli aj predtým Extended, takže bez príplatku. Pridaný PWR_FLAG na USB_5V.
  Symboly stiahnuté cez easyeda2kicad do projektovej knižnice (commit a7b67cb), schéma a doska
  s výmenou sú pushnuté (pracovná kópia na Linuxe: ~/Documents/github/can-home-controller).
  Quilter job „CAN-node-v4“ (ešte so starými dielmi): 100 % routed, DRC OK, ale F1, D3 a 1–2 kondenzátory
  zospodu. Plán: nový job s menšími dielmi (1 vrstva, rozostup 0,254 mm, bez regiónov, bez diff. párov,
  šírky +24V/USB_5V 0,4, ostatné 0,5 mm). Ak ešte niečo ostane zospodu: stiahnuť výsledok, v KiCade
  preklopiť na vrch (F), zamknúť všetko a v Quilteri nechať len routing.
  Zástrčka k CN1 sa kupuje zvlášť (nie cez BOM JLCPCB): 15EDGK-3.5-04P-14-00A(H) C7603432 (skrutková)
  alebo 15EDGKNH-3.5-04P-14-00A(H) C7603448 (pružinová).
  BOM pre JLCPCB: stĺpce Designator, Comment, Footprint, LCSC Part # (Symbol Fields Table → Export
  alebo plugin Fabrication Toolkit); CPL až z finálnej dosky.
  **Pred exportom Gerberov nezabudnúť pridať do potlače:** označenie verzie dosky a text `JLCJLCJLCJLC`
  (JLCPCB naň vytlačí číslo objednávky; pri objednávke zvoliť umiestnenie čísla „Specify Position“).
  Pridať až do dosky stiahnutej z Quiltera, ideálne na spodnú stranu (B.Silkscreen).
  **Pri objednávke dosky nezabudnúť pridať aj zástrčku k CN1** (protikus, nie je v BOM): C7603432 (skrutková)
  alebo C7603448 (pružinová), 1 ks na každú dosku + rezerva.
  Stav 16. 12. 11:30: v Quilteri beží nový job len na cesty – všetkých 39 dielov vopred rozmiestnených
  na vrchnej strane (vstupná doska: `~/Downloads/CAN-node-top-placed/` na Linuxe, v repozitári ešte nie je).
- Ethernet na hlavnej doske ešte nebol otestovaný – pri skúšaní na stole nebol
  zapojený kábel, doska bežala na záložnej WiFi (to je správne správanie). Po zapojení
  overiť: LED zelená, v HA „IP adresa Ethernet“; ak nie: LED na RJ45, port/VLAN/DHCP,
  log `[C][ethernet]`.
- Možné rozšírenia: viackanálový relé modul (bajt „kanál“ je pripravený), využitie
  vstupov DI1–8 (napr. senzor zatopenia), spätná väzba LED na vypínače, entita
  „naposledy videný“ pri uzloch.
