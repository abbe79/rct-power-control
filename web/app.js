(() => {
  'use strict';

  const VIEW_TITLES = {
    overview: 'Übersicht',
    battery: 'Batterie & Zellen',
    energy: 'Energiemanagement',
    settings: 'Einstellungen & Zeitpläne',
    history: 'Historie, Euro & Archiv',
    grid: 'Netz & Diagnose',
    explorer: 'OID-Explorer',
    proxy: 'RCT-Proxy (:8899)',
    server: 'Backups, Snapshots & Server',
  };

  const PRESETS = [
    { id: 'summer', title: 'Sommer-Standard', desc: 'Min 7 % · Max 97 % · Intern' },
    { id: 'winter', title: 'Winter-Schonung', desc: 'Min 15 % · Max 97 % · Intern' },
    { id: 'wallbox_hold', title: 'Wallbox-Sperre', desc: 'Extern · 0 W (Entladen aus)' },
    { id: 'backup_80', title: 'Notstrom 80 %', desc: 'Min 80 % Reserve' },
    { id: 'force_charge', title: 'Zwangsladung 2,5 kW', desc: 'Extern · -2500 W aus Netz' },
  ];

  const DAYS = ['Mo', 'Di', 'Mi', 'Do', 'Fr', 'Sa', 'So'];

  let state = {
    auth: { needsSetup: false, authenticated: false, canRead: true, canWrite: false, authDisabled: false, requireAuthRead: false, role: 0 },
    config: {},
    telemetry: {},
    powerHistory: [],
    proxy: { running: false, clients: [] },
    tariff: { config: {}, slots: [], error: '', decision: '' },
    economics: { config: {}, total: {}, year: {} },
    logs: [],
    eventLog: [],
    discovered: [],
  };

  const LOGGER_CHANNELS = [
    { label: 'Minuten – PV String A (Wh)', oidName: 'logger.minutes_ea_log_ts', unit: 'Wh', bar: false },
    { label: 'Minuten – PV String B (Wh)', oidName: 'logger.minutes_eb_log_ts', unit: 'Wh', bar: false },
    { label: 'Minuten – WR AC Erzeugung (Wh)', oidName: 'logger.minutes_eac_log_ts', unit: 'Wh', bar: false },
    { label: 'Minuten – Hausverbrauch (Wh)', oidName: 'logger.minutes_eload_log_ts', unit: 'Wh', bar: false },
    { label: 'Minuten – Netzbezug (Wh)', oidName: 'logger.minutes_egrid_load_log_ts', unit: 'Wh', bar: false },
    { label: 'Minuten – Netzeinspeisung (Wh)', oidName: 'logger.minutes_egrid_feed_log_ts', unit: 'Wh', bar: false },
    { label: 'Minuten – Batterie SOC (%)', oidName: 'logger.minutes_soc_log_ts', unit: '%', bar: false },
    { label: 'Minuten – Batterietemperatur (°C)', oidName: 'logger.minutes_temp_bat_log_ts', unit: '°C', bar: false },
    { label: 'Minuten – Netzspannung L1 (V)', oidName: 'logger.minutes_ul1_log_ts', unit: 'V', bar: false },
    { label: 'Tage – PV String A (Wh)', oidName: 'logger.day_ea_log_ts', unit: 'Wh', bar: true },
    { label: 'Tage – PV String B (Wh)', oidName: 'logger.day_eb_log_ts', unit: 'Wh', bar: true },
    { label: 'Tage – WR AC Erzeugung (Wh)', oidName: 'logger.day_eac_log_ts', unit: 'Wh', bar: true },
    { label: 'Tage – Hausverbrauch (Wh)', oidName: 'logger.day_eload_log_ts', unit: 'Wh', bar: true },
    { label: 'Tage – Netzbezug (Wh)', oidName: 'logger.day_egrid_load_log_ts', unit: 'Wh', bar: true },
    { label: 'Tage – Netzeinspeisung (Wh)', oidName: 'logger.day_egrid_feed_log_ts', unit: 'Wh', bar: true },
    { label: 'Monate – WR AC Erzeugung (Wh)', oidName: 'logger.month_eac_log_ts', unit: 'Wh', bar: true },
    { label: 'Monate – Hausverbrauch (Wh)', oidName: 'logger.month_eload_log_ts', unit: 'Wh', bar: true },
    { label: 'Monate – Netzbezug (Wh)', oidName: 'logger.month_egrid_load_log_ts', unit: 'Wh', bar: true },
    { label: 'Jahre – WR AC Erzeugung (Wh)', oidName: 'logger.year_eac_log_ts', unit: 'Wh', bar: true },
  ];

  let archiveView = 'daily';
  let lastArchiveData = null;
  let lastTimeseriesPts = [];
  let lastTimeseriesMeta = LOGGER_CHANNELS[0];
  let lastVisibleOids = [];
  let lastDiffRows = [];
  let lastDiffPathA = '';

  let registry = [];
  let oidLastValues = {};
  let currentView = 'overview';
  let cellMetric = 'mv';
  let selectedCellKey = '';
  let selectedSlotIdx = 1;
  let editSlotDays = [true, true, true, true, true, true, true];
  let sse = null;
  let snackTimer = null;

  function el(id) { return document.getElementById(id); }
  window.el = el;

  function esc(s) {
    return String(s ?? '').replace(/[&<>"']/g, ch => ({
      '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
    }[ch]));
  }

  function fmtNum(v, dec = 1) {
    const n = Number(v);
    if (!Number.isFinite(n)) return '—';
    return n.toFixed(dec).replace('.', ',');
  }

  function fmtW(w, signed = false) {
    const n = Number(w);
    if (!Number.isFinite(n)) return '—';
    const abs = Math.abs(n);
    const sign = signed && n > 5 ? '+' : signed && n < -5 ? '-' : '';
    if (abs >= 1000) return `${sign}${fmtNum(abs / 1000, 2)} kW`;
    return `${sign}${Math.round(abs)} W`;
  }

  function fmtTime(ms) {
    if (!ms) return '—';
    return new Date(ms).toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit', second: '2-digit' });
  }

  function fmtDateTimeSec(sec) {
    if (!sec) return '—';
    return new Date(sec * 1000).toLocaleString('de-DE');
  }

  function showSnack(msg) {
    el('snackbar-text').textContent = msg;
    el('snackbar').classList.remove('hidden');
    clearTimeout(snackTimer);
    snackTimer = setTimeout(() => el('snackbar').classList.add('hidden'), 3800);
  }

  window.numVal = id => Number(el(id).value) || 0;

  async function api(method, url, body) {
    const opts = { method, credentials: 'same-origin', headers: {} };
    if (body !== undefined) {
      opts.headers['Content-Type'] = 'application/json';
      opts.body = JSON.stringify(body);
    }
    const res = await fetch(url, opts);
    const ct = res.headers.get('content-type') || '';
    const data = ct.includes('application/json') ? await res.json() : await res.text();
    if (!res.ok) {
      throw new Error((data && data.error) ? data.error : `HTTP ${res.status}`);
    }
    return data;
  }

  // Theme
  function initTheme() {
    const saved = localStorage.getItem('rct_theme');
    if (saved) {
      document.documentElement.dataset.theme = saved;
    } else if (window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches) {
      document.documentElement.dataset.theme = 'dark';
    } else {
      document.documentElement.dataset.theme = 'light';
    }
  }
  window.toggleTheme = () => {
    const next = document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark';
    document.documentElement.dataset.theme = next;
    localStorage.setItem('rct_theme', next);
  };

  // Navigation
  window.navigate = view => {
    currentView = view;
    Object.keys(VIEW_TITLES).forEach(v => {
      const sec = el(`view-${v}`);
      if (sec) sec.classList.toggle('hidden', v !== view);
    });
    el('topbar-title').textContent = VIEW_TITLES[view] || view;
    document.querySelectorAll('.nav-item, .bnav-btn').forEach(btn => {
      if (btn.dataset.view) btn.classList.toggle('active', btn.dataset.view === view);
    });

    if (view === 'explorer' && registry.length === 0) loadRegistry();
    if (view === 'history') loadArchive();
    if (view === 'server') { loadSnapshots(); loadBackups(); }
    if (view === 'settings') renderSchedule();
  };

  window.openMoreSheet = () => el('more-sheet').classList.remove('hidden');
  window.closeMoreSheet = () => el('more-sheet').classList.add('hidden');

  // Auth UI
  function applyAuthUi() {
    const a = state.auth || {};
    const authBtn = el('auth-btn');
    const roleSel = el('role-select');
    const banner = el('role-banner');
    const lockCard = el('read-lock-card');

    if (a.authDisabled) {
      authBtn.textContent = 'Auth aus';
      authBtn.disabled = true;
      roleSel.classList.remove('hidden');
    } else if (a.authenticated) {
      authBtn.textContent = 'Abmelden';
      authBtn.disabled = false;
      roleSel.classList.remove('hidden');
    } else if (a.needsSetup) {
      authBtn.textContent = 'Passwort setzen';
      authBtn.disabled = false;
      roleSel.classList.add('hidden');
    } else {
      authBtn.textContent = 'Anmelden';
      authBtn.disabled = false;
      roleSel.classList.add('hidden');
    }

    roleSel.value = String(a.role || 0);
    if (a.canWrite && a.role > 0) {
      banner.classList.remove('hidden');
      banner.classList.toggle('heiphoss', a.role === 2);
      el('role-banner-text').textContent = a.role === 2
        ? 'Warnung: Heiphoss-Expertenmodus aktiv. Direkte Änderungen können die Anlagenfunktion beeinträchtigen.'
        : 'Installateur-Modus aktiv. Schreibzugriffe werden vorab als Backup gesichert.';
    } else {
      banner.classList.add('hidden');
    }

    // Lock screen if read requires auth
    const readBlocked = !a.canRead;
    lockCard.classList.toggle('hidden', !readBlocked);
    if (readBlocked) {
      Object.keys(VIEW_TITLES).forEach(v => el(`view-${v}`).classList.add('hidden'));
    } else {
      el(`view-${currentView}`).classList.remove('hidden');
    }

    // Disable write controls if locked
    const canWrite = !!a.canWrite;
    document.querySelectorAll('.write-ctrl').forEach(node => {
      node.disabled = !canWrite;
    });
    el('energy-lock-badge').textContent = canWrite ? 'Schreiben aktiv' : 'Zum Schreiben anmelden';
    el('auth-req-read-sw').classList.toggle('on', !!a.requireAuthRead);
    renderPresets();
  }

  window.openAuthDialog = async () => {
    const a = state.auth || {};
    if (a.authenticated && !a.authDisabled) {
      try {
        await api('POST', '/api/auth/logout');
        showSnack('Abgemeldet.');
        await loadInitial();
      } catch (e) { showSnack(e.message); }
      return;
    }
    el('auth-error').classList.add('hidden');
    el('auth-pw-input').value = '';
    if (a.needsSetup) {
      el('auth-dialog-title').textContent = 'Admin-Passwort einrichten';
      el('auth-dialog-desc').textContent = 'Es ist noch kein Passwort hinterlegt. Bitte vergib mindestens 8 Zeichen (gespeichert als PBKDF2-Hash in /data/auth.json).';
      el('auth-submit-btn').textContent = 'Speichern';
    } else {
      el('auth-dialog-title').textContent = 'Schreibzugriff entsperren';
      el('auth-dialog-desc').textContent = 'Bitte gib das Admin-Passwort ein.';
      el('auth-submit-btn').textContent = 'Anmelden';
    }
    el('auth-modal').classList.remove('hidden');
    setTimeout(() => el('auth-pw-input').focus(), 50);
  };

  window.closeAuthDialog = () => el('auth-modal').classList.add('hidden');

  window.submitAuthDialog = async () => {
    const pw = el('auth-pw-input').value;
    const errEl = el('auth-error');
    errEl.classList.add('hidden');
    try {
      const endpoint = state.auth.needsSetup ? '/api/auth/setup' : '/api/auth/login';
      await api('POST', endpoint, { password: pw });
      closeAuthDialog();
      showSnack(state.auth.needsSetup ? 'Passwort gespeichert und angemeldet.' : 'Angemeldet.');
      await loadInitial();
    } catch (e) {
      errEl.textContent = e.message;
      errEl.classList.remove('hidden');
    }
  };

  window.changeRole = async role => {
    try {
      const res = await api('POST', '/api/auth/role', { role: Number(role) });
      state.auth.role = res.role;
      applyAuthUi();
      showSnack(`Rolle gewechselt: ${res.roleName}`);
    } catch (e) { showSnack(e.message); }
  };

  window.toggleRequireAuthRead = async () => {
    const next = !state.auth.requireAuthRead;
    try {
      state.auth = await api('POST', '/api/auth/settings', { requireAuthRead: next });
      applyAuthUi();
      showSnack(next ? 'Leseschutz aktiviert.' : 'Leseschutz deaktiviert.');
    } catch (e) { showSnack(e.message); }
  };

  window.changePassword = async () => {
    try {
      await api('POST', '/api/auth/password', {
        oldPassword: el('pw-old').value,
        newPassword: el('pw-new').value,
      });
      el('pw-old').value = '';
      el('pw-new').value = '';
      showSnack('Passwort geändert.');
    } catch (e) { showSnack(e.message); }
  };

  // Rendering: Overview
  function renderOverview() {
    const s = state.telemetry || {};
    const valid = !!s.valid;
    const dot = el('conn-dot');
    dot.className = 'dot ' + (valid ? 'ok' : (state.lastError ? 'err' : 'warn'));
    el('conn-text').textContent = valid
      ? `${s.deviceName || 'RCT'} · ${fmtTime(s.updatedAtMs)}`
      : (state.lastError ? 'Verbindungsfehler' : 'Warte auf Daten…');

    el('drawer-device-sub').textContent = valid
      ? `${s.deviceName || 'RCT'} · FW ${s.firmwareVersion || '—'}`
      : 'Web · Server v1.4.0';

    const fb = el('overview-fault-banner');
    if (Array.isArray(s.activeFaults) && s.activeFaults.length > 0) {
      fb.classList.remove('hidden');
      fb.innerHTML = '<strong>Aktive Störungen:</strong> ' + s.activeFaults.map(f => `Bit #${f.bit}: ${esc(f.description)}`).join(' · ');
    } else {
      fb.classList.add('hidden');
    }

    const pv = s.pvTotalPower ?? 0;
    const load = s.loadPowerSum ?? 0;
    const bat = s.batteryPower ?? 0; // <0 charging, >0 discharging
    const grid = s.gridPowerSum ?? 0; // >0 import, <0 export
    const soc = s.batterySocPct ?? 0;

    el('kpi-pv').textContent = valid ? fmtW(pv) : '—';
    el('kpi-pv-sub').textContent = valid ? `A: ${fmtW(s.pvAPower)} · B: ${fmtW(s.pvBPower)}` : 'String A: — · String B: —';
    el('kpi-load').textContent = valid ? fmtW(load) : '—';
    el('kpi-load-sub').textContent = valid ? `L1 ${Math.round(s.loadPowerL1 || 0)} · L2 ${Math.round(s.loadPowerL2 || 0)} · L3 ${Math.round(s.loadPowerL3 || 0)} W` : '—';

    el('kpi-soc').textContent = valid ? `${fmtNum(soc, 0)} %` : '—';
    el('kpi-soc-bar').style.width = `${Math.max(0, Math.min(100, soc))}%`;
    const batState = bat < -20 ? 'Lädt' : bat > 20 ? 'Entlädt' : 'Bereit';
    el('kpi-bat-state').textContent = valid ? batState : '—';
    // Show charging positive for readability
    el('kpi-bat-pwr').textContent = valid ? fmtW(-bat, true) : '—';

    const isExport = grid < -5;
    const gridColor = isExport ? '#14b8a6' : '#e14458';
    el('kpi-grid-title').textContent = isExport ? 'Netzeinspeisung' : 'Netzbezug';
    el('kpi-grid-dot').style.background = gridColor;
    el('kpi-grid').textContent = valid ? fmtW(Math.abs(grid)) : '—';
    el('kpi-grid').style.color = gridColor;
    el('kpi-grid-sub').textContent = valid ? `Autarkie heute: ${fmtNum(s.autarkyDayPct, 0)} %` : '—';

    el('flow-op-badge').textContent = s.inverterStateLabel || '—';
    el('svg-pv').textContent = valid ? fmtW(pv) : '—';
    el('svg-bat').textContent = valid ? fmtW(-bat, true) : '—';
    el('svg-soc').textContent = valid ? `${fmtNum(soc, 0)} %` : '—';
    el('svg-load').textContent = valid ? fmtW(load) : '—';
    el('svg-model').textContent = (s.deviceName || 'WR').replace('PS ', '').slice(0, 6);
    el('svg-grid-lbl').textContent = isExport ? 'Einspeisung' : 'Netzbezug';
    el('svg-grid').textContent = valid ? fmtW(Math.abs(grid)) : '—';
    el('svg-grid').setAttribute('fill', gridColor);
    el('svg-grid-rect').setAttribute('stroke', gridColor);

    const pvLine = el('flow-pv-line');
    pvLine.classList.toggle('flow-fwd', pv > 15);
    pvLine.style.opacity = pv > 15 ? '1' : '0';

    const batLine = el('flow-bat-line');
    batLine.classList.toggle('flow-fwd', bat < -15);
    batLine.classList.toggle('flow-rev', bat > 15);
    batLine.style.opacity = Math.abs(bat) > 15 ? '1' : '0';

    const loadLine = el('flow-load-line');
    loadLine.classList.toggle('flow-fwd', load > 15);
    loadLine.style.opacity = load > 15 ? '1' : '0';

    const gridLine = el('flow-grid-line');
    gridLine.setAttribute('stroke', gridColor);
    gridLine.classList.toggle('flow-fwd', isExport);
    gridLine.classList.toggle('flow-rev', grid > 15);
    gridLine.style.opacity = Math.abs(grid) > 15 ? '1' : '0';

    el('bal-pv-day').textContent = valid ? `${fmtNum(s.pvDayTotalKwh, 2)} kWh` : '—';
    el('bal-load-day').textContent = valid ? `${fmtNum(s.eLoadDay, 2)} kWh` : '—';
    el('bal-feed-day').textContent = valid ? `${fmtNum(s.eGridFeedDay, 2)} kWh` : '—';
    el('bal-grid-day').textContent = valid ? `${fmtNum(s.eGridLoadDay, 2)} kWh` : '—';

    renderLiveChart();
  }

  function renderLiveChart() {
    const svg = el('live-chart');
    const pts = state.powerHistory || [];
    if (pts.length < 2) {
      svg.innerHTML = `<text x="280" y="98" text-anchor="middle" fill="var(--md-on-muted)" font-size="13">Warte auf Messpunkte…</text>`;
      return;
    }
    const w = 560, h = 190, pl = 46, pr = 12, pt = 14, pb = 28;
    const iw = w - pl - pr, ih = h - pt - pb;
    let maxW = 1000;
    pts.forEach(p => {
      maxW = Math.max(maxW, Math.abs(p.pv || 0), Math.abs(p.load || 0), Math.abs(p.bat || 0));
    });
    maxW = Math.ceil(maxW / 1000) * 1000;

    const xFor = i => pl + (i / (pts.length - 1)) * iw;
    const yFor = val => pt + ih - (Math.max(0, val) / maxW) * ih;
    const pathFor = fn => pts.map((p, i) => `${i === 0 ? 'M' : 'L'}${xFor(i).toFixed(1)} ${yFor(fn(p)).toFixed(1)}`).join(' ');

    const pvPath = pathFor(p => p.pv || 0);
    const loadPath = pathFor(p => p.load || 0);
    const batPath = pathFor(p => Math.abs(p.bat || 0));
    const t0 = fmtTime(pts[0].t);
    const t1 = fmtTime(pts[pts.length - 1].t);

    svg.innerHTML = `
      <line x1="${pl}" y1="${pt}" x2="${w - pr}" y2="${pt}" stroke="var(--md-outline-soft)"/>
      <line x1="${pl}" y1="${pt + ih / 2}" x2="${w - pr}" y2="${pt + ih / 2}" stroke="var(--md-outline-soft)"/>
      <line x1="${pl}" y1="${pt + ih}" x2="${w - pr}" y2="${pt + ih}" stroke="var(--md-outline)"/>
      <text x="${pl - 6}" y="${pt + 4}" text-anchor="end" fill="var(--md-on-muted)" font-size="12">${maxW / 1000} kW</text>
      <text x="${pl - 6}" y="${pt + ih / 2 + 4}" text-anchor="end" fill="var(--md-on-muted)" font-size="12">${maxW / 2000}</text>
      <text x="${pl - 6}" y="${pt + ih + 4}" text-anchor="end" fill="var(--md-on-muted)" font-size="12">0</text>
      <text x="${pl}" y="${h - 6}" text-anchor="start" fill="var(--md-on-muted)" font-size="12">${esc(t0)}</text>
      <text x="${w - pr}" y="${h - 6}" text-anchor="end" fill="var(--md-on-muted)" font-size="12">${esc(t1)}</text>
      <path d="${pvPath}" fill="none" stroke="#eb980e" stroke-width="2.2" stroke-linejoin="round"/>
      <path d="${loadPath}" fill="none" stroke="#2d9cdb" stroke-width="2" stroke-linejoin="round"/>
      <path d="${batPath}" fill="none" stroke="#10b981" stroke-width="1.8" stroke-dasharray="5 3" stroke-linejoin="round"/>
    `;
  }

  // Rendering: Battery & 96-cell Heatmap
  window.setCellMetric = m => {
    cellMetric = m;
    document.querySelectorAll('[data-metric]').forEach(b => b.classList.toggle('active', b.dataset.metric === m));
    renderBattery();
  };

  function cellBg(t) {
    const x = Math.max(0, Math.min(1, t));
    if (x < 0.5) {
      const k = x / 0.5;
      return `rgba(${Math.round(45 + (16 - 45) * k)},${Math.round(156 + (185 - 156) * k)},${Math.round(219 + (129 - 219) * k)},0.30)`;
    }
    const k = (x - 0.5) / 0.5;
    return `rgba(${Math.round(16 + (235 - 16) * k)},${Math.round(185 + (152 - 185) * k)},${Math.round(129 + (14 - 129) * k)},0.30)`;
  }

  function renderBattery() {
    const s = state.telemetry || {};
    el('bms-soc').textContent = s.valid ? `${fmtNum(s.batterySocPct, 0)} %` : '—';
    el('bms-soh').textContent = s.valid ? `${fmtNum(s.batterySohPct, 0)} %` : '—';
    el('bms-spread').textContent = s.valid ? `${s.maxCellSpreadMv ?? 0} mV` : '—';
    el('bms-volt').textContent = s.valid ? `${fmtNum(s.batteryVoltage, 1)} V` : '—';
    el('bms-temp').textContent = s.valid ? `${fmtNum(s.batteryTempC, 1)} °C` : '—';
    el('bms-cycles').textContent = s.valid ? String(s.batteryCycles ?? 0) : '—';

    const wrap = el('heatmap-modules');
    const mods = Array.isArray(s.modules) ? s.modules : [];
    if (mods.length === 0) {
      wrap.innerHTML = `<div class="muted" style="font-size:13px;">Keine Moduldaten geladen. Tippe oben auf „Live-Zellen jetzt lesen“.</div>`;
      return;
    }

    let minV = Infinity, maxV = -Infinity;
    mods.forEach(m => (m.liveCells || []).forEach(c => {
      const val = cellMetric === 'mv' ? c.voltageMv : cellMetric === 'temp' ? c.tempC : c.resistanceMOhm;
      if (val > 0) { minV = Math.min(minV, val); maxV = Math.max(maxV, val); }
    }));
    const span = (maxV > minV) ? (maxV - minV) : 1;

    wrap.innerHTML = mods.map(m => {
      const cells = m.liveCells || [];
      const cellsHtml = cells.map(c => {
        const key = `${m.index}:${c.cellIndex}`;
        const raw = cellMetric === 'mv' ? c.voltageMv : cellMetric === 'temp' ? c.tempC : c.resistanceMOhm;
        const lbl = cellMetric === 'mv' ? String(c.voltageMv) : cellMetric === 'temp' ? `${c.tempC}°` : fmtNum(c.resistanceMOhm, 2);
        const norm = raw > 0 ? (raw - minV) / span : 0.5;
        return `<button type="button" class="cell-btn${selectedCellKey === key ? ' selected' : ''}" style="background:${cellBg(norm)}"
          onclick="selectCell(${m.index},${c.cellIndex})">${esc(lbl)}</button>`;
      }).join('');
      return `<div>
        <div style="display:flex;justify-content:space-between;font-size:12px;margin-bottom:6px;">
          <strong>Modul ${m.index + 1} · SN ${esc(m.serialNumber || '—')}</strong>
          <span class="muted">Zyklen: ${m.cycles} · ${cells.length} Zellen</span>
        </div>
        <div class="cells-grid">${cellsHtml}</div>
      </div>`;
    }).join('');
  }

  window.selectCell = (mIdx, cIdx) => {
    selectedCellKey = `${mIdx}:${cIdx}`;
    const m = (state.telemetry.modules || []).find(x => x.index === mIdx);
    const c = m && (m.liveCells || []).find(x => x.cellIndex === cIdx);
    if (c) {
      el('cell-detail').textContent = `Modul ${mIdx + 1} · Zelle ${cIdx + 1}: ${c.voltageMv} mV · ${c.tempC} °C · ${fmtNum(c.resistanceMOhm, 2)} mΩ`;
    }
    renderBattery();
  };

  // Rendering: Energy / Presets / Tariff
  function renderPresets() {
    const canWrite = !!state.auth.canWrite;
    el('preset-chips').innerHTML = PRESETS.map(p =>
      `<button type="button" class="chip" ${canWrite ? '' : 'disabled'} onclick="triggerPreset('${p.id}')">
        <span class="chip-title">${esc(p.title)}</span>
        <span class="chip-desc">${esc(p.desc)}</span>
      </button>`
    ).join('');
  }

  window.triggerPreset = async id => {
    try {
      await api('POST', '/api/preset', { id });
      showSnack(`Preset „${id}“ gesendet.`);
    } catch (e) { showSnack(e.message); }
  };

  window.triggerForceCharge = async () => {
    try {
      const pwr = Number(el('fc-power').value) || 2500;
      await api('POST', '/api/preset', { id: 'force_charge', powerW: pwr });
      showSnack(`Zwangsladung (${pwr} W) gestartet.`);
    } catch (e) { showSnack(e.message); }
  };

  function renderEnergy() {
    const s = state.telemetry || {};
    el('fc-state-badge').textContent = s.socStrategyCode === 2
      ? `Extern (${Math.round(s.batteryPowerExternW || 0)} W)`
      : (s.socStrategyLabel || 'Normal');

    const tc = (state.tariff && state.tariff.config) || {};
    if (document.activeElement !== el('tf-surcharge') && document.activeElement !== el('tf-tibber-token') &&
        document.activeElement !== el('tf-target-soc') && document.activeElement !== el('tf-power') &&
        document.activeElement !== el('tf-hold-max')) {
      el('tf-provider').value = String(tc.provider ?? 0);
      el('tf-surcharge').value = tc.surchargeCtKwh ?? 14.5;
      el('tf-vat').value = tc.vatPct ?? 19;
      el('tf-charge-max').value = tc.chargeMaxCt ?? 20;
      el('tf-target-soc').value = tc.chargeTargetSoc ?? 85;
      el('tf-power').value = tc.chargePowerW ?? 2500;
      el('tf-hold-max').value = tc.holdMaxCt ?? 25;
      el('tf-enabled-sw').classList.toggle('on', !!tc.enabled);
      el('tf-hold-sw').classList.toggle('on', tc.holdDischargeEnabled !== false);
      el('tf-tibber-token').placeholder = tc.hasTibberToken ? 'Gespeichert (leer lassen zum Behalten)' : 'Nur bei Tibber';
    }

    const slots = (state.tariff && state.tariff.slots) || [];
    const bars = el('tariff-bars');
    if (slots.length === 0) {
      bars.innerHTML = '';
      el('tariff-status').textContent = state.tariff.error || 'Noch keine Tarifdaten geladen.';
      return;
    }
    const maxCt = Math.max(10, ...slots.map(x => Math.max(0, x.grossCtKwh)));
    const chargeMax = Number(tc.chargeMaxCt ?? 20);
    bars.innerHTML = slots.slice(0, 24).map(x => {
      const h = Math.max(6, Math.round((Math.max(0, x.grossCtKwh) / maxCt) * 84));
      const color = x.grossCtKwh <= chargeMax ? '#10b981' : '#2d9cdb';
      const hh = new Date(x.startEpochSec * 1000).getHours();
      return `<div class="tariff-bar-col" title="${fmtNum(x.grossCtKwh, 1)} ct/kWh">
        <div class="tariff-bar" style="height:${h}px;background:${color}"></div>
        <span class="muted" style="font-size:12px;">${String(hh).padStart(2, '0')}</span>
      </div>`;
    }).join('');
    el('tariff-status').textContent = `${slots.length} Preis-Slots geladen${state.tariff.decision ? ' · ' + state.tariff.decision : ''}`;
  }

  window.refreshTariff = async () => {
    try { await api('POST', '/api/tariff/refresh'); showSnack('Tarifpreise werden geladen…'); }
    catch (e) { showSnack(e.message); }
  };

  window.saveTariffConfig = async () => {
    try {
      const payload = {
        enabled: el('tf-enabled-sw').classList.contains('on'),
        provider: Number(el('tf-provider').value),
        surchargeCtKwh: Number(el('tf-surcharge').value),
        vatPct: Number(el('tf-vat').value),
        chargeMaxCt: Number(el('tf-charge-max').value),
        chargeTargetSoc: Number(el('tf-target-soc').value),
        chargePowerW: Number(el('tf-power').value),
        holdDischargeEnabled: el('tf-hold-sw').classList.contains('on'),
        holdMaxCt: Number(el('tf-hold-max').value),
      };
      const tok = el('tf-tibber-token').value.trim();
      if (tok) payload.tibberToken = tok;
      await api('POST', '/api/tariff/config', payload);
      el('tf-tibber-token').value = '';
      showSnack('Tarif-Einstellungen gespeichert.');
    } catch (e) { showSnack(e.message); }
  };

  // Rendering: Settings & Schedule
  function modeColor(mode) {
    if (mode === 0) return 'rgba(235,152,14,0.34)';
    if (mode === 1) return 'rgba(225,68,88,0.30)';
    if (mode === 2) return 'rgba(16,185,129,0.32)';
    return 'rgba(45,156,219,0.28)';
  }

  function renderSettingsValues() {
    const s = state.telemetry || {};
    if (!s.valid) return;
    if (document.activeElement.tagName !== 'INPUT' && document.activeElement.tagName !== 'SELECT') {
      el('p-soc-min').value = Math.round(s.batterySocMinPct || 0);
      el('p-soc-max').value = Math.round(s.batterySocMaxPct || 97);
      el('p-soc-isl').value = Math.round(s.batterySocMinIslandPct || 7);
      el('p-soc-target').value = Math.round(s.socTargetSetPct || 0);
      el('p-soc-strat').value = String(s.socStrategyCode ?? 4);
      el('p-use-grid-sw').classList.toggle('on', !!s.useGridPowerEnable);
      el('p-cal-int').value = s.batteryCalibIntervalDays ?? 90;
      el('p-cal-adv').value = s.batteryCalibDaysInAdvance ?? 0;
      el('p-cal-chg').value = Math.round(s.batteryCalibChargeW || 0);
      el('p-cal-dis').value = Math.round(s.batteryCalibDischargeW || 0);
      if (s.relay) {
        el('p-rel-mode').value = String(s.relay.mode ?? 0);
        el('p-rel-eval').value = String(s.relay.evalValue ?? 0);
        el('p-rel-on').value = Math.round(s.relay.onThresholdW || 0);
        el('p-rel-off').value = Math.round(s.relay.offThresholdW || 0);
        el('p-rel-ond').value = Math.round(s.relay.onDelayS || 0);
        el('p-rel-offd').value = Math.round(s.relay.offDelayS || 0);
      }
      el('p-max-solar').value = Math.round(s.maxSolarWp || 0);
      el('p-max-feed').value = Math.round(s.maxGridFeedW || 0);
      el('p-pwr-red').value = Number(((s.powerReductionRatio ?? 1) * 100).toFixed(1));
      el('p-disp-b').value = s.displayBrightness ?? 128;
      el('p-disp-c').value = s.displayContrast ?? 128;
      el('p-disp-rot-sw').classList.toggle('on', !!s.displayRotated);
    }
    renderSchedule();
  }

  function renderSchedule() {
    const slots = (state.telemetry && state.telemetry.scheduleSlots) || [];
    const tl = el('sched-timeline');
    const ruler = `<div class="tl-ruler">${[0, 4, 8, 12, 16, 20, 24].map(h => `<span>${String(h).padStart(2, '0')}</span>`).join('')}</div>`;
    const rows = DAYS.map((day, dIdx) => {
      const daySlots = slots
        .filter(s => s.valid && s.enabled && (!s.useWeekdays || (s.weekdayMask & (1 << dIdx))))
        .sort((a, b) => a.timeOfDaySec - b.timeOfDaySec);
      const blocks = daySlots.map((s, pos) => {
        const next = pos < daySlots.length - 1 ? daySlots[pos + 1].timeOfDaySec : 86400;
        const left = (s.timeOfDaySec / 86400) * 100;
        const width = Math.max(5, ((next - s.timeOfDaySec) / 86400) * 100);
        const hh = String(Math.floor(s.timeOfDaySec / 3600)).padStart(2, '0');
        const mm = String(Math.floor((s.timeOfDaySec % 3600) / 60)).padStart(2, '0');
        const txt = s.mode === 2 ? `SOC ${Math.round(s.paramValue * 100)}%` : s.mode === 3 ? 'Intern' : `${hh}:${mm} ${Math.round(s.paramValue)}W`;
        return `<button type="button" class="tl-block${s.index === selectedSlotIdx ? ' selected' : ''}"
          style="left:${left}%;width:${width}%;background:${modeColor(s.mode)}"
          onclick="selectScheduleSlot(${s.index})">${esc(txt)}</button>`;
      }).join('');
      return `<div class="tl-row"><div class="tl-day">${day}</div><div class="tl-track">${blocks}</div></div>`;
    }).join('');
    tl.innerHTML = ruler + rows;

    el('sched-slot-chips').innerHTML = Array.from({ length: 10 }, (_, i) => {
      const s = slots.find(x => x.index === i);
      const active = i === selectedSlotIdx;
      const lbl = s && s.valid ? `#${i}: ${s.modeLabel || ''}` : `#${i}: leer`;
      return `<button type="button" class="chip${active ? ' active' : ''}" style="padding:6px 10px;" onclick="selectScheduleSlot(${i})">${esc(lbl)}</button>`;
    }).join('');

    loadSlotIntoEditor(selectedSlotIdx);
  }

  function loadSlotIntoEditor(idx) {
    const s = ((state.telemetry && state.telemetry.scheduleSlots) || []).find(x => x.index === idx) || {
      index: idx, valid: false, enabled: true, mode: 0, useWeekdays: true, weekdayMask: 0x7F, timeOfDaySec: 3600, paramValue: 2000
    };
    el('sched-editor-title').textContent = `Slot ${idx} (schedule[${idx}])`;
    el('sched-slot0-hint').classList.toggle('hidden', idx !== 0);
    el('sched-use-days-sw').classList.toggle('on', s.valid ? !!s.useWeekdays : true);
    el('sched-enabled-sw').classList.toggle('on', s.valid ? !!s.enabled : true);
    el('sched-mode').value = String(s.mode ?? 0);
    const hh = String(Math.floor((s.timeOfDaySec || 0) / 3600)).padStart(2, '0');
    const mm = String(Math.floor(((s.timeOfDaySec || 0) % 3600) / 60)).padStart(2, '0');
    el('sched-time').value = `${hh}:${mm}`;
    el('sched-val').value = s.mode === 2 ? Math.round((s.paramValue || 0) * 100) : Math.round(s.paramValue || 0);
    editSlotDays = DAYS.map((_, d) => !!((s.weekdayMask ?? 0x7F) & (1 << d)));
    renderEditDays();
    updateSchedValueLabel();
  }

  function renderEditDays() {
    const canWrite = !!state.auth.canWrite;
    el('sched-days').innerHTML = DAYS.map((d, i) =>
      `<button type="button" class="day-pill${editSlotDays[i] ? ' on' : ''}" ${canWrite ? '' : 'disabled'} onclick="toggleEditDay(${i})">${d}</button>`
    ).join('');
  }

  window.toggleEditDay = i => {
    editSlotDays[i] = !editSlotDays[i];
    renderEditDays();
  };

  window.setSchedDayMask = mask => {
    editSlotDays = DAYS.map((_, i) => !!(mask & (1 << i)));
    renderEditDays();
  };

  window.selectScheduleSlot = idx => {
    selectedSlotIdx = idx;
    renderSchedule();
  };

  window.updateSchedValueLabel = () => {
    const m = Number(el('sched-mode').value);
    el('sched-val-lbl').textContent = m === 2 ? 'Ziel-SOC (%)' : m === 3 ? '— (Intern)' : 'Leistung (W)';
  };

  window.saveScheduleSlot = async () => {
    const mode = Number(el('sched-mode').value);
    const [hh, mm] = (el('sched-time').value || '00:00').split(':').map(Number);
    let mask = 0;
    editSlotDays.forEach((on, i) => { if (on) mask |= (1 << i); });
    const rawVal = Number(el('sched-val').value) || 0;
    try {
      await api('POST', '/api/schedule', {
        index: selectedSlotIdx,
        valid: true,
        enabled: el('sched-enabled-sw').classList.contains('on'),
        mode,
        useWeekdays: el('sched-use-days-sw').classList.contains('on'),
        weekdayMask: mask,
        timeOfDaySec: (hh * 3600) + (mm * 60),
        paramValue: mode === 2 ? rawVal / 100 : (mode === 3 ? 0 : rawVal),
      });
      showSnack(`Zeitplan-Slot ${selectedSlotIdx} gesendet.`);
    } catch (e) { showSnack(e.message); }
  };

  window.deleteScheduleSlot = async () => {
    try {
      await api('POST', '/api/schedule', { index: selectedSlotIdx, valid: false, enabled: false, mode: 0, useWeekdays: false, weekdayMask: 0, timeOfDaySec: 0, paramValue: 0 });
      showSnack(`Zeitplan-Slot ${selectedSlotIdx} gelöscht.`);
    } catch (e) { showSnack(e.message); }
  };

  window.writeParam = async (oid, value) => {
    try {
      await api('POST', '/api/write', { oid, value });
      showSnack(`Schreibbefehl für ${oid} gesendet.`);
    } catch (e) { showSnack(e.message); }
  };

  window.toggleUseGridPower = async () => {
    const sw = el('p-use-grid-sw');
    const next = !sw.classList.contains('on');
    sw.classList.toggle('on', next);
    await writeParam('0x36A9E9A6', next);
  };

  window.toggleDisplayRotate = async () => {
    const sw = el('p-disp-rot-sw');
    const next = !sw.classList.contains('on');
    sw.classList.toggle('on', next);
    await writeParam('0x67BF3003', next ? 1 : 0);
  };

  window.saveToFlash = async () => {
    try {
      await api('POST', '/api/flash');
      showSnack('Speichern ins WR-Flash angefordert.');
    } catch (e) { showSnack(e.message); }
  };

  // History / Economics / Archive
  function renderEconomics() {
    const ec = state.economics || {};
    const tot = ec.total || {};
    const yr = ec.year || {};
    el('econ-total').textContent = `${fmtNum(tot.totalBenefitEur || 0, 2)} €`;
    el('econ-year').textContent = `${fmtNum(yr.totalBenefitEur || 0, 2)} €`;
    if (document.activeElement !== el('ec-grid')) el('ec-grid').value = (ec.config && ec.config.gridPriceCtKwh) ?? 32;
    if (document.activeElement !== el('ec-feed')) el('ec-feed').value = (ec.config && ec.config.feedInCtKwh) ?? 8.2;
    if (document.activeElement !== el('ec-cost')) el('ec-cost').value = (ec.config && ec.config.systemCostEur) ?? 0;
    const cost = Number((ec.config && ec.config.systemCostEur) || 0);
    const benefit = Number(tot.totalBenefitEur || 0);
    if (cost > 0) {
      const pct = Math.min(100, (benefit / cost) * 100);
      const rest = Math.max(0, cost - benefit);
      el('econ-amort').textContent = `${fmtNum(pct, 1)} % (Rest ${fmtNum(rest, 0)} €)`;
    } else {
      el('econ-amort').textContent = 'Kosten eintragen';
    }
  }

  window.saveEconomics = async () => {
    try {
      state.economics = await api('POST', '/api/economics', {
        gridPriceCtKwh: Number(el('ec-grid').value),
        feedInCtKwh: Number(el('ec-feed').value),
        systemCostEur: Number(el('ec-cost').value) || 0,
      });
      renderEconomics();
      showSnack('Tarife gespeichert.');
    } catch (e) { showSnack(e.message); }
  };

  window.setArchiveView = view => {
    archiveView = view;
    document.querySelectorAll('[data-arc]').forEach(b => b.classList.toggle('active', b.dataset.arc === view));
    renderArchiveTable();
  };

  function renderArchiveTable() {
    if (!lastArchiveData) return;
    const thead = el('arc-thead');
    const tbody = el('arc-daily-body');
    if (archiveView === 'monthly') {
      thead.innerHTML = '<tr><th>Monat</th><th class="num">Tage</th><th class="num">PV kWh</th><th class="num">Haus kWh</th><th class="num">Ersp. €</th></tr>';
      const rows = (lastArchiveData.monthly || []).slice(-24).reverse();
      tbody.innerHTML = rows.length
        ? rows.map(r => `<tr><td>${esc(r.yearMonth)}</td><td class="num">${r.days}</td><td class="num">${fmtNum(r.pvKwh, 1)}</td><td class="num">${fmtNum(r.loadKwh, 1)}</td><td class="num">${fmtNum(r.savingsEur, 2)}</td></tr>`).join('')
        : '<tr><td colspan="5" class="muted">Noch keine Archiv-Monate aufgezeichnet.</td></tr>';
    } else {
      thead.innerHTML = '<tr><th>Tag</th><th class="num">PV kWh</th><th class="num">Haus kWh</th><th class="num">Bezug kWh</th><th class="num">Ersp. €</th></tr>';
      const rows = (lastArchiveData.daily || []).slice(-14).reverse();
      tbody.innerHTML = rows.length
        ? rows.map(r => `<tr><td>${esc(r.day)}</td><td class="num">${fmtNum(r.pvKwh, 1)}</td><td class="num">${fmtNum(r.loadKwh, 1)}</td><td class="num">${fmtNum(r.gridLoadKwh, 1)}</td><td class="num">${fmtNum(r.savingsEur, 2)}</td></tr>`).join('')
        : '<tr><td colspan="5" class="muted">Noch keine Archiv-Tage aufgezeichnet.</td></tr>';
    }
  }

  window.loadArchive = async () => {
    try {
      lastArchiveData = await api('GET', '/api/archive/summary');
      el('arc-samples').textContent = String(lastArchiveData.samples ?? 0);
      el('arc-size').textContent = `${fmtNum((lastArchiveData.sizeBytes || 0) / (1024 * 1024), 2)} MB`;
      renderArchiveTable();
    } catch (e) { showSnack(e.message); }
  };

  function initTimeseriesControls() {
    const sel = el('ts-channel');
    if (sel && sel.options.length === 0) {
      sel.innerHTML = LOGGER_CHANNELS.map((c, i) => `<option value="${i}">${esc(c.label)}</option>`).join('');
    }
    const dt = el('ts-end-date');
    if (dt && !dt.value) {
      dt.value = new Date().toISOString().slice(0, 10);
    }
  }

  window.fetchTimeseries = async () => {
    initTimeseriesControls();
    const idx = Number(el('ts-channel').value) || 0;
    const ch = LOGGER_CHANNELS[idx] || LOGGER_CHANNELS[0];
    lastTimeseriesMeta = ch;
    const dateVal = el('ts-end-date').value || new Date().toISOString().slice(0, 10);
    const endSec = Math.floor(new Date(`${dateVal}T23:59:59Z`).getTime() / 1000);
    el('ts-status').textContent = `Lade „${ch.label}“ vom Wechselrichter…`;
    try {
      await api('POST', '/api/history/timeseries', { oidName: ch.oidName, endEpochSec: endSec });
    } catch (e) {
      el('ts-status').textContent = `Fehler: ${e.message}`;
      showSnack(e.message);
    }
  };

  function renderTimeseries() {
    const pts = lastTimeseriesPts || [];
    const svg = el('ts-chart');
    const tbody = el('ts-table-body');
    if (pts.length === 0) {
      svg.innerHTML = '<text x="300" y="94" text-anchor="middle" fill="var(--md-on-muted)" font-size="13">Keine Datenpunkte geladen.</text>';
      tbody.innerHTML = '<tr><td colspan="2" class="muted">Kanal wählen und „Aus WR laden“ klicken.</td></tr>';
      return;
    }
    const w = 600, h = 180, pl = 52, pr = 12, pt = 14, pb = 26;
    const iw = w - pl - pr, ih = h - pt - pb;
    const maxV = Math.max(1, ...pts.map(p => Math.abs(p.v || 0)));
    const yFor = v => pt + ih - (Math.max(0, v) / maxV) * ih;
    let bodySvg = '';
    if (lastTimeseriesMeta.bar) {
      const bw = Math.max(2, (iw / pts.length) - 2);
      bodySvg = pts.map((p, i) => {
        const x = pl + (i / pts.length) * iw;
        const y = yFor(p.v || 0);
        return `<rect x="${x.toFixed(1)}" y="${y.toFixed(1)}" width="${bw.toFixed(1)}" height="${Math.max(1, pt + ih - y).toFixed(1)}" rx="2" fill="#2d9cdb" fill-opacity="0.82"/>`;
      }).join('');
    } else {
      const d = pts.map((p, i) => `${i === 0 ? 'M' : 'L'}${(pl + (i / Math.max(1, pts.length - 1)) * iw).toFixed(1)} ${yFor(p.v || 0).toFixed(1)}`).join(' ');
      bodySvg = `<path d="${d}" fill="none" stroke="#2d9cdb" stroke-width="2" stroke-linejoin="round"/>`;
    }
    svg.innerHTML = `
      <line x1="${pl}" y1="${pt}" x2="${w - pr}" y2="${pt}" stroke="var(--md-outline-soft)"/>
      <line x1="${pl}" y1="${pt + ih}" x2="${w - pr}" y2="${pt + ih}" stroke="var(--md-outline)"/>
      <text x="${pl - 6}" y="${pt + 4}" text-anchor="end" fill="var(--md-on-muted)" font-size="12">${fmtNum(maxV, 0)}</text>
      <text x="${pl - 6}" y="${pt + ih + 4}" text-anchor="end" fill="var(--md-on-muted)" font-size="12">0</text>
      <text x="${pl}" y="${h - 6}" text-anchor="start" fill="var(--md-on-muted)" font-size="12">${esc(fmtDateTimeSec(pts[0].t))}</text>
      <text x="${w - pr}" y="${h - 6}" text-anchor="end" fill="var(--md-on-muted)" font-size="12">${esc(fmtDateTimeSec(pts[pts.length - 1].t))}</text>
      ${bodySvg}
    `;
    const unit = lastTimeseriesMeta.unit || '';
    tbody.innerHTML = pts.slice(-120).reverse().map(p =>
      `<tr><td class="tabular">${esc(fmtDateTimeSec(p.t))}</td><td class="num">${fmtNum(p.v, 2)} ${esc(unit)}</td></tr>`
    ).join('');
  }

  function downloadFile(filename, content, mime) {
    const blob = new Blob([content], { type: mime });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    a.remove();
    URL.revokeObjectURL(a.href);
  }

  window.exportTimeseriesCsv = () => {
    if (!lastTimeseriesPts.length) return showSnack('Keine Verlaufsdaten geladen.');
    const lines = ['timestamp_epoch,timestamp_iso,value,unit'];
    lastTimeseriesPts.forEach(p => {
      lines.push(`${p.t},${new Date(p.t * 1000).toISOString()},${p.v},${lastTimeseriesMeta.unit}`);
    });
    downloadFile('rct-timeseries.csv', lines.join('\n'), 'text/csv;charset=utf-8');
  };

  window.exportTimeseriesJson = () => {
    if (!lastTimeseriesPts.length) return showSnack('Keine Verlaufsdaten geladen.');
    downloadFile('rct-timeseries.json', JSON.stringify({ channel: lastTimeseriesMeta, points: lastTimeseriesPts }, null, 2), 'application/json;charset=utf-8');
  };

  window.fetchEventLog = async (older = false) => {
    try {
      const payload = { append: !!older };
      if (older && state.eventLog && state.eventLog.length > 0) {
        payload.endEpochSec = state.eventLog[state.eventLog.length - 1].timestampSec;
      }
      await api('POST', '/api/history/events', payload);
      showSnack(older ? 'Lade ältere Ereignisse…' : 'Ereignis-Historie wird aus WR geladen…');
    } catch (e) { showSnack(e.message); }
  };

  function renderEventLog() {
    const rows = state.eventLog || [];
    el('btn-older-events').disabled = rows.length === 0;
    el('event-log-body').innerHTML = rows.length
      ? rows.slice(0, 120).map(e => `<tr><td class="tabular">${esc(fmtDateTimeSec(e.timestampSec))}</td><td>${esc(e.typeLabel)}</td><td>${esc(e.elem2Label)}</td><td class="num">${e.elem3}</td><td class="num">${e.elem4}</td></tr>`).join('')
      : `<tr><td colspan="5" class="muted">Noch keine Ereignisse geladen.</td></tr>`;
  }

  // Grid & Diagnostics
  function renderGrid() {
    const s = state.telemetry || {};
    el('grid-freq').textContent = s.valid ? `${fmtNum(s.gridFreqHz, 2)} Hz` : '— Hz';
    el('grid-phase-body').innerHTML = [
      ['L1', s.gridVoltageL1, s.acPowerL1, s.loadPowerL1, s.gridPowerL1],
      ['L2', s.gridVoltageL2, s.acPowerL2, s.loadPowerL2, s.gridPowerL2],
      ['L3', s.gridVoltageL3, s.acPowerL3, s.loadPowerL3, s.gridPowerL3],
    ].map(([p, v, ac, l, g]) => `<tr><td><strong>${p}</strong></td><td class="num">${fmtNum(v, 1)} V</td><td class="num">${fmtW(ac)}</td><td class="num">${fmtW(l)}</td><td class="num">${fmtW(g)}</td></tr>`).join('');

    el('diag-tiles').innerHTML = [
      ['Core-Temp.', `${fmtNum(s.tempCoreC, 1)} °C`],
      ['Kühlkörper 1 / 2', `${fmtNum(s.tempSink1C, 1)} / ${fmtNum(s.tempSink2C, 1)} °C`],
      ['Isolation Riso', `${fmtNum(s.isoRisoMOhm, 2)} MΩ`],
      ['Flash-Schreibzyklen', String(s.flashWriteCycles ?? 0)],
    ].map(([k, v]) => `<div class="card-low"><div class="muted" style="font-size:12px;">${k}</div><div class="tabular" style="font-size:17px;font-weight:600;">${v}</div></div>`).join('');

    const np = s.netPrivacy || {};
    el('net-privacy-tiles').innerHTML = [
      ['WR-IP', np.ip || '—'],
      ['Gateway', np.gateway || '—'],
      ['Cloud-Server', np.connectToServer ? 'Aktiv' : 'Aus'],
      ['Service-Zugang', np.connectToService ? 'Aktiv' : 'Aus'],
    ].map(([k, v]) => `<div class="card-low"><div class="muted" style="font-size:12px;">${k}</div><div class="tabular" style="font-weight:600;">${esc(v)}</div></div>`).join('');

    el('energy-balance-body').innerHTML = [
      ['PV-Erzeugung', s.pvDayTotalKwh, s.ePvMonth, s.ePvYear, s.ePvTotal],
      ['AC Wechselrichter', s.eAcDay, s.eAcMonth, s.eAcYear, s.eAcTotal],
      ['Hausverbrauch', s.eLoadDay, s.eLoadMonth, s.eLoadYear, s.eLoadTotal],
      ['Netzbezug', s.eGridLoadDay, s.eGridLoadMonth, s.eGridLoadYear, s.eGridLoadTotal],
      ['Netzeinspeisung', s.eGridFeedDay, s.eGridFeedMonth, s.eGridFeedYear, s.eGridFeedTotal],
    ].map(([label, d, m, y, t]) =>
      `<tr><td><strong>${label}</strong></td><td class="num">${fmtNum(d, 1)}</td><td class="num">${fmtNum(m, 1)}</td><td class="num">${fmtNum(y, 1)}</td><td class="num">${fmtNum(t, 1)}</td></tr>`
    ).join('');
  }

  // OID Explorer
  async function loadRegistry() {
    try {
      const data = await api('GET', '/api/registry');
      registry = data.oids || [];
      el('nav-oid-count').textContent = String(registry.length);
      const groups = [...new Set(registry.map(o => o.group).filter(Boolean))].sort();
      el('oid-group').innerHTML = `<option value="">Alle Gruppen</option>` + groups.map(g => `<option value="${esc(g)}">${esc(g)}</option>`).join('');
      renderRegistry();
    } catch (e) { showSnack(e.message); }
  }

  window.renderRegistry = () => {
    const q = (el('oid-search').value || '').trim().toLowerCase();
    const grp = el('oid-group').value;
    const matches = registry.filter(o => {
      if (grp && o.group !== grp) return false;
      if (!q) return true;
      return o.id.toLowerCase().includes(q) || o.name.toLowerCase().includes(q) || (o.desc || '').toLowerCase().includes(q);
    }).slice(0, 80);
    lastVisibleOids = matches.slice(0, 35).map(o => o.id);
    const canHeiphoss = !!state.auth.canWrite && Number(state.auth.role) === 2;
    el('oid-write-hint').textContent = canHeiphoss ? 'Heiphoss-Schreiben aktiv' : 'Schreiben im Heiphoss-Modus';

    el('oid-table-body').innerHTML = matches.map(o => {
      const val = oidLastValues[o.id] || '—';
      return `<tr>
        <td class="tabular"><code>${esc(o.id)}</code></td>
        <td><strong>${esc(o.name)}</strong><div class="muted">${esc(o.desc || '')}</div></td>
        <td>${esc(o.resType)}</td>
        <td class="tabular">${esc(val)}</td>
        <td style="white-space:nowrap;">
          <button type="button" class="btn btn-tonal btn-sm" onclick="readSingleOid('${esc(o.id)}')">Lesen</button>
          <button type="button" class="btn btn-danger btn-sm" ${canHeiphoss ? '' : 'disabled'} onclick="writeOidPrompt('${esc(o.id)}','${esc(o.name)}')">Schreiben</button>
        </td>
      </tr>`;
    }).join('');
  };

  window.readSingleOid = async oid => {
    try { await api('POST', '/api/oids/read', { oids: [oid] }); showSnack(`Lese ${oid}…`); }
    catch (e) { showSnack(e.message); }
  };

  window.readVisibleOids = async () => {
    if (!lastVisibleOids.length) return showSnack('Keine sichtbaren OIDs.');
    try { await api('POST', '/api/oids/read', { oids: lastVisibleOids }); showSnack(`Lese ${lastVisibleOids.length} sichtbare OIDs…`); }
    catch (e) { showSnack(e.message); }
  };

  window.writeOidPrompt = async (oid, name) => {
    const val = prompt(`Neuen Wert für ${name} (${oid}) eingeben (z. B. Zahl, true/false oder hex:...):`, oidLastValues[oid] || '');
    if (val === null) return;
    await writeParam(oid, val);
  };

  // Proxy & Logs
  function renderProxy() {
    const p = state.proxy || {};
    const cfg = state.config || {};
    const clients = p.clients || [];
    el('nav-proxy-clients').textContent = String(clients.length);
    el('footer-proxy').textContent = p.running ? `Aktiv (:${p.boundPort})` : 'Aus';
    el('footer-upstream').textContent = cfg.upstreamHost ? `${cfg.upstreamHost}:${cfg.upstreamPort}` : 'nicht gesetzt';
    el('proxy-subtitle').textContent = p.running
      ? `Port ${p.boundPort} → ${cfg.upstreamHost || '—'}:${cfg.upstreamPort || 8899} · Upstream ${p.upstreamConnected ? 'verbunden' : 'getrennt'}`
      : 'Proxy deaktiviert';
    el('proxy-ro-sw').classList.toggle('on', !!cfg.proxyReadOnly);
    if (document.activeElement !== el('px-allow-ips')) {
      el('px-allow-ips').value = Array.isArray(cfg.proxyWriteAllowIps) ? cfg.proxyWriteAllowIps.join(', ') : '';
    }
    el('px-cache-ttl').textContent = `Cache: ${cfg.liveCacheMs ?? 2500} ms / ${Math.round((cfg.slowCacheMs ?? 30000) / 1000)} s`;

    el('px-clients').textContent = String(clients.length);
    const pct = p.totalRequests > 0 ? Math.round((p.cacheHits / p.totalRequests) * 100) : 0;
    el('px-hitrate').textContent = `${pct} %`;
    el('px-reqs').textContent = String(Math.round(p.totalRequests || 0));
    el('px-blocked').textContent = String(Math.round(p.blockedWrites || 0));

    el('px-clients-body').innerHTML = clients.length
      ? clients.map(c => `<tr><td class="tabular">${esc(c.peerIp)}</td><td class="num">${c.peerPort}</td><td class="num">${c.requests}</td><td class="num">${c.cacheHits}</td><td class="num">${c.blockedWrites}</td></tr>`).join('')
      : `<tr><td colspan="5" class="muted">Keine externen Clients verbunden.</td></tr>`;

    el('server-logs').innerHTML = (state.logs || []).slice(-80).reverse().map(l =>
      `<div><span class="muted">${fmtTime(l.t)}</span> <strong>[${esc(l.level)}]</strong> ${esc(l.message)}</div>`
    ).join('');
  }

  window.toggleProxyReadOnly = async () => {
    const next = !state.config.proxyReadOnly;
    try {
      const res = await api('POST', '/api/proxy/config', { readOnly: next });
      state.config.proxyReadOnly = !!res.readOnly;
      renderProxy();
      showSnack(`Proxy Read-Only ${next ? 'aktiviert' : 'deaktiviert'}.`);
    } catch (e) { showSnack(e.message); }
  };

  window.saveProxyAllowIps = async () => {
    const ips = (el('px-allow-ips').value || '').split(',').map(s => s.trim()).filter(Boolean);
    try {
      await api('POST', '/api/proxy/config', { writeAllowIps: ips });
      state.config.proxyWriteAllowIps = ips;
      renderProxy();
      showSnack('Write-Allow-IPs gespeichert.');
    } catch (e) { showSnack(e.message); }
  };

  // Server Config, Snapshots & Backups
  function renderServerConfig() {
    const c = state.config || {};
    if (document.activeElement !== el('srv-host')) el('srv-host').value = c.upstreamHost || '';
    if (document.activeElement !== el('srv-port')) el('srv-port').value = c.upstreamPort || 8899;
    if (document.activeElement !== el('srv-poll')) el('srv-poll').value = c.pollIntervalMs ?? 3000;
    el('srv-proxy-sw').classList.toggle('on', c.proxyEnabled !== false);
  }

  window.saveServerConfig = async () => {
    try {
      const res = await api('POST', '/api/server/config', {
        upstreamHost: el('srv-host').value.trim(),
        upstreamPort: Number(el('srv-port').value) || 8899,
        pollIntervalMs: Number(el('srv-poll').value) || 3000,
        proxyEnabled: el('srv-proxy-sw').classList.contains('on'),
      });
      state.config = res.config;
      renderProxy();
      showSnack('Server-Konfiguration gespeichert.');
    } catch (e) { showSnack(e.message); }
  };

  window.startLanScan = async () => {
    try { await api('POST', '/api/lan-scan'); el('lan-scan-results').textContent = 'Suche im lokalen Netzwerk…'; }
    catch (e) { showSnack(e.message); }
  };

  window.loadSnapshots = async () => {
    try {
      const data = await api('GET', '/api/snapshots');
      const snaps = data.snapshots || [];
      el('snapshots-list').innerHTML = snaps.length
        ? snaps.map(s => `<div class="param-row"><span><strong>${esc(s.label)}</strong> · <span class="muted">${esc(s.timestampIso)}</span></span><span class="badge">${s.entryCount} OIDs</span></div>`).join('')
        : `<div class="muted" style="font-size:12px;">Noch keine Snapshots vorhanden.</div>`;
      const opts = snaps.map(s => `<option value="${esc(s.filePath)}">${esc(s.label)}</option>`).join('');
      el('diff-a').innerHTML = opts;
      el('diff-b').innerHTML = opts;
    } catch (e) { showSnack(e.message); }
  };

  window.captureSnapshot = async () => {
    const label = (el('snap-label').value || '').trim();
    try {
      await api('POST', '/api/snapshots/capture', label ? { label } : {});
      el('snap-label').value = '';
      showSnack('Komplett-Snapshot wird erstellt…');
    } catch (e) { showSnack(e.message); }
  };

  window.compareSnapshots = async () => {
    const a = el('diff-a').value, b = el('diff-b').value;
    if (!a || !b) return;
    lastDiffPathA = a;
    try {
      const res = await api('GET', `/api/snapshots/diff?a=${encodeURIComponent(a)}&b=${encodeURIComponent(b)}&onlyChanged=1`);
      lastDiffRows = res.rows || [];
      const canWrite = !!state.auth.canWrite;
      el('diff-body').innerHTML = lastDiffRows.length
        ? lastDiffRows.map((r, i) => `<tr>
            <td>${esc(r.name)}</td>
            <td>${esc(r.displayA)}</td>
            <td>${esc(r.displayB)}</td>
            <td><button type="button" class="btn btn-primary-tonal btn-sm write-ctrl" ${canWrite ? '' : 'disabled'} onclick="restoreSnapshotEntry(${i})">Aus A laden</button></td>
          </tr>`).join('')
        : `<tr><td colspan="4" class="muted">Keine Unterschiede.</td></tr>`;
    } catch (e) { showSnack(e.message); }
  };

  window.restoreSnapshotEntry = async idx => {
    const r = lastDiffRows[idx];
    if (!r || !lastDiffPathA) return;
    if (!confirm(`Wert für „${r.name}“ auf „${r.displayA}“ aus Snapshot A zurücksetzen?`)) return;
    try {
      const res = await api('POST', '/api/snapshots/restore', { filePath: lastDiffPathA, oid: r.oid });
      showSnack(`Snapshot-Rollback angefordert: ${res.name} → ${res.display}`);
    } catch (e) { showSnack(e.message); }
  };

  let loadedBackups = [];

  window.loadBackups = async () => {
    try {
      const data = await api('GET', '/api/backups');
      loadedBackups = (data.backups || []).slice(0, 50);
      const canWrite = !!state.auth.canWrite;
      el('backups-body').innerHTML = loadedBackups.length
        ? loadedBackups.map((b, i) => {
            const hasOld = b.oldValue !== null && b.oldValue !== undefined;
            const changeTxt = `${esc(b.oldDisplay || '—')} → ${esc(b.newDisplay || '—')}`;
            return `<tr>
              <td class="tabular">${esc(b.timestampIso)}</td>
              <td>${esc(b.oidName)}</td>
              <td>${changeTxt}</td>
              <td style="white-space:nowrap;">
                <button type="button" class="btn btn-primary-tonal btn-sm write-ctrl" ${(!canWrite || !hasOld) ? 'disabled' : ''} onclick="restoreBackup(${i})">Wiederherstellen</button>
                <button type="button" class="btn btn-tonal btn-sm write-ctrl" ${!canWrite ? 'disabled' : ''} onclick="deleteBackup(${i})" title="Eintrag löschen">✕</button>
              </td>
            </tr>`;
          }).join('')
        : `<tr><td colspan="4" class="muted">Keine Backups vorhanden.</td></tr>`;
    } catch (e) { showSnack(e.message); }
  };

  window.restoreBackup = async idx => {
    const b = loadedBackups[idx];
    if (!b) return;
    if (!confirm(`Alten Wert für „${b.oidName}“ (${b.oldDisplay || '—'}) wirklich wiederherstellen?`)) return;
    try {
      const res = await api('POST', '/api/backups/restore', { filePath: b.filePath });
      showSnack(`Rollback angefordert: ${res.oidName} → ${res.oldDisplay}`);
    } catch (e) { showSnack(e.message); }
  };

  window.deleteBackup = async idx => {
    const b = loadedBackups[idx];
    if (!b) return;
    try {
      await api('POST', '/api/backups/delete', { filePath: b.filePath });
      showSnack('Backup-Eintrag gelöscht.');
      loadBackups();
    } catch (e) { showSnack(e.message); }
  };

  window.clearAllBackups = async () => {
    if (!confirm('Wirklich alle gespeicherten Vor-Schreib-Backups löschen?')) return;
    try {
      const res = await api('POST', '/api/backups/delete', { all: true });
      showSnack(`${res.deleted ?? 0} Backup-Einträge gelöscht.`);
      loadBackups();
    } catch (e) { showSnack(e.message); }
  };

  window.pollNow = async (slow, cells) => {
    try { await api('POST', '/api/poll', { includeSlow: !!slow, includeLiveCells: !!cells }); showSnack('Abfrage gestartet…'); }
    catch (e) { showSnack(e.message); }
  };

  function renderAll() {
    applyAuthUi();
    if (!state.auth.canRead) return;
    renderOverview();
    renderBattery();
    renderEnergy();
    renderSettingsValues();
    renderEconomics();
    renderEventLog();
    renderGrid();
    renderProxy();
    renderServerConfig();
  }

  function connectSse() {
    if (sse) sse.close();
    sse = new EventSource('/api/events');
    sse.onopen = () => { el('footer-sse').textContent = 'Verbunden'; };
    sse.onerror = () => { el('footer-sse').textContent = 'Wiederverb.…'; };

    sse.addEventListener('telemetry', ev => {
      state.telemetry = JSON.parse(ev.data);
      state.lastError = '';
      state.powerHistory.push({
        t: state.telemetry.updatedAtMs || Date.now(),
        pv: state.telemetry.pvTotalPower,
        load: state.telemetry.loadPowerSum,
        bat: state.telemetry.batteryPower,
        grid: state.telemetry.gridPowerSum,
      });
      if (state.powerHistory.length > 1440) state.powerHistory.shift();
      renderOverview();
      renderBattery();
      renderEnergy();
      renderGrid();
      renderSettingsValues();
    });

    sse.addEventListener('proxy', ev => {
      state.proxy = JSON.parse(ev.data);
      renderProxy();
    });

    sse.addEventListener('log', ev => {
      state.logs.push(JSON.parse(ev.data));
      if (state.logs.length > 200) state.logs.shift();
      renderProxy();
    });

    sse.addEventListener('write', ev => {
      const d = JSON.parse(ev.data);
      showSnack(d.message || (d.ok ? 'Gespeichert.' : 'Schreiben fehlgeschlagen.'));
      if (currentView === 'server') loadBackups();
    });

    sse.addEventListener('batchWrite', ev => {
      const d = JSON.parse(ev.data);
      showSnack(d.summary || (d.ok ? 'Batch gespeichert.' : 'Batch fehlgeschlagen.'));
      if (currentView === 'server') loadBackups();
    });

    sse.addEventListener('oidsRead', ev => {
      const d = JSON.parse(ev.data);
      (d.results || []).forEach(r => { oidLastValues[r.id] = r.ok ? r.displayText : `Fehler: ${r.error}`; });
      if (currentView === 'explorer') renderRegistry();
    });

    sse.addEventListener('events', ev => {
      const d = JSON.parse(ev.data);
      if (d.ok) { state.eventLog = d.entries || []; renderEventLog(); }
      else showSnack(d.error || 'Fehler beim Laden der Ereignis-Historie.');
    });

    sse.addEventListener('timeseries', ev => {
      const d = JSON.parse(ev.data);
      if (d.ok) {
        lastTimeseriesPts = d.points || [];
        el('ts-status').textContent = `Geladen: ${lastTimeseriesPts.length} Datenpunkte für „${lastTimeseriesMeta.label}“.`;
        renderTimeseries();
      } else {
        el('ts-status').textContent = `Fehler: ${d.error || 'Unbekannt'}`;
        showSnack(d.error || 'Fehler beim Laden der Verlaufsdaten.');
      }
    });

    sse.addEventListener('snapshot', ev => {
      const d = JSON.parse(ev.data);
      showSnack(d.ok ? `Snapshot „${d.label}“ gespeichert (${d.entryCount} OIDs).` : (d.error || 'Snapshot fehlgeschlagen.'));
      if (d.ok && currentView === 'server') loadSnapshots();
    });

    sse.addEventListener('flash', ev => {
      const d = JSON.parse(ev.data);
      showSnack(d.message || (d.ok ? 'Flash gespeichert.' : 'Flash-Fehler.'));
    });

    sse.addEventListener('lanScan', ev => {
      const d = JSON.parse(ev.data);
      const devs = d.devices || [];
      el('lan-scan-results').innerHTML = devs.length
        ? devs.map(x => `<button type="button" class="btn btn-tonal btn-sm" style="margin:4px 4px 0 0;" onclick="el('srv-host').value='${esc(x.ip)}';el('srv-port').value='${x.port}'">${esc(x.ip)}:${x.port} (${esc(x.deviceName || 'RCT')})</button>`).join('')
        : 'Keine Wechselrichter im LAN gefunden.';
    });

    sse.addEventListener('tariff', ev => {
      const d = JSON.parse(ev.data);
      state.tariff.slots = d.slots || [];
      state.tariff.error = d.error || '';
      renderEnergy();
    });
  }

  async function loadInitial() {
    try {
      state.auth = await api('GET', '/api/auth/status');
      applyAuthUi();
      if (state.auth.canRead) {
        const s = await api('GET', '/api/state');
        state = Object.assign(state, s);
        renderAll();
        connectSse();
      }
    } catch (e) {
      el('conn-text').textContent = 'Server nicht erreichbar';
      showSnack(e.message);
    }
  }

  initTheme();
  initTimeseriesControls();
  loadInitial();
})();
