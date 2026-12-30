# can-home-controller

ESPHome konfigurácie pre smart domácnosť riadenú cez CAN zbernicu a Home Assistant.

| Priečinok | Zariadenie |
|---|---|
| [`main-board/`](main-board/) | Hlavný kontrolér v rozvádzači: 8× relé na svetlá, CAN zbernica pre vypínače a senzory |
| [`tester/`](tester/) | CAN tester: z PC posiela na zbernicu správy ako vypínač, PIR alebo relé modul |
| [`node/`](node/) | Firmvér CAN uzlov (ESP32-C3) – vypínače, PIR, relé moduly |

---

## Ako to celé funguje (prehľad)

```
                       Home Assistant
                            ▲
                            │ Ethernet (záloha: WiFi), ESPHome API
                            │
   ┌────────────────────────┴─────────────────────────┐
   │  HLAVNÁ DOSKA v rozvádzači  (main-board)          │
   │  Waveshare ESP32-S3-ETH-8DI-8RO-C                 │
   │  8× relé → stropné svetlá                         │
   └────────────────────────┬─────────────────────────┘
                            │ CAN zbernica, 125 kbit/s, + napájanie 24 V
        ┌───────────────────┼───────────────────┬───────────────┐
        ▼                   ▼                   ▼               ▼
   UZOL 1             UZOL 2              UZOL 5          UZOL 6
   vypínač            vypínač             PIR             relé modul
   (ESP32-C3)         (ESP32-C3)          (ESP32-C3)      (ESP32-C3)
```

- **Hlavná doska** je jediné zariadenie pripojené do Home Assistantu. Všetko z CAN uzlov
  ide do HA cez ňu, každý uzol sa v HA ukáže ako samostatné zariadenie pod hlavnou doskou.
- **Uzly** (vypínače, PIR, relé moduly) sú malé dosky s ESP32-C3 v krabiciach v stene.
  S hlavnou doskou sa rozprávajú len cez **CAN**, káblom. WiFi majú len na nahranie nového firmvéru.
- **Priame prepojenia** tlačidlo → relé bežia priamo v hlavnej doske, takže svetlá z vypínačov
  fungujú aj keď HA, sieť alebo server nejde.

**Príklad: stlačíš tlačidlo 1 na vypínači v spálni (uzol 1)**

1. Uzol pošle na CAN správu `0x101` s dátami `[1, 1]` (tlačidlo 1, press).
2. Hlavná doska správu chytí. Ak má tlačidlo nastavené `relay_btn1: 1`, prepne relé 1 a svetlo sa zapne.
3. Zároveň pošle do HA udalosť `btn1_press` na zariadení „Spálňa“. Na tú môže reagovať automatizácia.

**Príklad: v HA zapneš relé modul v kuchyni (uzol 6)**

1. Hlavná doska pošle na CAN `0x406` s dátami `[1, 1]` (kanál 1, zapni).
2. Uzol 6 zopne relé a odpovie `0x506` `[1, 1]` (skutočne zapnuté).
3. Až podľa tejto odpovede sa prepínač v HA prepne. Keď uzol neodpovie, prepínač v HA sa vráti späť.

**Kde je aká konfigurácia**

| Čo | Kde | Kto to mení |
|---|---|---|
| spoločný kód (logika, piny dosky, CAN protokol) | tento GitHub repozitár | raz, platí pre všetky inštalácie |
| zoznam uzlov, názvy, prepojenia na relé, WiFi | lokálny súbor v ESPHome v každom HA (vzor `example.yaml`) | v každom HA zvlášť |
| heslá a kľúče | `secrets.yaml` v ESPHome v každom HA | nikdy nie na GitHube |

**Ako sa nahrá zmena:** v ESPHome v HA klikneš na zariadení *Install*. ESPHome si stiahne
aktuálny kód z GitHubu, skompiluje ho a nahrá do dosky cez sieť. Bez kliknutia sa nič nezmení.

---

## main-board

