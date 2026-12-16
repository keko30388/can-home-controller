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

- **Doska uzla (`node/pcb/`) – v1.0 OBJEDNANÁ 16. 12. 2026 (JLCPCB, 5 ks osadených).** 47 × 47 mm, 2 vrstvy, všetkých 39 dielov
  navrchu, všetko spojené, ERC aj DRC 0 chýb (16. 12. 2026). Na spodku je verzia, dátum a podpis.
  Pri CN1 je v doske **výrez** 15,75 × 10,3 mm: zástrčka 15EDGK siaha ~3,3 mm pod povrch dosky, nad doskou by sa
  nedala zasunúť. Výrez nezapĺňať; zástrčka trčí ~1,7 mm pod spodok dosky (v krabici nechať medzeru). 
  **Diery M3** (3,2 mm, len v doske, nie v schéme) od ľavého dolného rohu obrysu: H1 42,125 × 43,05 mm, H2 3,325 × 5,1 mm;
  pri H2 hlava max. 5,5 mm bez podložky (vedľa je D1).
  Release `node-pcb-v1.0` (commit `264bea6`) obsahuje presne tie súbory, ktoré išli do výroby. **Verziu 1.0 už nemeniť**,
  každá ďalšia zmena = v1.1 aj v potlači na doske.
  **Ďalej:** po doručení otestovať, až potom objednať väčšiu sériu (20–30 ks): 1. napájanie (4,9 V a 3,3 V),
  2. firmvér cez USB a WiFi, 3. CAN s hlavnou doskou a viacerými uzlami, 4. zástrčka vo výreze a krabička, 5. tlačidlá,
  SHT4x, PIR, deň behu. Relé nedávať na GPIO21 (výpisy pri štarte).
  **Zástrčky k CN1 (zvlášť):** skrutková 15EDGK-3.5-04P-14-00A(H) – LCSC C7603432, TME 15EDGK-3.5/4P. Pružinová 1×4 je
  15EDGKN-3.5-04P (TME, max. 1 mm², rozmery neoverené). **Nesedia:** 15EDGKNH (dva rady), 15EDGKNM (uška).
  **Nová objednávka v JLCPCB:** povrch LeadFree HASL (predvolené OSP blokuje Economic), Economic, vrchná strana, Tooling
  holes „Added by JLCPCB“, Mark on PCB „Remove Mark“ (text `JLCJLCJLCJLC` sa už nepoužíva).
- **Nápady na dosku uzla v1.1 (nerozhodnuté, robiť až po teste v1.0 a všetko naraz):**
  - JP1 (zakončenie 120 Ω) bez spájkovačky – namiesto spájkovacej prepojky buď pin header 2,54 mm s jumperom
    (nápad majiteľa; 3-pinový, aby sa dal jumper odložiť), alebo nízky SMD DIP prepínač s 1 pozíciou (vie ho osadiť
    JLCPCB). Pred výberom overiť výšku v krabici. Do potlače pridať `120R ON/OFF`.
- **Poznámky k doske a Quilteru (na ďalšiu verziu):**
  - DRC: `kicad-cli pcb drc --schematic-parity` (na Windows `S:\softwares\KiCad\bin\kicad-cli.exe`).
  - Quilter: stackup JLCPCB 2 vrstvy 6/6 mil (preto sú pravidlá projektu 0,15 mm), diferenciálne páry zmazať
    (inak padne na impedančný profil), bez regiónov, rozostup 0,254 mm.
  - „Single-sided“ je len filter, diely aj tak dá naspodok. Spoľahlivé je rozmiestniť všetko v KiCade vnútri
    obrysu a nechať Quilter robiť len cesty (diely vnútri obrysu nehýbe, zámok netreba).
  - Texty v potlači **vo footprinte** ráta do veľkosti dielu a `${REFERENCE}` číta doslova (10 mm široké) →
    na označenie používať pole Reference. Texty mimo footprintu nevidí.
  - Šírky treba zadať aj sieťam bez názvu: CN1→F1, F1→D1, U1→L1 (teraz 0,6 mm).
  - Pri konektoroch vždy pozrieť výkres **zástrčky**, nielen svorky (výška a kam siaha oproti doske).
  - Označenie (Reference) nemeniť, inak nesedí so schémou. Description v schéme prepisuje text v doske.
- Ethernet na hlavnej doske ešte nebol otestovaný – pri skúšaní na stole nebol
  zapojený kábel, doska bežala na záložnej WiFi (to je správne správanie). Po zapojení
  overiť: LED zelená, v HA „IP adresa Ethernet“; ak nie: LED na RJ45, port/VLAN/DHCP,
  log `[C][ethernet]`.
- Možné rozšírenia: viackanálový relé modul (bajt „kanál“ je pripravený), využitie
  vstupov DI1–8 (napr. senzor zatopenia), spätná väzba LED na vypínače, entita
  „naposledy videný“ pri uzloch.
