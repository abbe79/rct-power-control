# rct-proxy — Ultra-leichter 24/7 RCT Power Proxy (MikroTik RB5009 / ARM64 & AMD64)

`rct-proxy` hält **genau eine** persistente TCP-Verbindung zu deinem RCT Power Wechselrichter und verteilt die Daten gleichzeitig an **Home Assistant**, die **Android TV App**, **RCT Power Control** (Desktop) und weitere Clients.

* **Größe:** ca. **2–3 MB** (`FROM scratch`, statische Go-Binary — passt problemlos in den RB5009-Flash ohne USB-Stick!)
* **RAM-Verbrauch:** ca. **3–5 MB** im Dauerbetrieb
* **Architekturen:** `linux/arm64` (MikroTik RB5009 / Raspberry Pi) & `linux/amd64`
* **Protokoll-Features:** CRC16-CCITT (inkl. Odd-Length-Padding), Escape `0x2D`, Priority-Queue für Writes, TTL-Cache (Live + Slow), Request-Coalescing, Auto-Reconnect, Read-Only-Schutz (**lässt alle 45 `logger.*`-Zeitreihen & Fehlerhistorie automatisch durch!**) und optionale IP-Whitelist (`RCT_WRITE_ALLOW_IPS`).

---

## Umgebungsvariablen

| Variable | Standard | Beschreibung |
| --- | --- | --- |
| `RCT_UPSTREAM` | `192.168.178.100:8899` | IP:Port deines RCT-Wechselrichters |
| `RCT_LISTEN` | `0.0.0.0:8899` | Listen-Adresse & Port des Proxys |
| `RCT_CACHE_MS` | `2500` | Cache-TTL für schnelle Live-Werte in ms |
| `RCT_SLOW_CACHE_MS` | `30000` | Cache-TTL für statische Infos/Zähler in ms |
| `RCT_READ_ONLY` | `true` | Blockiert Konfig-Writes (`logger.*` Abfragen bleiben erlaubt) |
| `RCT_WRITE_ALLOW_IPS` | *(leer)* | Komma-getrennte IP-Liste, die trotz Read-Only schreiben darf (z. B. dein Linux-PC) |
| `RCT_UPSTREAM_TIMEOUT_MS` | `2500` | Antwort-Timeout zum Wechselrichter in ms |
| `RCT_STATS_SEC` | `60` | Statistik-Logintervall in Sekunden (`0` = aus) |
| `RCT_VERBOSE` | `false` | Zeigt jede Client-Verbindung im Log |

---

## Installation auf dem MikroTik RB5009 (RouterOS 7)

> **Beispiel-IPs anpassen:**
> * Wechselrichter: `192.168.178.100`
> * RB5009 LAN-Bridge: `bridge` (`192.168.178.1/24`)
> * Freie IP für den Container: `192.168.178.250`
> * Dein Linux-PC (darf schreiben): `192.168.178.10`

### 1. Container-Paket aktivieren (einmalig)
Falls `container` noch nicht aktiv ist, installiere das offizielle MikroTik `container`-Extra-Package passend zu deiner RouterOS-Version und aktiviere den Device-Mode (physische Taste/Reboot erforderlich):
```routeros
/system/device-mode/update container=yes
```

### 2. Virtuelle Netzwerkkarte (`veth`) & Bridge-Anbindung
```routeros
/interface/veth/add name=veth-rct-proxy address=192.168.178.250/24 gateway=192.168.178.1
/interface/bridge/port/add bridge=bridge interface=veth-rct-proxy
```

### 3. Umgebungsvariablen anlegen (RouterOS ≥ 7.20)
```routeros
/container/envs/add list=rct-proxy key=RCT_UPSTREAM value=192.168.178.100:8899
/container/envs/add list=rct-proxy key=RCT_LISTEN value=0.0.0.0:8899
/container/envs/add list=rct-proxy key=RCT_CACHE_MS value=2500
/container/envs/add list=rct-proxy key=RCT_SLOW_CACHE_MS value=30000
/container/envs/add list=rct-proxy key=RCT_READ_ONLY value=true
/container/envs/add list=rct-proxy key=RCT_WRITE_ALLOW_IPS value=192.168.178.10
```
> *Hinweis für ältere RouterOS-Versionen (`< 7.20`):* Verwende hier `name=rct-proxy` statt `list=rct-proxy` und in Schritt 4 `envlist=rct-proxy` statt `envlists=rct-proxy`.

### 4a. Container direkt aus GHCR laden (empfohlen)
```routeros
/container/config/set registry-url=https://ghcr.io tmpdir=tmp-container
/container/add remote-image=mastertryce/rct-proxy:latest \
  interface=veth-rct-proxy envlists=rct-proxy \
  root-dir=rct-proxy-root start-on-boot=yes logging=yes
```

### 4b. Alternative: Offline-`.tar` aus den GitHub Releases
1. Lade `rct-proxy-arm64.tar` von den [Releases](https://github.com/mastertryce/rct-power-control/releases/latest) herunter und schiebe sie per WinBox/SCP auf den RB5009.
2. Container importieren:
```routeros
/container/add file=rct-proxy-arm64.tar \
  interface=veth-rct-proxy envlists=rct-proxy \
  root-dir=rct-proxy-root start-on-boot=yes logging=yes
```

### 5. Starten & Logs prüfen
```routeros
/container/print
/container/start [find where interface=veth-rct-proxy]
/log/print where topics~"container"
```

---

## Clients umstellen

Trage ab sofort überall einfach **`192.168.178.250:8899`** ein:
* **Home Assistant (`rct_power`):** Host `192.168.178.250`, Port `8899` (Read-Only geschützt!)
* **Android TV App:** Host `192.168.178.250`, Port `8899`
* **RCT Power Control (Desktop):** Host `192.168.178.250`, Port `8899` (Schreibrechte über `RCT_WRITE_ALLOW_IPS` freigegeben!)

---

## Eigenes Image / `docker-compose`

```bash
# Auf normalem Linux-Server:
docker compose up -d

# ARM64-Tarball manuell für den RB5009 bauen:
docker build --platform linux/arm64 -t rct-proxy:latest .
docker save -o rct-proxy-arm64.tar rct-proxy:latest
```
