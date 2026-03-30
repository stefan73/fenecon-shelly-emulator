# Shelly Emulator fuer FENECON mit ESPHome

Dieses Projekt emuliert einen `Shelly Plug S Gen3` auf einem ESP32, damit ein
FENECON-System lokale Leistungs- und Energiewerte als Shelly-Geraet einlesen
kann.

Die Werte kommen aus Home Assistant:
- aktuelle Leistung
- kumulative Gesamtenergie

Der ESP32 stellt daraus die fuer FENECON benoetigten Shelly-Endpunkte auf Port
`80` bereit, insbesondere:
- `GET /shelly`
- `GET /rpc/Shelly.GetDeviceInfo`
- `GET /rpc/Shelly.GetStatus`

## Ziel und Zweck

Die Idee hinter dem Projekt ist:
- Home Assistant aggregiert oder berechnet die fachlichen Messwerte
- ein ESP32 liest diese Werte per ESPHome aus Home Assistant
- eine eigene C++-Komponente emuliert lokal im Netzwerk einen Shelly
- FENECON bindet diesen ESP32 dann wie einen echten Shelly ein

Damit kann ein vorhandenes FENECON-System mit Daten aus Home Assistant arbeiten,
ohne dass dafuer ein echter Shelly Plug vorhanden sein muss.

## Status

Der aktuelle Stand ist ein funktionierender Proof of Concept:
- FENECON erkennt den ESP32 als `Shelly Plug S Gen3`
- Leistung und Energie werden in FENECON angezeigt
- Fallback-AP und `captive_portal` fuer die ESPHome-Erstkonfiguration sind aktiv
- die eigentliche Shelly-Emulation laeuft nur bei aktiver WLAN-STA-Verbindung
- getestet ist aktuell der `ESP32-C3`

## Hardware-Hinweis

Aktuell ist dieses Projekt fuer den `ESP32-C3` getestet und darauf ausgelegt.

Andere ESP32-Varianten koennen ebenfalls funktionieren, koennen aber je nach
Board, Framework-Version oder verfuegbaren Hardware-APIs zusaetzliche
Anpassungen erfordern.

## Screenshots

### Debug-UI auf dem ESP32

![Debug UI](screenshots/Debug_UI.png)

### Erfolgreiche Einbindung in FENECON

![FENECON Portal](screenshots/Fenecon_Portal_works.png)

## Projektaufbau

- `esphome/fenecon-shelly-emulator.yaml`
  Beispielkonfiguration fuer den ESP32
- `esphome/secrets.example.yaml`
  Beispiel fuer die benoetigten Secrets
- `esphome/components/fenecon_shelly_emulator/`
  Quellcode der ESPHome-`external_component` mit der Shelly-Emulation in C++

## Wichtiger Hinweis zur C++-Komponente

Die Shelly-Emulation steckt in einer eigenen C++-Komponente fuer ESPHome.

Sie wird ueber ESPHome `external_components` direkt aus diesem GitHub-Repository
bezogen.

Die Beispiel-YAML nutzt dafuer:

```yaml
external_components:
  - source: github://stefan73/fenecon-shelly-emulator@main
    components: [fenecon_shelly_emulator]
    refresh: 1d
```

Damit muss die C++-Komponente nicht mehr lokal in den ESPHome-Konfigurationsordner
kopiert werden.

Das Anlegen einer YAML auf Basis der
[fenecon-shelly-emulator.yaml](esphome/fenecon-shelly-emulator.yaml) und ein
Editieren der Eintraege langt also zur Installation.

## Einbindung in ESPHome / Home Assistant

Aktuell ist die Einbindung so gedacht:

1. Die Datei `fenecon-shelly-emulator.yaml` in ESPHome anlegen oder dorthin
   kopieren.
2. Die Secrets in der `fenecon-shelly-emulator.yaml` pruefen.
3. In der YAML die Home-Assistant-Entitaeten fuer Leistung und Energie
   eintragen.
4. ESPHome laedt die C++-Komponente beim Kompilieren direkt aus GitHub.
5. Das Projekt kompilieren und auf einen ESP32 flashen.
6. Im FENECON Portal im `FEMS App Center` die kostenfreie App `Shelly DIY`
   auswaehlen.
7. In FENECON keinen Autodetect verwenden, sondern die Einbindung per
   manueller IP ausfuehren.
8. Die IP des ESP32 in FENECON als `Shelly Plug S Gen3` eintragen.
9. Sicherstellen, dass der ESP32 im Heimnetz immer dieselbe IP bekommt,
    z. B. ueber eine DHCP-Reservierung im Router.

Minimal benoetigte Struktur im ESPHome-Konfigurationsordner:

```text
config/esphome/
  shellyemulator.yaml
```

## Beispielkonfiguration

Wichtige Stellen in der YAML:

- unter `external_components` die GitHub-Einbindung der C++-Komponente
- unter `api` und `ota` muessen die eigenen Secrets eingetragen werden
- unter `wifi` die WLAN-Daten
- bei `power_from_ha` die Leistungs-Entitaet aus Home Assistant
- bei `energy_from_ha` die Energie-Entitaet aus Home Assistant

Hinweis:
- wenn die Energie-Entitaet in `kWh` statt `Wh` liefert, muss der `multiply:
  1000.0`-Filter aktiviert werden

## Aktuelles Verhalten

- Port `80` liefert die Shelly-API
- `/` zeigt eine kleine Debug-/Statusseite
- die Seite ist statisch und aktualisiert sich erst beim Reload
- Autodetect wird aktuell nicht unterstuetzt
- die Einbindung in FENECON erfolgt deshalb ausschliesslich ueber manuelle
  Eingabe der IP-Adresse
- standardmaessig wird die Hardware-MAC des ESP32 verwendet
- optional kann per YAML ein `mac_override` gesetzt werden
- `overpower_limit_w` ist per YAML konfigurierbar, Default `20000`
- die Temperatur kommt aus dem CPU-/Chip-Temperatursensor des ESP32

## Rechtlicher Hinweis

Dieses Projekt ist eine unabhaengige Kompatibilitaetsimplementierung.

Es besteht keine Verbindung zu und keine Freigabe durch:
- FENECON GmbH
- Shelly Group / Allterco
- Home Assistant / Open Home Foundation

Marken- und Produktnamen Dritter werden ausschliesslich zur Beschreibung von
Kompatibilitaet und Interoperabilitaet verwendet.
