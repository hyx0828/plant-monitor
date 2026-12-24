/* global mqtt */
(() => {
  'use strict';

  const $ = (id) => document.getElementById(id);
  const STORAGE_KEY = 'plant-dashboard-settings-v1';
  const MAX_POINTS = 240;
  const STALE_MS = 150000;
  const DEFAULTS = {
    broker: 'x1d96692.ala.cn-shenzhen.emqxsl.cn',
    port: '8084',
    path: '/mqtt',
    topic: 'plant-v1/e0-5a-1b-c7-e4-f4/sample',
    username: ''
  };

  const el = {
    pill: $('connPill'), dot: $('statusDot'), connText: $('connText'),
    lastUpdate: $('lastUpdate'), btnSettings: $('btnSettings'),
    panel: $('settingsPanel'), form: $('connForm'),
    broker: $('broker'), port: $('port'), path: $('path'), topic: $('topic'),
    username: $('username'), password: $('password'), remember: $('remember'),
    btnConnect: $('btnConnect'),
    soilCard: $('soilCard'), soilPct: $('soilPct'), soilRaw: $('soilRaw'),
    soilBadge: $('soilBadge'), soilBar: $('soilBar'), lux: $('lux'),
    calibrated: $('calibrated'), soilChart: $('soilChart'), luxChart: $('luxChart'),
    rawLog: $('rawLog'), clearLog: $('clearLog')
  };

  let client = null;
  let manualClose = false;
  let hadError = false;
  let points = [];
  let logEntries = [];
  let lastSampleAt = 0;
  let demoTimer = null;
  let demoActive = false;

  /* ---------- settings ---------- */

  function loadSettings() {
    let saved = {};
    try { saved = JSON.parse(localStorage.getItem(STORAGE_KEY) || '{}') || {}; } catch (_) { saved = {}; }
    el.broker.value = saved.broker || DEFAULTS.broker;
    el.port.value = saved.port || DEFAULTS.port;
    el.path.value = saved.path || DEFAULTS.path;
    el.topic.value = saved.topic || DEFAULTS.topic;
    el.username.value = saved.username || DEFAULTS.username;
    el.remember.checked = saved.remember !== false;
    return saved;
  }

  function saveSettings() {
    if (!el.remember.checked) {
      localStorage.removeItem(STORAGE_KEY);
      return;
    }
    localStorage.setItem(STORAGE_KEY, JSON.stringify({
      broker: el.broker.value.trim(),
      port: el.port.value.trim(),
      path: el.path.value.trim(),
      topic: el.topic.value.trim(),
      username: el.username.value,
      remember: true
    }));
  }

  /* ---------- status ---------- */

  function setStatus(kind, text) {
    el.pill.className = 'pill ' + kind;
    el.pill.textContent = kind === 'online' ? '已连接'
      : kind === 'connecting' ? '连接中…'
      : kind === 'error' ? '连接异常' : '未连接';
    el.dot.className = 'dot ' + kind;
    el.connText.textContent = text;
  }

  function updateConnectButton() {
    if (client) el.btnConnect.textContent = '断开连接';
    else el.btnConnect.textContent = '连接并订阅';
  }

  /* ---------- formatting ---------- */

  const pad = (n) => String(n).padStart(2, '0');
  const fmtTime = (ts) => {
    const d = new Date(ts);
    return `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;
  };
  const fmtHM = (ts) => {
    const d = new Date(ts);
    return `${pad(d.getHours())}:${pad(d.getMinutes())}`;
  };
  const numOrNull = (v) => {
    if (v === null || v === undefined || v === '') return null;
    const n = Number(v);
    return Number.isFinite(n) ? n : null;
  };

  /* ---------- data handling ---------- */

  function handlePayload(topic, payload) {
    let text = '';
    try { text = payload.toString('utf8'); } catch (_) { return; }
    let obj;
    try { obj = JSON.parse(text); } catch (_) { return; }
    if (!obj || typeof obj !== 'object') return;
    if (obj.type && obj.type !== 'sample') return;

    const soilPct = numOrNull(obj.soil_pct);
    const soilRaw = numOrNull(obj.soil_raw);
    const lux = numOrNull(obj.lux);
    if (soilPct === null && soilRaw === null && lux === null) return;

    const now = Date.now();
    points.push({ t: now, soil: soilPct, raw: soilRaw, lux });
    if (points.length > MAX_POINTS) points = points.slice(points.length - MAX_POINTS);
    lastSampleAt = now;

    el.soilPct.textContent = soilPct === null ? '--' : String(Math.round(soilPct));
    el.soilRaw.textContent = soilRaw === null ? '--' : String(Math.round(soilRaw));
    el.lux.textContent = lux === null ? '--' : lux.toFixed(1);
    el.calibrated.textContent = obj.calibrated === true ? '已校准'
      : obj.calibrated === false ? '未校准' : '--';

    const bar = soilPct === null ? 0 : Math.max(0, Math.min(100, soilPct));
    el.soilBar.style.width = bar + '%';

    let badge = '--', cls = '';
    if (soilPct !== null) {
      if (soilPct < 20) { badge = '偏干'; cls = 'dry'; }
      else if (soilPct <= 70) { badge = '适宜'; cls = 'good'; }
      else { badge = '偏湿'; cls = 'wet'; }
    }
    el.soilBadge.textContent = badge;
    el.soilBadge.className = 'badge' + (cls ? ' ' + cls : '');

    logEntries.push({ time: now, text });
    if (logEntries.length > 3) logEntries = logEntries.slice(logEntries.length - 3);
    el.rawLog.textContent = logEntries.map((e) => `[${fmtTime(e.time)}] ${e.text}`).join('\n');

    renderCharts();
    updateAge();
  }

  function updateAge() {
    if (!lastSampleAt) { el.lastUpdate.textContent = '--'; return; }
    const sec = Math.max(0, Math.round((Date.now() - lastSampleAt) / 1000));
    const stale = Date.now() - lastSampleAt > STALE_MS;
    el.lastUpdate.textContent = `${fmtTime(lastSampleAt)}（${sec} 秒前）${stale ? ' · 数据超时' : ''}`;
    el.soilCard.classList.toggle('stale', stale);
  }

  /* ---------- charts ---------- */

  function niceCeil(v) {
    if (v <= 0) return 1;
    const exp = Math.floor(Math.log10(v));
    const base = Math.pow(10, exp);
    const n = v / base;
    const step = n <= 1 ? 1 : n <= 2 ? 2 : n <= 5 ? 5 : 10;
    return step * base;
  }

  function drawChart(canvas, field, color, opts) {
    const rect = canvas.getBoundingClientRect();
    const w = Math.max(Math.round(rect.width), 200);
    const h = Math.max(Math.round(rect.height), 120);
    const dpr = window.devicePixelRatio || 1;
    if (canvas.width !== Math.round(w * dpr) || canvas.height !== Math.round(h * dpr)) {
      canvas.width = Math.round(w * dpr);
      canvas.height = Math.round(h * dpr);
    }
    const ctx = canvas.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    const pad = { l: 38, r: 14, t: 14, b: 24 };
    const plotW = w - pad.l - pad.r;
    const plotH = h - pad.t - pad.b;

    const cutoff = Date.now() - 2 * 3600 * 1000;
    const data = points.filter((p) => p[field] !== null && p[field] !== undefined && p.t >= cutoff);

    if (!data.length) {
      ctx.fillStyle = '#7f9486';
      ctx.font = '12px -apple-system, "Segoe UI", sans-serif';
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText('等待数据…', w / 2, h / 2);
      return;
    }

    const vals = data.map((p) => p[field]);
    let min = opts.min !== undefined ? opts.min : Math.min(...vals);
    let max = opts.max !== undefined ? opts.max : Math.max(...vals);
    if (opts.min === undefined) min = Math.min(0, min);
    if (opts.max === undefined) max = niceCeil(Math.max(max * 1.15, 1));
    if (max <= min) max = min + 1;

    const first = data[0].t;
    const last = data[data.length - 1].t;
    const span = Math.max(last - first, 10 * 60 * 1000);
    const x0 = last - span;
    const x1 = last;
    const xOf = (t) => pad.l + ((t - x0) / (x1 - x0)) * plotW;
    const yOf = (v) => pad.t + (1 - (v - min) / (max - min)) * plotH;

    // grid + y labels
    ctx.strokeStyle = 'rgba(155, 176, 161, 0.16)';
    ctx.fillStyle = '#7f9486';
    ctx.lineWidth = 1;
    ctx.font = '10px -apple-system, "Segoe UI", sans-serif';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    const ticks = 4;
    for (let i = 0; i <= ticks; i++) {
      const v = min + ((max - min) * i) / ticks;
      const y = Math.round(yOf(v)) + 0.5;
      ctx.beginPath();
      ctx.moveTo(pad.l, y);
      ctx.lineTo(w - pad.r, y);
      ctx.stroke();
      ctx.fillText(String(Math.round(v)), pad.l - 6, y);
    }

    // x labels
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    ctx.fillText(fmtHM(x0), pad.l, h - pad.b + 6);
    ctx.fillText(fmtHM((x0 + x1) / 2), pad.l + plotW / 2, h - pad.b + 6);
    ctx.fillText(fmtHM(x1), w - pad.r, h - pad.b + 6);

    // area
    ctx.beginPath();
    data.forEach((p, i) => {
      const x = xOf(p.t), y = yOf(p[field]);
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.lineTo(xOf(data[data.length - 1].t), pad.t + plotH);
    ctx.lineTo(xOf(data[0].t), pad.t + plotH);
    ctx.closePath();
    const grad = ctx.createLinearGradient(0, pad.t, 0, pad.t + plotH);
    grad.addColorStop(0, color + '55');
    grad.addColorStop(1, color + '05');
    ctx.fillStyle = grad;
    ctx.fill();

    // line
    ctx.beginPath();
    data.forEach((p, i) => {
      const x = xOf(p.t), y = yOf(p[field]);
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.strokeStyle = color;
    ctx.lineWidth = 2;
    ctx.lineJoin = 'round';
    ctx.lineCap = 'round';
    ctx.stroke();

    // dots for small sets
    if (data.length <= 40) {
      ctx.fillStyle = color;
      data.forEach((p) => {
        ctx.beginPath();
        ctx.arc(xOf(p.t), yOf(p[field]), 2.4, 0, Math.PI * 2);
        ctx.fill();
      });
    }

    // last point
    const lp = data[data.length - 1];
    const lx = xOf(lp.t), ly = yOf(lp[field]);
    ctx.beginPath();
    ctx.arc(lx, ly, 4.5, 0, Math.PI * 2);
    ctx.fillStyle = '#0b110e';
    ctx.fill();
    ctx.beginPath();
    ctx.arc(lx, ly, 3.2, 0, Math.PI * 2);
    ctx.fillStyle = color;
    ctx.fill();

    const label = opts.format ? opts.format(lp[field]) : String(lp[field]);
    ctx.font = '600 11px -apple-system, "Segoe UI", sans-serif';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'bottom';
    ctx.fillStyle = '#e8f1ea';
    ctx.fillText(label, w - pad.r - 2, Math.max(pad.t + 10, ly - 6));
  }

  function renderCharts() {
    drawChart(el.soilChart, 'soil', '#3ddc84', {
      min: 0, max: 100, format: (v) => Math.round(v) + '%'
    });
    drawChart(el.luxChart, 'lux', '#f5b942', {
      format: (v) => v.toFixed(1) + ' lux'
    });
  }

  /* ---------- MQTT ---------- */

  function clearData() {
    points = [];
    logEntries = [];
    lastSampleAt = 0;
    el.soilPct.textContent = '--';
    el.soilRaw.textContent = '--';
    el.lux.textContent = '--';
    el.calibrated.textContent = '--';
    el.soilBar.style.width = '0%';
    el.soilBadge.textContent = '--';
    el.soilBadge.className = 'badge';
    el.lastUpdate.textContent = '--';
    el.soilCard.classList.remove('stale');
    el.rawLog.textContent = '等待数据…';
    renderCharts();
  }

  function stopDemo() {
    if (demoTimer) {
      clearInterval(demoTimer);
      demoTimer = null;
    }
    if (demoActive) {
      demoActive = false;
      clearData();
      const url = new URL(location.href);
      if (url.searchParams.has('demo')) {
        url.searchParams.delete('demo');
        history.replaceState(null, '', url.pathname + url.search + url.hash);
      }
    }
  }

  function disconnect() {
    manualClose = true;
    if (client) {
      const c = client;
      client = null;
      try { c.end(true); } catch (_) { /* ignore */ }
    }
    setStatus('offline', '已断开连接');
    updateConnectButton();
  }

  function connect() {
    if (client) { disconnect(); return; }
    stopDemo();

    const broker = el.broker.value.trim().replace(/^wss?:\/\//i, '').replace(/\/+$/, '');
    const port = Number(el.port.value);
    let path = el.path.value.trim() || '/mqtt';
    if (!path.startsWith('/')) path = '/' + path;
    const topic = el.topic.value.trim();
    const username = el.username.value;
    const password = el.password.value;

    if (!/^[a-z0-9.-]+$/i.test(broker)) {
      setStatus('error', '服务器地址格式不对，只填域名，不要带 wss:// 或斜杠');
      return;
    }
    if (!Number.isInteger(port) || port < 1 || port > 65535) {
      setStatus('error', '端口必须是 1–65535 的数字');
      return;
    }
    if (!topic) {
      setStatus('error', '请填写要订阅的主题');
      return;
    }

    saveSettings();
    manualClose = false;
    hadError = false;
    setStatus('connecting', `正在连接 ${broker} …`);
    updateConnectButton();

    const url = `wss://${broker}:${port}${path}`;
    try {
      client = mqtt.connect(url, {
        clientId: 'plant-dash-' + Math.random().toString(16).slice(2, 10),
        username: username || undefined,
        password: password || undefined,
        clean: true,
        reconnectPeriod: 5000,
        connectTimeout: 12000,
        keepalive: 30
      });
    } catch (err) {
      client = null;
      setStatus('error', '无法创建连接：' + (err && err.message ? err.message : err));
      updateConnectButton();
      return;
    }
    updateConnectButton();

    const current = client;

    current.on('connect', () => {
      if (client !== current) return;
      hadError = false;
      setStatus('online', `已连接 ${broker}，正在订阅…`);
      current.subscribe(topic, { qos: 0 }, (err) => {
        if (client !== current) return;
        if (err) setStatus('error', '订阅失败：' + (err.message || err));
        else setStatus('online', `已连接并订阅 ${topic}，等待数据…`);
      });
    });

    current.on('reconnect', () => {
      if (client !== current) return;
      setStatus('connecting', '连接断开，正在自动重连…');
    });

    current.on('close', () => {
      if (client !== current || manualClose) return;
      if (!hadError) setStatus('offline', '连接已断开，将自动重连…');
    });

    current.on('offline', () => {
      if (client !== current || manualClose) return;
      if (!hadError) setStatus('offline', '网络不可用，等待恢复…');
    });

    current.on('error', (err) => {
      if (client !== current) return;
      hadError = true;
      setStatus('error', '连接错误：' + (err && err.message ? err.message : err));
    });

    current.on('message', (t, payload) => {
      if (client !== current) return;
      handlePayload(t, payload);
    });
  }

  /* ---------- demo mode (?demo=1) ---------- */

  function startDemo() {
    demoActive = true;
    setStatus('connecting', '演示模式：不连接云端');
    el.pill.textContent = '演示';
    const now = Date.now();
    let soil = 32, lux = 180;
    for (let i = 28; i >= 0; i--) {
      soil = Math.max(5, Math.min(95, soil + (Math.random() - 0.5) * 4));
      lux = Math.max(0, lux + (Math.random() - 0.5) * 60);
      points.push({ t: now - i * 60000, soil: Math.round(soil), raw: Math.round(3145 - soil * 20), lux: Math.round(lux * 10) / 10 });
    }
    lastSampleAt = now;
    el.soilPct.textContent = String(points[points.length - 1].soil);
    el.soilRaw.textContent = String(points[points.length - 1].raw);
    el.lux.textContent = points[points.length - 1].lux.toFixed(1);
    el.calibrated.textContent = '演示';
    el.soilBar.style.width = points[points.length - 1].soil + '%';
    el.soilBadge.textContent = '演示';
    el.soilBadge.className = 'badge';
    el.rawLog.textContent = '演示数据：未连接 MQTT，仅用于预览界面。';
    renderCharts();
    updateAge();
    demoTimer = setInterval(() => {
      const p = points[points.length - 1];
      const soil = Math.max(5, Math.min(95, p.soil + (Math.random() - 0.5) * 3));
      const lux = Math.max(0, p.lux + (Math.random() - 0.5) * 50);
      const t = Date.now();
      points.push({ t, soil: Math.round(soil), raw: Math.round(3145 - soil * 20), lux: Math.round(lux * 10) / 10 });
      if (points.length > MAX_POINTS) points = points.slice(points.length - MAX_POINTS);
      lastSampleAt = t;
      el.soilPct.textContent = String(points[points.length - 1].soil);
      el.lux.textContent = points[points.length - 1].lux.toFixed(1);
      el.soilBar.style.width = points[points.length - 1].soil + '%';
      renderCharts();
      updateAge();
    }, 3000);
  }

  /* ---------- events ---------- */

  el.form.addEventListener('submit', (e) => {
    e.preventDefault();
    connect();
  });

  el.btnSettings.addEventListener('click', () => {
    const hidden = el.panel.classList.toggle('hidden');
    el.btnSettings.textContent = hidden ? '连接设置' : '收起设置';
  });

  el.clearLog.addEventListener('click', () => {
    logEntries = [];
    el.rawLog.textContent = '等待数据…';
  });

  let resizeTimer = null;
  window.addEventListener('resize', () => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(renderCharts, 120);
  });

  setInterval(updateAge, 1000);
  setInterval(renderCharts, 30000);

  /* ---------- boot ---------- */

  const saved = loadSettings();
  updateConnectButton();
  if (!saved.username) {
    el.panel.classList.remove('hidden');
    el.btnSettings.textContent = '收起设置';
  }
  setStatus('offline', '填写连接设置后开始接收数据');

  const params = new URLSearchParams(location.search);
  if (params.get('demo') === '1') {
    startDemo();
  } else if ('serviceWorker' in navigator && location.protocol !== 'file:') {
    navigator.serviceWorker.register('./sw.js').catch(() => { /* PWA is optional */ });
  }
})();
