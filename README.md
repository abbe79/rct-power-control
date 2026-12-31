<div align="center">

<img src="resources/rct-power-control.svg" alt="RCT Power Control Logo" width="76" height="76" />

# RCT Power Control

**Desktop-Anwendung (C++20 / Qt6) für RCT Power Photovoltaik-Wechselrichter & Batteriespeicher**

Lokal über TCP Port `8899` · ohne Cloud · Linux, Windows & macOS

[![Release](https://img.shields.io/github/v/release/mastertryce/rct-power-control?style=flat-square&color=10b981)](https://github.com/mastertryce/rct-power-control/releases/latest)
[![Build](https://img.shields.io/github/actions/workflow/status/mastertryce/rct-power-control/release.yml?branch=main&style=flat-square&label=CI)](https://github.com/mastertryce/rct-power-control/actions/workflows/release.yml)
[![Qt6 / C++20](https://img.shields.io/badge/Qt6-C%2B%2B20-3daee9?style=flat-square&logo=qt&logoColor=white)](https://www.qt.io/)
[![Lizenz: GPL-3.0](https://img.shields.io/badge/Lizenz-GPL--3.0-blue?style=flat-square)](LICENSE)

<br />

<img src="docs/screenshots/01-overview.png" alt="RCT Power Control – Live-Übersicht (Breeze Dark)" width="94%" />

*Live-Übersicht mit Leistungswerten, Energiefluss, Leistungsverlauf und PV-String-Status.*

</div>

---

## Ansichten

<table>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/02-battery-cells.png">
        <img src="docs/screenshots/02-battery-cells.png" alt="Batterie & 96-Zellen-Heatmap" width="100%" />
      </a>
      <br />
      <strong>Batterie &amp; Zellen</strong><br />
      <sub>96-Zellen-Heatmap (mV, °C, mΩ), BMS-Daten und PDF/HTML-Bericht.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/10-rct-proxy.png">
        <img src="docs/screenshots/10-rct-proxy.png" alt="RCT-Proxy" width="100%" />
      </a>
      <br />
      <strong>RCT-Proxy</strong><br />
      <sub>Eine Wechselrichter-Verbindung für mehrere Clients mit Cache und Read-Only-Modus.</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/08-energy-mgmt.png">
        <img src="docs/screenshots/08-energy-mgmt.png" alt="Energiemanagement & Tarife" width="100%" />
      </a>
      <br />
      <strong>Energiemanagement</strong><br />
      <sub>1-Klick-Szenarien und optionale aWATTar-/Tibber-Strompreis-Steuerung.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/09-analytics.png">
        <img src="docs/screenshots/09-analytics.png" alt="Euro-Rechner & SQLite-Archiv" width="100%" />
      </a>
      <br />
      <strong>Euro &amp; Archiv</strong><br />
      <sub>Ersparnis- und Amortisationsrechnung sowie lokales SQLite-Archiv.</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/03-history.png">
        <img src="docs/screenshots/03-history.png" alt="Zeitreihen-Historie" width="100%" />
      </a>
      <br />
      <strong>Verlaufsdaten</strong><br />
      <sub>Minuten-, Tages-, Monats- und Jahreswerte mit CSV-/JSON-Export.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/11-event-log.png">
        <img src="docs/screenshots/11-event-log.png" alt="Ereignis- & Fehlerhistorie" width="100%" />
      </a>
      <br />
      <strong>Ereignis- &amp; Fehlerhistorie</strong><br />
      <sub>Störungsmeldungen mit Klartext und Parameteränderungen direkt vom Wechselrichter.</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/04-grid-diagnostics.png">
        <img src="docs/screenshots/04-grid-diagnostics.png" alt="Netz & Diagnose" width="100%" />
      </a>
      <br />
      <strong>Netz &amp; Diagnose</strong><br />
      <sub>3-Phasen-Werte, Energiebilanzen, Temperaturen, Isolation und Netzwerkstatus.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/05-settings-roles.png">
        <img src="docs/screenshots/05-settings-roles.png" alt="Einstellungen, Kalibrierung, Relais & Zeitpläne" width="100%" />
      </a>
      <br />
      <strong>Einstellungen</strong><br />
      <sub>Batterie-Kalibrierung, Einspeisegrenzen, Überschuss-Relais und Zeitpläne.</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/06-oid-explorer.png">
        <img src="docs/screenshots/06-oid-explorer.png" alt="Parameter-Explorer" width="100%" />
      </a>
      <br />
      <strong>Parameter-Explorer</strong><br />
      <sub>Durchsuchbare Liste aller RCT-Register zum Auslesen und Bearbeiten.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/07-overview-light.png">
        <img src="docs/screenshots/07-overview-light.png" alt="Hell-Design" width="100%" />
      </a>
      <br />
      <strong>Hell- &amp; Dunkel-Design</strong><br />
      <sub>Übernimmt automatisch das Farbschema des Systems.</sub>
    </td>
  </tr>
</table>

---

## Funktionen

* **Lokale Verbindung ohne Cloud:** Direkte Kommunikation über TCP Port `8899` inkl. LAN-Suche und Polling-Pause.
* **Monitoring & Diagnose:** Live-Energiefluss, 3-Phasen-Daten, 96-Zellen-Heatmap, Verlaufsdaten, Ereignis-/Fehlerhistorie und PDF/HTML-Bericht.
* **Eingebauter RCT-Proxy & Container:** Bündelt mehrere Clients (z. B. Desktop-App und Home Assistant) über eine einzige Wechselrichter-Verbindung — direkt in der App, als minimaler Proxy-Container ([Anleitung](docker/rct-proxy/README.md)) oder als Server-Container mit Web-UI, Archiv und Proxy ([Anleitung](docker/rct-power-control-server/README.md)).
* **Energiemanagement & Tarife:** 1-Klick-Szenarien (Sommer, Winter, Wallbox, Notstrom, Zwangsladung), Überschuss-Relais, Zeitpläne und optionale aWATTar-/Tibber-Strompreis-Steuerung.
* **Auswertung & Archiv:** Lokaler Euro-/Amortisations-Rechner und SQLite-Langzeitarchiv mit CSV-Export.
* **Einstellungen & Backups:** 3 Berechtigungsstufen (*Benutzer*, *Installateur*, *Heiphoss*), Batterie-Kalibrierung, vollständiger Parameter-Explorer, automatische Backups vor Änderungen, Snapshots mit Diff-Ansicht und Rollback.
* **System-Tray & Benachrichtigungen:** SOC-Anzeige im Tray, Schnellmenü und optionale Hinweise bei Störungen, Netzausfall oder Zell-Drift.

> **Hinweis:** Firmware-Updates und Erstinbetriebnahme sollten weiterhin über die offizielle RCT Power App durchgeführt werden. Änderungen im Installateur- oder Heiphoss-Modus erfolgen auf eigene Verantwortung.

---

## Download & Installation

Fertige Pakete gibt es auf der [**Releases-Seite**](https://github.com/mastertryce/rct-power-control/releases/latest).

### Linux

**AppImage (Ubuntu 22.04+, Debian, Mint, Fedora, Arch, CachyOS):**
```bash
chmod +x RCT-Power-Control-x86_64.AppImage
./RCT-Power-Control-x86_64.AppImage
```
Oder mit Startmenü-Eintrag installieren:
```bash
./install.sh --appimage
```

**Arch Linux / CachyOS:**
```bash
# Fertiges Paket aus den Releases:
sudo pacman -U rct-power-control-*-x86_64.pkg.tar.zst

# Oder selbst bauen:
cd packaging/arch
makepkg -si
```

**Aus den Quellen:**
```bash
./install.sh
# Deinstallieren:
./uninstall.sh
```

**Eigenes AppImage via Docker:**
```bash
./packaging/appimage/build-appimage.sh
```

### Windows (Portable ZIP)

1. `RCT-Power-Control-win64-portable.zip` von den [Releases](https://github.com/mastertryce/rct-power-control/releases/latest) herunterladen und entpacken.
2. `rct-power-control.exe` starten — kein Installer und keine zusätzlichen Laufzeitpakete nötig.
3. Beim ersten Start ggf. den SmartScreen-Hinweis bestätigen und in der Windows-Firewall den Zugriff im privaten LAN erlauben.

### macOS (experimentell, aus den Quellen)

```bash
brew install qtbase qtsvg
./packaging/macos/build-macos.sh
open dist   # enthält "RCT Power Control.app"
```
Das Paket enthält Qt und läuft ohne Homebrew. Es ist nur ad hoc signiert und an die macOS-Version des Build-Rechners gebunden. Beim ersten Start fragt macOS nach dem Zugriff auf das lokale Netzwerk.

### RCT Power Control Server (Web-UI + Proxy, ARM64 / AMD64)

```bash
docker pull ghcr.io/mastertryce/rct-power-control-server:latest
docker run -d --name rct-power-control-server --restart unless-stopped \
  -p 8080:8080 -p 8899:8899 \
  -v ./data:/data \
  -e RCT_UPSTREAM=192.168.178.100:8899 \
  ghcr.io/mastertryce/rct-power-control-server:latest
```
Web-UI unter `http://<SERVER-IP>:8080`, Proxy unter `<SERVER-IP>:8899`. Anleitung für Umgebungsvariablen, Passwort-Einrichtung, Docker Compose und MikroTik RB5009: [docker/rct-power-control-server/README.md](docker/rct-power-control-server/README.md).

### RCT-Proxy Container (ARM64 / AMD64)

```bash
docker pull ghcr.io/mastertryce/rct-proxy:latest
```
Alternativ steht `rct-proxy-arm64.tar` in den Releases bereit. Anleitung für Docker und MikroTik RB5009: [docker/rct-proxy/README.md](docker/rct-proxy/README.md).

---

## Lizenz

GNU General Public License v3.0 ([GPL-3.0-or-later](LICENSE)) — Protokolldefinitionen basierend auf [python-rctclient](https://github.com/svalouch/python-rctclient). Eingebettete Windows-Fallback-Icons basieren auf den KDE Breeze Icons (LGPL-3.0-or-later).
