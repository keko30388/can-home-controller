# CAN tester

ESP32-S3 s CAN modulom, ktorý z PC posiela na zbernicu správy ako skutočný uzol.
Hodí sa na skúšanie hlavnej dosky bez hotových vypínačov a senzorov.
Zároveň vypisuje všetky správy, ktoré na zbernici zachytí.

Protokol je popísaný v [hlavnom README](../README.md#can-protokol).

## Zapojenie

Pre modul s pinmi TX a RX na 3,3 V (napr. SN65HVD230). TX a RX sa **nekrížia**.

| CAN modul | ESP32-S3 |
|---|---|
| 3V3 | 3V3 |
| GND | GND |
| TX / CTX | GPIO4 |
| RX / CRX | GPIO5 |

CANH ide na CANH, CANL na CANL. Odpor 120 Ω má byť na oboch koncoch vedenia;
pri vypnutom napájaní má byť medzi CANH a CANL asi 60 Ω.

> ⚠️ TJA1050 a MCP2551 dávajú na RX 5 V, treba odporový delič. MCP2515 (SPI) tento program nepodporuje.

## Nahratie

1. Otvor priečinok `tester/` v PlatformIO.
2. Skopíruj `include/nastavenia.example.h` ako `include/nastavenia.h` a vyplň WiFi (2,4 GHz).
3. Daj *Upload*.

## Ovládanie

- **Web:** `http://can-tester.local` alebo IP adresa z monitora
- **Bez WiFi:** tester po 20 s vytvorí sieť `CAN-tester` (heslo `cantester`), adresa `http://192.168.4.1`
- **USB:** rovnaké príkazy v PlatformIO monitore, 115200 baud

| Príkaz | Čo pošle |
|---|---|
| `vypinac 1 2 press` | uzol 1, tlačidlo 2, `press` / `double_press` / `hold` |
| `teplota 1 21.5 45` | teplota 21,5 °C a vlhkosť 45 % z uzla 1 (vlhkosť je voliteľná) |
| `pir 5 pohyb` | PIR 5, `pohyb` / `klud` |
| `rele 6 on` | relé modul 6 hlási svoj stav, `on` / `off` |
| `prikaz 6 on` | príkaz pre skutočný relé modul 6, `on` / `off` |
| `heartbeat 5 1.2.0` | uzol 5 žije a má firmvér 1.2.0 |
| `raw 101 01 01` | ľubovoľné ID a bajty v hex |
| `stav` | stav CAN zbernice a siete |
| `pomoc` | zoznam príkazov |

`TX OK` = správu potvrdilo iné zariadenie na zbernici. `TX CHYBA` = nepotvrdil ju nikto,
skontroluj zapojenie, odpor 120 Ω a či beží hlavná doska.

Webstránka nemá prihlásenie, ovládať ju môže každý v tej istej sieti.
