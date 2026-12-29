<div align="center">

<img src="resources/rct-power-control.svg" alt="RCT Power Control Logo" width="76" height="76" />

# RCT Power Control

**Native C++20 / Qt6 Linux Desktop-Anwendung für RCT Power Photovoltaik-Wechselrichter & Batteriespeicher**

Lokal über TCP Port `8899` · 100 % ohne Cloud · Optimiert für KDE Plasma 6 & alle gängigen Linux-Distributionen

[![Release](https://img.shields.io/github/v/release/mastertryce/rct-power-control?style=flat-square&color=10b981)](https://github.com/mastertryce/rct-power-control/releases/latest)
[![Build AppImage](https://img.shields.io/github/actions/workflow/status/mastertryce/rct-power-control/release.yml?branch=main&style=flat-square&label=AppImage%20Build)](https://github.com/mastertryce/rct-power-control/actions/workflows/release.yml)
[![Qt6 / C++20](https://img.shields.io/badge/Qt6-C%2B%2B20-3daee9?style=flat-square&logo=qt&logoColor=white)](https://www.qt.io/)
[![Lizenz: GPL-3.0](https://img.shields.io/badge/Lizenz-GPL--3.0-blue?style=flat-square)](LICENSE)

<br />

<img src="docs/screenshots/01-overview.png" alt="RCT Power Control – Live-Übersicht (KDE Breeze Dark)" width="94%" />

*Live-Übersicht im nativen KDE Plasma 6 Breeze-Dark-Design: KPI-Karten, animierter Energiefluss, Live-Leistungsverlauf und PV-String-Status.*

</div>

---

## Ansichten & Funktionsumfang

<table>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/02-battery-cells.png">
        <img src="docs/screenshots/02-battery-cells.png" alt="96-Zellen-Heatmap, BMS & Gesundheitsbericht" width="100%" />
      </a>
      <br />
      <strong>96-Zellen-Heatmap, BMS &amp; PDF-Bericht</strong><br />
      <sub>Alle 4 Module × 24 Zellen auf einen Blick (mV, °C, mΩ) mit Ausreißer-Markierung, Kalibrier-Countdown &amp; 1-Klick-PDF/HTML-Export.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/08-energy-mgmt.png">
        <img src="docs/screenshots/08-energy-mgmt.png" alt="Energiemanagement: 1-Klick-Szenarien & Dynamische Stromtarife" width="100%" />
      </a>
      <br />
      <strong>1-Klick-Szenarien &amp; Dynamische Stromtarife</strong><br />
      <sub>Sommer/Winter/Wallbox/Notstrom-Presets plus aWATTar DE/AT &amp; Tibber Stundenpreise mit optionaler Lade-/Entladesperr-Automatik.</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/09-analytics.png">
        <img src="docs/screenshots/09-analytics.png" alt="Euro- & Amortisations-Rechner und SQLite-Archiv" width="100%" />
      </a>
      <br />
      <strong>Euro-Rechner &amp; SQLite-Langzeitarchiv</strong><br />
      <sub>Lokale Ersparnis-, Einspeise- &amp; Akku-Vorteilsrechnung inkl. Amortisationsbalken sowie dauerhaftem SQLite-Archiv mit CSV-Export.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/03-history.png">
        <img src="docs/screenshots/03-history.png" alt="Historie & Ereignis-Log" width="100%" />
      </a>
      <br />
      <strong>Historie &amp; Ereignis-Log</strong><br />
      <sub>Minuten-, Tages-, Monats- &amp; Jahres-Zeitreihen (<code>logger.*</code>) sowie Fehlerhistorie direkt vom WR inkl. CSV- &amp; JSON-Export.</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/04-grid-diagnostics.png">
        <img src="docs/screenshots/04-grid-diagnostics.png" alt="Netz, 3-Phasen, Diagnose & Datenschutz-Check" width="100%" />
      </a>
      <br />
      <strong>Netz, 3-Phasen &amp; Datenschutz-Check</strong><br />
      <sub>L1/L2/L3 Live-Tabelle, Energiebilanzen, Derating, Isolation (Riso/Rp/Rn), 128-Bit-Fehlerdecoder &amp; Remote-Service-Tunnel-Status.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/05-settings-roles.png">
        <img src="docs/screenshots/05-settings-roles.png" alt="Überschuss-Relais, Zeitpläne & Rechtemodell" width="100%" />
      </a>
      <br />
      <strong>Überschuss-Relais, Zeitpläne &amp; Rechtemodell</strong><br />
      <sub>SG-Ready-/Heizstab-Assistent (<code>io_board.*</code>), 10 Zeitplan-Slots (<code>schedule[0..9]</code>) &amp; 3-stufiges Rechtemodell mit Backup &amp; Diff.</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/06-oid-explorer.png">
        <img src="docs/screenshots/06-oid-explorer.png" alt="895-OID-Parameter-Explorer" width="100%" />
      </a>
      <br />
      <strong>895-OID-Parameter-Explorer</strong><br />
      <sub>Alle 895 offiziellen RCT-Register durchsuchbar, gruppiert, live auslesbar und im Heiphoss-Modus mit Vorher-Snapshot beschreibbar.</sub>
    </td>
    <td width="50%" align="center" valign="top">
      <a href="docs/screenshots/07-overview-light.png">
        <img src="docs/screenshots/07-overview-light.png" alt="Natives Hell-Design (KDE Breeze Light)" width="100%" />
      </a>
      <br />
      <strong>Natives Hell- &amp; Dunkel-Design</strong><br />
      <sub>Folgt automatisch der System-<code>QPalette</code> (KDE Breeze Dark/Light, GNOME, XFCE u. a.) ohne künstliche Custom-Skins.</sub>
    </td>
  </tr>
</table>

---

## Highlights im Detail

* **Kein Cloud-Zwang:** Direkte Kommunikation über das native RCT-Power-Binärprotokoll (TCP Port `8899`) inkl. automatischem **LAN-Scan**, **Polling-Pause** und **Netzwerk-/Datenschutz-Check** (`wifi.*`, `net.*`).
* **Eingebauter RCT-Proxy & 24/7-Container (ARM64 / AMD64):** Multiplexed genau **1 Verbindung** zum Wechselrichter für Home Assistant, Desktop-App gleichzeitig — mit TTL-Cache, Request-Coalescing, Read-Only-Modus (`logger.*`-Abfragen bleiben erlaubt), IP-Whitelist und eigener LAN-IP-Anzeige inkl. Kopieren-Button. Zusätzlich als winziger **2,3 MB `FROM scratch`-Container** (`ghcr.io/mastertryce/rct-proxy:latest`) inkl. [MikroTik RB5009 Anleitung](docker/rct-proxy/README.md).
* **KDE System-Tray & Desktop-Benachrichtigungen:** Live-SOC-% Badge auf dem Tray-Icon, Schnellmenü (*Polling pausieren*, *Szenario wechseln*) und konfigurierbare Hinweise bei Störungen, Netzausfall (`island_flag`), Derating, Zell-Drift oder PV-Überschuss.
* **Energiemanagement & Tarife:** 5 **1-Klick-Batterie-Szenarien** (*Sommer-Standard*, *Winter-Schonung*, *Wallbox/Entladesperre*, *Notstrom-Reserve 80 %*, *Netz-Zwangsladung*) sowie **aWATTar DE/AT & Tibber** Stundenpreise mit optionaler Automatik (Standard: **AUS**).
* **Euro-Rechner & SQLite-Langzeitarchiv:** Berechnet Ersparnis, Einspeisevergütung, Akku-Vorteil und Amortisation 100 % lokal und speichert Tages-/Monatsverläufe inkl. Zell-Spread dauerhaft in SQLite (mit CSV-Export).
* **Profi-Diagnose & Komplett-Snapshots:** **96-Zellen-Heatmap** (mV/°C/mΩ), **1-Klick-Wartungs- & Gesundheitsbericht (PDF/HTML)**, kuratierte **Komplett-Snapshots mit Diff-Vergleich**, **Überschuss-Relais-Assistent** (`io_board.*`) und **10-Slot-Zeitplan-Editor** (`power_mng.schedule[0..9]`).
* **3-stufiges Rechtemodell & Sicherheitsnetz:** *Benutzer / Installateur / Heiphoss* mit Warnhinweisen, automatischem Pre-Write-JSON-Snapshot vor **jeder** Änderung, Alt→Neu-Diff-Bestätigung, Flash-Sicherung (`com_service = 5`) und **1-Klick-Rollback**.

> **Sicherheitshinweis:** Firmware-Updates und Erstinbetriebnahme / Länder-Norm-Zertifikate sollten weiterhin ausschließlich über die offizielle RCT Power App durchgeführt werden. Änderungen im Installateur- oder Heiphoss-Modus erfolgen auf eigene Verantwortung.

---

## Download & Installation

Fertige Pakete gibt es direkt auf der [**Releases-Seite**](https://github.com/mastertryce/rct-power-control/releases/latest).

### Option 1: Portable AppImage (Ubuntu 22.04+, Debian, Mint, Fedora, Arch, CachyOS)
```bash
chmod +x RCT-Power-Control-x86_64.AppImage
./RCT-Power-Control-x86_64.AppImage
```
Oder direkt mit Startmenü-Eintrag installieren:
```bash
./install.sh --appimage
```

### Option 2: Arch Linux / CachyOS (`PKGBUILD` oder fertiges `.pkg.tar.zst`)
```bash
# Fertiges Paket aus den Releases installieren:
sudo pacman -U rct-power-control-*-x86_64.pkg.tar.zst

# Oder selbst bauen:
cd packaging/arch
makepkg -si
```

### Option 3: Aus den Quellen kompilieren & installieren (`install.sh`)
```bash
./install.sh
# Deinstallieren:
./uninstall.sh
```

### Windows (Portable ZIP)
1. `RCT-Power-Control-win64-portable.zip` von den [Releases](https://github.com/mastertryce/rct-power-control/releases/latest) herunterladen und entpacken.
2. `rct-power-control.exe` starten (kein Installer nötig — alle Qt6-DLLs, SQLite, SVG und TLS/Schannel sind enthalten).
3. Beim ersten Start ggf. die SmartScreen-Hinweisbox (*Weitere Informationen → Trotzdem ausführen*) bestätigen und in der Windows-Firewall den Zugriff im privaten LAN erlauben.

### macOS (aus den Quellen, experimentell)
```bash
brew install qtbase qtsvg
./packaging/macos/build-macos.sh
open dist   # enthält "RCT Power Control.app"
```
Das Paket enthält Qt und läuft ohne Homebrew. Es ist nur ad hoc signiert und mit dem Qt aus Homebrew an die macOS-Version des Build-Rechners gebunden, also für den eigenen Mac gedacht. Beim ersten Start fragt macOS nach dem Zugriff auf das lokale Netzwerk.

### Eigenes universelles AppImage bauen (Docker)
```bash
./packaging/appimage/build-appimage.sh
```

### Option 4: 24/7 RCT-Proxy Container (MikroTik RB5009 ARM64 / Docker)
```bash
# Multi-Arch Image (linux/arm64 & linux/amd64):
docker pull ghcr.io/mastertryce/rct-proxy:latest
```
Oder Offline-Tarball `rct-proxy-arm64.tar` aus den Releases laden — vollständige RouterOS-7- & Docker-Compose-Anleitung unter [docker/rct-proxy/README.md](docker/rct-proxy/README.md).

---

## Lizenz

GNU General Public License v3.0 ([GPL-3.0-or-later](LICENSE)) — OID-Protokolldefinitionen basierend auf [python-rctclient](https://github.com/svalouch/python-rctclient). Eingebettete Windows-Fallback-Icons basieren auf den KDE Breeze Icons (LGPL-3.0-or-later).
