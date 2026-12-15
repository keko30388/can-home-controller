#pragma once
// Skopiruj tento subor ako settings.h (ten sa do gitu nenahrava) a uprav:
#define WIFI_SSID   "tvoja_wifi"
#define WIFI_PASSWORD  "tvoje_heslo"

// Piny k CAN modulu (TX na CTX/TXD, RX na CRX/RXD, neprekrizuju sa)
#define PIN_CAN_TX  4
#define PIN_CAN_RX  5

// Ked sa WiFi do 20 s nepripoji, tester vytvori vlastnu siet:
#define AP_SSID   "CAN-tester"
#define AP_PASSWORD  "cantester"      // aspon 8 znakov, adresa 192.168.4.1