**Doska:** [Waveshare ESP32-S3-ETH-8DI-8RO-C](https://docs.waveshare.net/ESP32-S3-ETH-8DI-8RO-C/) (ESP32-S3-WROOM-1U-N16R8)

- Ethernet (W5500) so **záložnou WiFi**. Keď vypadne kábel, prevádzka prejde na WiFi a po obnovení sa vráti.
- **8× relé** (cez I/O expandér TCA9554) na svetlá
- **CAN zbernica** 125 kbit/s: tlačidlá, teplota a vlhkosť, PIR a relé moduly na nástenných uzloch
- **Priame prepojenie** tlačidlo → relé, ktoré funguje aj bez Home Assistantu
- **Siréna / bzučiak** s vlastnými melódiami (RTTTL)
- **RTC hodiny**, takže čas platí aj bez siete
- **Stavová RGB LED**

### Hardvér hlavnej dosky (piny)

| Funkcia | Čip | GPIO |
|---|---|---|
| Ethernet | W5500 (SPI) | CLK 15, MOSI 13, MISO 14, CS 16, INT 12 |
| Relé 1–8 | TCA9554 (I2C, adresa 0x20) | I2C SDA 42, SCL 41, relé = piny expandéra 0–7 |
| RTC hodiny | PCF85063 (I2C, adresa 0x51) | rovnaká I2C zbernica |
| CAN | izolovaný transceiver (TWAI) | TX 17, RX 18 |
| Bzučiak | pasívny | 46 (strapping pin, je to v poriadku) |
| Stavová LED | WS2812 | 38 |
| Vstupy DI1–DI8 | optočleny | 4–11 (zatiaľ nevyužité) |

Napájanie dosky 7–36 V DC. CAN má na doske prepínateľný 120 Ω zakončovací odpor (jumper).

### Stavová LED

| LED | Význam |
|---|---|
| 🟢 zelená svieti | Ethernet + Home Assistant OK |
| 🟢 zelená bliká | Ethernet OK, Home Assistant nepripojený |
| 🔵 modrá svieti | záložná WiFi + Home Assistant OK |
| 🔵 modrá bliká | záložná WiFi, Home Assistant nepripojený |
| 🔴 červená bliká | žiadna sieť |

Aktivitu na CAN zbernici ukazujú vlastné TX/RX LEDky dosky.

### Entity v Home Assistante

| Entita | Typ | Popis |
|---|---|---|
| Relé 1–8 | switch | svetlá |
| Siréna | switch | zapnutá = pípa dookola |
| Pípnutie | button | jedno krátke pípnutie |
| Lokálne ovládanie relé | switch (config) | zapína/vypína priame prepojenia tlačidlo → relé |
| Verzia firmvéru | diagnostika | verzia kódu nahratá v doske (aj na stránke zariadenia pri „Firmware“) |
| Najnovšia verzia na GitHube | diagnostika | obsah súboru `VERSION` z GitHubu, kontrola po štarte a každých 6 h |
| Aktualizácia dostupná | diagnostika | *Áno*, keď sa verzia na GitHube líši od verzie v doske → klikni *Install* |
| Skontrolovať aktualizáciu | button (diag.) | skontroluje GitHub hneď |
| IP adresa Ethernet / WiFi, WiFi sieť, WiFi signál, Uptime, Reštart | diagnostika | |

Každý **CAN uzol je v HA samostatné zariadenie** (sub-device) s názvom z `node_name`,
napojené na hlavnú dosku. Jeho entity sú pokope na jeho vlastnej stránke a
zariadeniu môžeš v HA priradiť aj miestnosť.

| Entita uzla | Typ | Popis |
|---|---|---|
| Tlačidlá | event | `btn1_press`, `btn1_double_press`, `btn1_hold` … `btn4_hold` |
| Teplota | sensor | teplota z vypínača |
| Vlhkosť | sensor | vlhkosť z vypínača |
| Pohyb | binary_sensor | PIR |
| Relé | switch | relé modul na CAN, stav potvrdzuje uzol |
| CAN online | binary_sensor (diag.) | uzol sa ozval v posledných 3 min |
| Firmware | text_sensor (diag.) | verzia firmvéru uzla z heartbeatu |
| Zapnúť WiFi na update | button (config) | uzol zapne WiFi na 10 min kvôli OTA updatu a logom |

Akcia `esphome.<device_name>_play_melody` s poľom `melody` prehrá ľubovoľnú RTTTL melódiu, napr. `beep:d=16,o=5,b=200:c6`.

---

## Inštalácia do Home Assistantu

1. V ESPHome dashboarde vytvor nové zariadenie.
2. Jeho obsah nahraď obsahom [`main-board/example.yaml`](main-board/example.yaml) a uprav riadky označené ✏️.
3. Do `/config/esphome/secrets.yaml` doplň hodnoty podľa [`secrets.example.yaml`](secrets.example.yaml).
4. Prvé nahratie urob cez **USB-C**, ďalšie už idú cez sieť (OTA).
5. Home Assistant zariadenie nájde sám (*Nastavenia → Zariadenia a služby → Objavené*).

Spoločný kód sa sťahuje z GitHubu pri každom *Install* (`refresh: 0s`). Zmena v repozitári sa teda do dosky dostane až vtedy, keď klikneš *Install*.

### Pridanie CAN uzla

**Uzol** je jedna malá doska na CAN zbernici, napr. vypínač v spálni alebo PIR na chodbe.
Každý uzol má svoje **číslo 1–15**, ktoré mu nastavíš v jeho firmvéri. Podľa neho hlavná
doska pozná, od koho správa prišla.

Uzly sa nastavujú v lokálnom súbore v HA, v sekcii `packages:`. **Jeden blok = jeden uzol:**

```yaml
  wall_switch_bedroom:               # ① ľubovoľný názov bloku (bez medzier, unikátny)
    url: https://github.com/keko30388/can-home-controller
    ref: main
    refresh: 0s
    files:
      - path: main-board/can/can-wall-switch.yaml   # ② typ uzla
        vars:
          node: 1                    # ③ číslo uzla – musí sedieť s firmvérom uzla
          node_name: "Spálňa"        # ④ názov zariadenia v HA
          relay_btn1: 1              # ⑤ press na tlačidle 1 prepne relé 1
          relay_btn2: 0              #    0 = tlačidlo nič neprepína, ide len do HA
          relay_btn3: 0
          relay_btn4: 0
```

Riadky `url`, `ref` a `refresh` sú vždy rovnaké.

| | Čo to je |
|---|---|
| ① | tvoja menovka bloku, nikde inde sa nezobrazuje |
| ② | typ uzla: `can-wall-switch.yaml` (tlačidlá + teplota a vlhkosť), `can-pir.yaml` alebo `can-relay.yaml`. PIR a relé majú vo `vars` len `node` a `node_name`. |
| ③ | ak firmvér uzla posiela ako uzol 3, tu musí byť `node: 3` |
| ④ | v HA vznikne zariadenie „Spálňa“ s entitami Tlačidlá, Teplota, Vlhkosť, CAN online… |
| ⑤ | **priame prepojenie** tlačidla na relé 1–8 hlavnej dosky |

**Priame prepojenie (`relay_btnX`)** prebieha priamo v hlavnej doske, bez Home Assistantu,
takže svetlo z vypínača funguje aj keď HA alebo sieť nejde.

- **press** prepne relé podľa `relay_btnX` (ak nie je 0) **a zároveň** pošle udalosť do HA
- **double_press** a **hold** idú vždy len do HA, tam si na ne spravíš automatizáciu
- všetky priame prepojenia naraz vypneš prepínačom **Lokálne ovládanie relé** v HA
- na tlačidlo s priradeným relé nerob v HA automatizáciu na `press`, relé by sa prepli dvakrát

**Pridanie uzla:** skopíruj blok, zmeň ①, ③, ④ (prípadne ⑤) a klikni *Install*.
**Odobratie uzla:** zmaž jeho blok a klikni *Install*. Jeho entity v HA zmiznú.

Entity v HA vzniknú len pre uzly uvedené v `packages:`.

---

## CAN protokol

- Rýchlosť **125 kbit/s**, štandardné 11-bitové ID
- **CAN ID = `0xTNN`**, kde **T** = typ správy, **NN** = číslo uzla (1–15)
- Kontrolér má vlastné ID `0x010`

| ID | Typ | Dáta |
|---|---|---|
| `0x1NN` | tlačidlo | `[0]` číslo tlačidla 1–4, `[1]` akcia: 1 = press, 2 = double_press, 3 = hold |
| `0x2NN` | teplota + vlhkosť | `[0..1]` teplota int16 big-endian, °C × 100 (2150 = 21,50 °C); `[2..3]` vlhkosť uint16 big-endian, % × 100 (4520 = 45,20 %), voliteľné |
| `0x3NN` | PIR | `[0]` 0 = kľud, 1 = pohyb |
| `0x4NN` | príkaz pre relé modul (kontrolér → uzol) | `[0]` kanál (1), `[1]` 0 = vypni, 1 = zapni |
| `0x5NN` | stav relé modulu (uzol → kontrolér) | `[0]` kanál (1), `[1]` 0 = vypnuté, 1 = zapnuté |
| `0x6NN` | servisný príkaz (kontrolér → uzol) | `[0]` príkaz: 1 = zapni WiFi, `[1]` počet minút |
| `0x7NN` | heartbeat (uzol → kontrolér) | `[0]` major, `[1]` minor, `[2]` patch – verzia firmvéru uzla (napr. `1 2 0` = 1.2.0) |

Okrem `0x4NN` a `0x6NN` posielajú všetky správy uzly. Relé modul po príkaze `0x4NN` zopne relé
a odpovie `0x5NN` so skutočným stavom. Stav posiela aj periodicky (raz za minútu), aby
HA vždy ukazoval realitu aj po reštarte kontroléra.

Uzol je **online**, ak od neho prišla akákoľvek správa v posledných 3 minútach.
**Každý uzol posiela heartbeat `0x7NN` hneď po štarte a potom raz za minútu.** Kontrolér z neho zobrazí verziu firmvéru uzla v HA (entita *Firmware*) a zároveň podľa neho vie, že uzol žije.

### Ako filtruje kontrolér

Každá šablóna uzla počúva s `can_id: <uzol>` a `can_id_mask: 0x0FF`, teda porovnáva len **číslo uzla** a typ správy si rozlíši v kóde. Jeden handler s maskou `0` chytá všetky správy pre log a sledovanie, či je uzol online.

---

## CAN uzly (firmvér)

Uzly bežia na **ESPHome** (ESP32-C3), ale do Home Assistantu sa **nepripájajú priamo** –
všetko ide cez CAN a hlavnú dosku. WiFi slúži len na update firmvéru (OTA) a logy.

- `wifi_always_on: "true"`: WiFi stále zapnutá, update a logy kedykoľvek (vhodné na ladenie, PIR, relé)
- `wifi_always_on: "false"`: WiFi vypnutá, takže presnejšia teplota (ESP neohrieva senzor) a nižšia spotreba.
  Na update stlač v HA pri uzle **Zapnúť WiFi na update**, uzol zapne WiFi na 10 minút a v ESPHome klikneš *Install*.

Keď HA uzol „objaví“ (kvôli logom má `api`), daj **Ignorovať**. Uzol nepatrí do HA ako samostatné zariadenie.

### Z čoho sa uzol skladá

Uzol = **základ** (`node/node-base.yaml`) + **časti** podľa toho, čo je na ňom pripojené.
Piny sa vyberajú až pri zapájaní a zadávajú sa vo `vars` v lokálnom súbore
(vzor: [`node/example-node.yaml`](node/example-node.yaml)).

| Časť | vars | Čo robí na CAN |
|---|---|---|
| [`button.yaml`](node/parts/button.yaml) | `number`, `pin` | pridaj raz za každé tlačidlo; posiela `0x1NN` press / double_press / hold |
| [`rocker.yaml`](node/parts/rocker.yaml) | `number`, `pin` | klasický kolískový vypínač namiesto tlačidla; každé prepnutie (hore aj dole) pošle `0x1NN` press, po štarte uzla nič |
| [`temperature-sht4x.yaml`](node/parts/temperature-sht4x.yaml) | `sda_pin`, `scl_pin` | posiela `0x2NN` s teplotou a vlhkosťou každú minútu |
| [`pir.yaml`](node/parts/pir.yaml) | `pin` | posiela `0x3NN` pri zmene a každú minútu |
| [`relay.yaml`](node/parts/relay.yaml) | `pin` | prijíma `0x4NN`, hlási `0x5NN` pri zmene a každú minútu |

Na hlavnej doske potom uzlu zodpovedá šablóna `can-wall-switch.yaml` (tlačidlá + teplota a vlhkosť),
`can-pir.yaml` alebo `can-relay.yaml`.

Na doske uzla je CAN napevno na **GPIO7 (TX) a GPIO6 (RX)**, tie nepoužívaj na nič iné.
Piny ESP32-C3, ktorým sa radšej vyhni: GPIO2, 8, 9 (strapping), GPIO18, 19 (USB), GPIO20, 21 (sériový port).

Pri každej zmene firmvéru uzla zvýš `fw_version` v [`node/node-base.yaml`](node/node-base.yaml). Verzia sa potom zobrazí v HA.

### Doska uzla (KiCad)

Návrh dosky je v [`node/pcb/`](node/pcb/) (KiCad 10, otvor `CAN.kicad_pro`). Stav: **v1.0 objednaná
16. 12. 2026** (výrobné súbory sú v release `node-pcb-v1.0`) (rozmiestnenie v KiCade, cesty z Quiltera, šírky a plocha GND doladené v KiCade).

Rozloženie dosky (47 × 47 mm, rohy zaoblené R8, všetky súčiastky hore):
ESP32-C3-WROOM-02 je hore v strede, anténa pri hornom okraji a pod ňou je zakázaná meď (zóna `ANT`).
Konektor CN1 je dole v strede, káble idú von spodným okrajom. Pod ním je v doske výrez, do ktorého
zapadne zástrčka (siaha nižšie ako povrch dosky, trčí asi 1,7 mm aj pod spodok – v krabici nechaj pod doskou 2–3 mm).
Dve diery na skrutky M3 (3,2 mm), merané od ľavého dolného rohu: 42,125 × 43,05 mm a 3,325 × 5,1 mm (tu hlava skrutky max. 5,5 mm, bez podložky).
J2 a J3 sú pri ľavom okraji, popisy pinov sú medzi pinmi a okrajom.

- **Napájanie:** 24 V zo zbernice → poistka PTC + dióda proti prepólovaniu + TVS →
  menič TPS560430 na 4,9 V → stabilizátor AMS1117 na 3,3 V.
- **CAN:** transceiver TCAN1044V (znesie aj 24 V na CAN vodičoch), zakončenie 120 Ω cez spájkovaciu prepojku JP1
  (spojiť len na prvom a poslednom uzle vedenia). ESP32: **CAN TX = GPIO7, CAN RX = GPIO6**.
- **Konektor zbernice CN1:** 4 piny, rozteč 3,5 mm, uhlový (DEGSON 15EDGRC, LCSC C7603438): `1 = 24 V, 2 = GND, 3 = CANH, 4 = CANL`
  (pri pohľade zhora zľava doprava, na doske popísané `24V GND H L`).
- **Plôšky (neosádzajú sa, 2,54 mm):**
  - J1 USB na nahrávanie: `1 = GND, 2 = D+, 3 = D-, 4 = 5 V`
  - J2 voľné GPIO: IO0, IO1, IO3, IO4, IO5, IO10, IO20, IO21
  - J3 napájanie senzorov (zhora): `1 = +3,3 V, 2 = +5 V, 3 = GND, 4 = GND`
- **Tlačidlá:** SW1 = RESET, SW2 = BOOT (IO9).
- **Knižnice** sú v projekte (`node/pcb/libs/`), takže projekt sa otvorí na hocijakom počítači.
  Diely pre JLCPCB (LCSC čísla) sú v poli *LCSC* pri súčiastkach a v `BOM.csv`.

## Keď niečo nejde

| Príznak | Čo skontrolovať |
|---|---|
| LED na hlavnej doske bliká červeno | nie je sieť: kábel, switch, WiFi heslo v `secrets.yaml` |
| LED svieti modro | beží na záložnej WiFi, Ethernet nemá spojenie: kábel, port na switchi, VLAN/DHCP |
| LED bliká zeleno alebo modro | sieť OK, ale HA sa nepripojil: beží HA? sedí API kľúč v `secrets.yaml`? |
| uzol je v HA „CAN online: Odpojené“ | uzol sa 3 minúty neozval: napájanie 24 V, CAN káble (CANH/CANL), zakončovacie odpory 120 Ω na oboch koncoch vedenia (medzi CANH a CANL pri vypnutom napájaní ~60 Ω) |
| žiadny uzol sa neozýva | hlavná doska: jumper 120 Ω, CAN rýchlosť musí byť všade 125 kbit/s; v logoch ESPHome hľadaj riadky `RX id=…` |
| tlačidlo nič nespraví | sedí `node` v HA s číslom vo firmvéri uzla? v logoch hlavnej dosky musí byť `RX id=0x1NN` |
| svetlo sa po stlačení zapne a hneď vypne | tlačidlo má aj `relay_btnX`, aj HA automatizáciu na `press`, nechaj len jedno |
| relé modul sa v HA nedá zapnúť (prepínač skočí späť) | uzol neposlal potvrdenie `0x5NN`: je online? |
| nedá sa nahrať firmvér do uzla | uzol má vypnutú WiFi: v HA stlač „Zapnúť WiFi na update“ a do 10 minút klikni *Install* |
| „Najnovšia verzia na GitHube“ je prázdna | doska nemá internet (firewall / IoT VLAN), v logoch hľadaj `verzia` |
| *Install* zlyhá s chybou kompilácie | nová verzia ESPHome mohla niečo zmeniť: prečítaj chybu, často ide o premenovanú voľbu (changelog ESPHome) |

Logy: v ESPHome dashboarde pri zariadení *Logs*. Hlavná doska vypisuje každú prijatú CAN správu
(`RX id=0x101 uzol=1 dlzka=2`).

## Slovník pojmov

| Pojem | Význam |
|---|---|
| **CAN** | dvojvodičová zbernica (CANH, CANL) pôvodne z áut, odolná voči rušeniu, všetky zariadenia na jednom vedení |
| **uzol** | jedno zariadenie na CAN zbernici (vypínač, PIR, relé modul) s číslom 1–15 |
| **CAN ID** | číslo správy; tu `0xTNN` = typ správy T a číslo uzla NN |
| **maska (`can_id_mask`)** | ktoré bity ID sa porovnávajú; `0x0FF` = len číslo uzla, `0x700` = len typ, `0` = všetko |
| **heartbeat** | pravidelná správa „žijem“ (každú minútu) s verziou firmvéru |
| **ESPHome** | systém, v ktorom je napísaný firmvér; konfigurácia je v YAML, kompiluje sa v HA |
| **package (balík)** | kus konfigurácie načítaný z iného súboru, tu z GitHubu |
| **`vars`** | hodnoty dosadené do balíka, napr. číslo uzla alebo pin |
| **`!extend`** | rozšíri existujúci komponent namiesto vytvorenia nového (uzly pridávajú svoje handlery do jednej CAN zbernice) |
| **sub-device** | zariadenie v HA, ktoré patrí pod iné; každý uzol je sub-device hlavnej dosky |
| **OTA** | nahratie firmvéru cez sieť bez kábla |
| **RTTTL** | textový zápis melódie pre bzučiak, napr. `beep:d=16,o=5,b=200:c6` |
| **`secrets.yaml`** | súbor s heslami v ESPHome, nikdy nejde na GitHub |

## Verzie

**Verzia firmvéru hlavnej dosky** je v `main-board/main-board.yaml` (`fw_version`) a rovnaké
číslo je v súbore [`VERSION`](VERSION). Doska si `VERSION` z GitHubu sťahuje a v HA ukáže
**Aktualizácia dostupná**, keď je na GitHube novšia verzia (potrebuje prístup na internet,
`raw.githubusercontent.com`). Pri každej zmene kódu dosky treba zvýšiť **obe** čísla:

- `x.y.Z` (patch) – oprava chyby
- `x.Y.0` (minor) – nová funkcia
- `X.0.0` (major) – zmena, ktorá vyžaduje úpravu lokálneho súboru v HA alebo firmvéru uzlov

Verziu firmvéru uzlov určuje `fw_version` v `node/node-base.yaml`, v HA je pri každom uzle ako *Firmware*.

### Prechod z verzie 1.x na 2.0.0

Vo verzii 2.0.0 sú názvy súborov, priečinkov a premenných po anglicky (napr. `uzol` → `node`).
Názvy entít v HA (Teplota, Tlačidlá, Relé…) sa **nemenili**. Inštalácie fungujú ďalej so starým
firmvérom, kým v nich neklikneš *Install*. Predtým uprav lokálne súbory takto:

**Lokálny súbor hlavnej dosky** (vzor [`main-board/example.yaml`](main-board/example.yaml)):

| Staré | Nové |
|---|---|
| `main-board/can/can-vypinac.yaml` | `main-board/can/can-wall-switch.yaml` |
| `main-board/can/can-rele.yaml` | `main-board/can/can-relay.yaml` |
| vars `uzol`, `nazov` | `node`, `node_name` |
| vars `rele_tl1` … `rele_tl4` | `relay_btn1` … `relay_btn4` |
| akcia v HA `esphome.<device_name>_zahraj`, pole `melodia` | `esphome.<device_name>_play_melody`, pole `melody` (uprav automatizácie) |

**Lokálne súbory uzlov** (vzor [`node/example-node.yaml`](node/example-node.yaml)):

| Staré | Nové |
|---|---|
| `uzol/uzol-zaklad.yaml` | `node/node-base.yaml` |
| `uzol/casti/tlacidlo.yaml`, vars `cislo` | `node/parts/button.yaml`, vars `number` |
| `uzol/casti/teplota-sht4x.yaml` | `node/parts/temperature-sht4x.yaml` |
| `uzol/casti/pir.yaml`, `uzol/casti/rele.yaml` | `node/parts/pir.yaml`, `node/parts/relay.yaml` |
| substitutions `uzol`, `wifi_trvalo` | `node`, `wifi_always_on` |
| `!secret uzol_ota_password` | `!secret node_ota_password` (alebo nechaj svoj názov v `secrets.yaml`) |

**CAN tester:** `include/nastavenia.h` premenuj na `include/settings.h` a v ňom
`WIFI_MENO` → `WIFI_SSID`, `WIFI_HESLO` → `WIFI_PASSWORD`, `AP_MENO` → `AP_SSID`, `AP_HESLO` → `AP_PASSWORD`.

> ⚠️ Uzly sú v HA podzariadenia hlavnej dosky a ich interné ID sa zmenilo (`uzol_1` → `node_1`).
> Po prvom *Install* novej verzie sa preto môžu uzly v HA objaviť ako **nové zariadenia**.
> Ak áno, staré (nedostupné) zariadenia v HA odstráň a skontroluj, či automatizácie a dashboardy
> používajú správne entity.

- ESPHome **2026.8.0** alebo novšie (Ethernet + WiFi naraz, `channel_colors`)
- Hlavná doska: Waveshare ESP32-S3-ETH-8DI-8RO-C
- Uzly: vlastná doska s ESP32-C3-WROOM-02-N4, CAN transceiver, napájanie 24 V

## CAN tester

Na skúšanie hlavnej dosky bez hotových uzlov: ESP32-S3 s CAN modulom posiela správy ako
vypínač, PIR alebo relé modul, ovládaný z PC cez web alebo USB. Návod: [`tester/README.md`](tester/README.md).

## Štruktúra repozitára

```
can-home-controller/
├── main-board/
│   ├── main-board.yaml          spoločný kód dosky (načíta sa z GitHubu)
│   ├── example.yaml             vzor lokálneho súboru pre Home Assistant
│   └── can/
│       ├── can-wall-switch.yaml šablóna: vypínač (4 tlačidlá + teplota a vlhkosť)
│       ├── can-pir.yaml         šablóna: PIR senzor
│       └── can-relay.yaml       šablóna: relé modul (ovládaný z HA)
├── tester/                      CAN tester (PlatformIO, ESP32-S3 + CAN modul)
├── node/
│   ├── node-base.yaml           spoločný základ CAN uzla (CAN, heartbeat, WiFi na update)
│   ├── example-node.yaml        vzor lokálneho súboru pre uzol
│   ├── parts/                   tlačidlo, kolískový vypínač, teplota SHT4x, PIR, relé
│   └── pcb/                     KiCad návrh dosky uzla (schéma, doska, knižnice)
├── VERSION                      aktuálna verzia firmvéru hlavnej dosky
├── CLAUDE.md                    kontext pre AI asistenta (rozhodnutia, pasce, postup)
├── secrets.example.yaml         vzor secrets.yaml (bez skutočných hodnôt)
├── .gitignore
└── LICENSE
```

> ⚠️ `secrets.yaml` nikdy nenahrávaj na GitHub. `.gitignore` ho blokuje.

## Licencia

[MIT](LICENSE)
