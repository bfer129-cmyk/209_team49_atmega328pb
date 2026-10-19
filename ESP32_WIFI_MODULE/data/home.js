// =====================================================================
//  Team 49 - code for the Home, History and Energy pages
//  (the Advanced data page still uses script.js)
// =====================================================================

// ---------- Settings you can change ----------
const PRICE_C_PER_KWH = 40.6;        // NZ average household price, cents per kWh (MBIE, Feb 2026)
const CO2_KG_PER_KWH  = 0.0786625;   // NZ grid emissions, kg CO2e per kWh (MfE 2025)
const SAMPLE_S        = 5;           // the ESP32 saves one history sample every 5 s

const COL = {
  text: '#16161d', muted: '#8a8a99', line: '#d9dbe1',
  blue: '#1e40af', volt: '#1d4ed8', yellow: '#eab308', amber: '#ca8a04', soft: '#f2e2a4',
};
const FONT = '-apple-system, "SF Pro Display", "Helvetica Neue", Helvetica, Arial, sans-serif';

// =====================================================================
//  DEMO MODE: fake readings so you can preview without the power monitor
//  On when you double-click the file on your Mac, or add ?demo to the address
// =====================================================================
const DEMO = location.protocol === 'file:' || location.search.includes('demo');

function fakeData() {
  const t = Date.now() / 1000;
  const v = 11.3 + 0.4 * Math.sin(t / 7);                 // RMS voltage
  const i = 300 + 60 * Math.sin(t / 5);                   // RMS current (mA)
  const th = 50 + 10 * Math.sin(t / 9);                   // phase angle (deg)
  const p = (v * i / 1000) * Math.cos(th * Math.PI / 180) + 1.5 * (1 + Math.sin(t / 6));
  return {
    rV: v.toFixed(2) + 'V',  pV: (v * 1.414).toFixed(2) + 'V',
    rC: Math.round(i) + 'mA', pC: Math.round(i * 1.414) + 'mA',
    rP: p.toFixed(2) + 'W',  fq: (50 + 0.1 * Math.sin(t / 3)).toFixed(1) + 'Hz',
    th: th.toFixed(2) + 'deg',
  };
}

function fakeHistory() {
  const p = [], v = [], i = [], k = [];
  for (let n = 0; n < 720; n++) {                          // 60 min of 5 s samples
    if (n > 400 && n < 440) { p.push(null); v.push(null); i.push(null); k.push(null); continue; } // "unplugged"
    const cur = 300 + 50 * Math.sin(n / 40) + 25 * Math.sin(n / 2.3);
    p.push(+(2.3 + 0.8 * Math.sin(n / 40) + 0.15 * Math.sin(n / 3)).toFixed(2));
    v.push(+(11.3 + 0.4 * Math.sin(n / 55)).toFixed(2));
    i.push(Math.round(cur));
    k.push(Math.round(cur * 1.414));
  }
  return { every: SAMPLE_S, p, v, i, k };
}

// ---------- Small helpers ----------
// "15.83V" -> { num: 15.83, unit: "V" }
function split(text) {
  const m = String(text).replace(/\[\d+\]/g, '').match(/(-?\d+(?:\.\d+)?)\s*([a-zA-Z]*)/);
  return m ? { num: parseFloat(m[1]), unit: m[2] } : null;
}
// "50.0Hz" -> "50.0 Hz"
function spaced(text) {
  const s = split(text);
  return s ? s.num + (s.unit ? ' ' + s.unit : '') : '--';
}
function digits(x) { return Math.abs(x) >= 100 ? 0 : Math.abs(x) >= 10 ? 1 : 2; }
function fmt(x, unit) {
  if (x === null || x === undefined || isNaN(x)) return '--';
  return x.toFixed(digits(x)) + (unit ? ' ' + unit : '');
}
const clamp = (v, lo = 0, hi = 1) => Math.max(lo, Math.min(hi, v));
const nums = (arr) => arr.filter(x => x !== null && x !== undefined && !isNaN(x));
const mean = (arr) => { const a = nums(arr); return a.length ? a.reduce((s, x) => s + x, 0) / a.length : null; };

// Round up to a tidy scale: 7.3 -> 8, 13 -> 15, 420 -> 500
function niceCeil(x) {
  if (x <= 0) return 1;
  const p = Math.pow(10, Math.floor(Math.log10(x)));
  for (const m of [1, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10]) if (m * p >= x - 1e-9) return m * p;
  return 10 * p;
}

// Make a canvas sharp on Retina screens, clear it, and return its size
function fit(c) {
  const ctx = c.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  const w = c.clientWidth, h = c.clientHeight;
  if (c.width !== Math.round(w * dpr) || c.height !== Math.round(h * dpr)) {
    c.width = Math.round(w * dpr); c.height = Math.round(h * dpr);
  }
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);
  return { ctx, w, h };
}

function pill(ctx, x, y, text, bg, fg) {
  ctx.font = '500 11px ' + FONT;
  const tw = ctx.measureText(text).width + 16;
  ctx.fillStyle = bg;
  ctx.beginPath(); ctx.roundRect(x, y - 11, tw, 22, 5); ctx.fill();
  ctx.fillStyle = fg; ctx.textAlign = 'left';
  ctx.fillText(text, x + 8, y + 4);
  return tw;
}

// Status pill in the top bar: Live (green) / Offline (red) / Demo
function setStatus(state) {
  const pillEl = document.getElementById('status');
  if (!pillEl) return;
  pillEl.className = 'status ' + state;
  document.getElementById('statusText').textContent =
    state === 'live' ? 'Live' : state === 'demo' ? 'Demo data' : 'Offline';
}

async function getData() {
  return DEMO ? fakeData() : await (await fetch('/data', { cache: 'no-store' })).json();
}
async function getHistory() {
  return DEMO ? fakeHistory() : await (await fetch('/history', { cache: 'no-store' })).json();
}

// Links between pages keep "?demo" so the demo carries on
document.querySelectorAll('a[data-nav]').forEach(a => {
  if (location.search) a.setAttribute('href', a.getAttribute('href') + location.search);
});

// Smooth page change: fade this page out, then go to the next one
document.querySelectorAll('a[data-nav]').forEach(a => {
  a.addEventListener('click', (e) => {
    if (e.metaKey || e.ctrlKey || e.shiftKey || e.button !== 0) return;   // new-tab clicks work as normal
    e.preventDefault();
    document.body.classList.add('leaving');
    setTimeout(() => { location.href = a.href; }, 200);
  });
});
// Coming back with the browser's Back button: make sure the page is visible again
window.addEventListener('pageshow', () => document.body.classList.remove('leaving'));

// Value of a list at a finger / mouse position (for tap-to-read)
function trackPointer(canvas, onMove) {
  const at = (e) => onMove(e.clientX - canvas.getBoundingClientRect().left);
  canvas.addEventListener('pointerdown', at);
  canvas.addEventListener('pointermove', at);
  canvas.addEventListener('pointerleave', (e) => { if (e.pointerType === 'mouse') onMove(null); });
}


// =====================================================================
//  HOME PAGE: V rms gauge, I pk lollipops, Real power curve
// =====================================================================
function initHome() {
  const S = {
    v: null, vShown: 0, vUnit: 'V', vScale: 0,
    k: null, kUnit: 'mA',
    p: null, pUnit: 'W',
    okAt: 0,                                     // when data last arrived
    buf: { v: [], k: [], p: [] },                // one sample every 5 s, newest last
    lolliHover: null,
  };
  const KEEP = 120;                              // 120 x 5 s = 10 minutes
  const gauge = document.getElementById('gauge');
  const lolli = document.getElementById('lolli');
  const curve = document.getElementById('curve');
  const $ = (id) => document.getElementById(id);

  // ---- live readings (twice a second) ----
  async function update() {
    try {
      const d = await getData();
      setStatus(DEMO ? 'demo' : 'live');
      S.okAt = Date.now();
      const v = split(d.rV), k = split(d.pC), p = split(d.rP), th = split(d.th);
      if (v) { S.v = v.num; S.vUnit = v.unit || 'V'; }
      if (k) { S.k = k.num; S.kUnit = k.unit || 'A'; }
      if (p) { S.p = p.num; S.pUnit = p.unit || 'W'; }

      $('hFq').textContent = spaced(d.fq);
      $('sVpk').textContent = spaced(d.pV);
      $('hIpk').textContent = spaced(d.pC);
      $('hPf').textContent = th ? Math.cos(th.num * Math.PI / 180).toFixed(2) : '--';
      $('pBig').textContent = S.p === null ? '--' : S.p.toFixed(2);
      $('pUnit').textContent = S.pUnit;
      updateStats();
    } catch (e) {
      setStatus('offline');
    }
  }

  // ---- every 5 s: remember a sample (null = no data at that moment) ----
  function sample() {
    const fresh = Date.now() - S.okAt < SAMPLE_S * 1000;
    for (const key of ['v', 'k', 'p']) {
      S.buf[key].push(fresh ? S[key] : null);
      if (S.buf[key].length > KEEP) S.buf[key].shift();
    }
    updateStats();
  }

  // ---- start with the history saved on the ESP32, so the charts aren't empty ----
  async function seed() {
    try {
      const h = await getHistory();
      const n = Math.min(KEEP, (h.p || []).length);
      S.buf.v = (h.v || []).slice(-n);
      S.buf.p = (h.p || []).slice(-n);
      S.buf.k = h.k ? h.k.slice(-n) : new Array(n).fill(null);   // older main.cpp has no I pk history
      updateStats();
    } catch (e) { /* no history yet - it will fill up as you watch */ }
  }

  function updateStats() {
    const vs = nums(S.buf.v.concat(S.v === null ? [] : [S.v]));
    $('sVrange').textContent = vs.length ? Math.min(...vs).toFixed(1) + '–' + Math.max(...vs).toFixed(1) : '--';

    const ps = S.buf.p;
    const avg = mean(ps);
    const mins = Math.round(ps.length * SAMPLE_S / 60);
    $('pAvg').textContent = avg === null ? 'Average: --'
      : (mins >= 10 ? 'Average over 10 min: ' : 'Average so far: ') + fmt(avg, S.pUnit);

    // Trend: last minute vs the minute before
    const a = mean(ps.slice(-12)), b = mean(ps.slice(-24, -12));
    let arrow = '→', word = 'Steady';
    if (a !== null && b !== null && b !== 0) {
      const ch = (a - b) / Math.abs(b);
      if (ch > 0.05) { arrow = '↑'; word = 'Rising'; }
      else if (ch < -0.05) { arrow = '↓'; word = 'Falling'; }
    }
    $('pTrend').innerHTML = '<i>' + arrow + '</i><b>' + word + '</b>';
  }

  // ---------- V rms ring gauge ----------
  function drawGauge() {
    const { ctx, w, h } = fit(gauge);
    if (!w || !h) return;
    if (S.v !== null) S.vShown += (S.v - S.vShown) * 0.08;   // smooth roll to the new value

    const vs = nums(S.buf.v.concat(S.v === null ? [] : [S.v]));
    const need = Math.max(0, ...vs) * 1.2;
    if (need > S.vScale) S.vScale = niceCeil(need);            // scale only grows
    const scale = S.vScale || 1;

    const size = Math.min(w, h);
    const band = size * 0.14;                 // thickness of the main ring
    const R = size / 2 - band / 2 - 16;       // leaves room for the thin outer arc
    const cx = w / 2, cy = h / 2;
    const A0 = 1.25 * Math.PI, SWEEP = 1.5 * Math.PI;   // starts top-left, opens on the left
    const ang = (f) => A0 + clamp(f) * SWEEP;
    const arc = (r, f0, f1) => { ctx.beginPath(); ctx.arc(cx, cy, r, ang(f0), ang(f1)); ctx.stroke(); };

    // Grey track, then the blue part up to the value
    const f = clamp(S.vShown / scale);
    ctx.lineCap = 'butt';
    ctx.lineWidth = band; ctx.strokeStyle = '#dcdee3'; arc(R, 0, 1);
    ctx.strokeStyle = COL.blue; arc(R, 0, f);

    // Little ticks along the inside edge
    for (let t = 0; t <= 40; t++) {
      const fr = t / 40, a = ang(fr);
      const r1 = R - band / 2 + 3, r2 = r1 + (t % 10 === 0 ? 9 : 5);
      ctx.strokeStyle = fr <= f ? 'rgba(255,255,255,0.55)' : '#b9bcc4';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(cx + r1 * Math.cos(a), cy + r1 * Math.sin(a));
      ctx.lineTo(cx + r2 * Math.cos(a), cy + r2 * Math.sin(a));
      ctx.stroke();
    }

    // Scale numbers written along the ring (like the picture)
    ctx.font = '600 11px ' + FONT;
    ctx.textAlign = 'center';
    const step = niceCeil(scale / 3.5);
    for (let val = step; val <= scale + 1e-9; val += step) {
      const fr = val / scale - 0.035, a = ang(fr);
      const below = Math.sin(a) > 0.2;                 // bottom of the ring: flip so it reads the right way up
      ctx.save();
      ctx.translate(cx + (R + 2) * Math.cos(a), cy + (R + 2) * Math.sin(a));
      ctx.rotate(below ? a - Math.PI / 2 : a + Math.PI / 2);
      ctx.fillStyle = fr <= f ? '#ffffff' : '#6b6b78';
      ctx.fillText(+val.toFixed(2) + '', 0, 4);
      ctx.restore();
    }

    // Thin outer arc: lowest -> highest voltage this session
    if (vs.length) {
      const lo = Math.min(...vs) / scale, hi = Math.max(...vs) / scale;
      const Ro = R + band / 2 + 8;
      ctx.lineCap = 'round'; ctx.lineWidth = 8; ctx.strokeStyle = COL.soft;
      arc(Ro, lo, Math.max(hi, lo + 0.012));
      // marker for "now"
      const a = ang(f);
      ctx.fillStyle = COL.yellow;
      ctx.beginPath(); ctx.arc(cx + Ro * Math.cos(a), cy + Ro * Math.sin(a), 4.5, 0, Math.PI * 2); ctx.fill();
    }

    // Big number in the middle
    const num = S.v === null ? '--' : S.vShown.toFixed(2);
    const big = Math.round(size * 0.2);
    ctx.font = '200 ' + big + 'px ' + FONT;
    const nw = ctx.measureText(num).width;
    ctx.font = '400 ' + Math.round(big * 0.38) + 'px ' + FONT;
    const uw = ctx.measureText(S.vUnit).width;
    const x0 = cx - (nw + 3 + uw) / 2;
    ctx.textAlign = 'left';
    ctx.fillStyle = COL.text;
    ctx.font = '200 ' + big + 'px ' + FONT;
    ctx.fillText(num, x0, cy + big * 0.35);
    ctx.fillStyle = '#6b6b78';
    ctx.font = '400 ' + Math.round(big * 0.38) + 'px ' + FONT;
    ctx.fillText(S.vUnit, x0 + nw + 3, cy + big * 0.35);
  }

  // ---------- I pk lollipop chart (last 2 minutes) ----------
  function drawLolli() {
    const { ctx, w, h } = fit(lolli);
    if (!w || !h) return;
    const N = 24;                                   // 24 x 5 s = 2 minutes
    const data = S.buf.k.slice(-N);
    const vals = nums(data);
    const avg = mean(data);
    ctx.font = '500 11px ' + FONT;
    const avgLabel = 'Avg ' + fmt(avg, S.kUnit);
    const lw = vals.length ? ctx.measureText(avgLabel).width + 16 : 0;
    const L = 6, R = 10, T = 28, B = 26;
    const base = h - B;
    const X0 = L + lw + 14;                        // bars start after the "Avg" label

    // x labels
    ctx.font = '11px ' + FONT;
    ctx.fillStyle = COL.muted; ctx.textAlign = 'center';
    const xOfSlot = (s) => X0 + (s / (N - 1)) * (w - X0 - R - 8);
    [[5, '-90 s'], [11, '-1 min'], [17, '-30 s'], [23, 'now']].forEach(([s, t]) => {
      ctx.fillText(t, xOfSlot(s), h - 6);
    });
    ctx.strokeStyle = '#b9bcc4'; ctx.lineWidth = 1;
    ctx.beginPath(); ctx.moveTo(L, base + 0.5); ctx.lineTo(w - R, base + 0.5); ctx.stroke();

    if (!vals.length) {
      ctx.fillStyle = COL.muted; ctx.font = '13px ' + FONT;
      ctx.fillText('Waiting for readings…', w / 2, base / 2 + 10);
      return;
    }

    const hi = niceCeil(Math.max(...vals) * 1.15);
    const yOf = (v) => T + (1 - v / hi) * (base - T);
    const offset = N - data.length;

    // Average line with a black label, like "Goal 8h" in the picture
    const ay = yOf(avg);
    pill(ctx, L, ay, avgLabel, COL.text, '#fff');
    ctx.setLineDash([4, 4]); ctx.strokeStyle = '#9a9ca5'; ctx.lineWidth = 1;
    ctx.beginPath(); ctx.moveTo(L + lw + 6, ay); ctx.lineTo(w - R, ay); ctx.stroke();
    ctx.setLineDash([]);

    let hoverIdx = -1;
    if (S.lolliHover !== null) {
      let bestD = 1e9;
      data.forEach((v, k) => {
        if (v === null) return;
        const d = Math.abs(xOfSlot(k + offset) - S.lolliHover);
        if (d < bestD) { bestD = d; hoverIdx = k; }
      });
      if (bestD > 20) hoverIdx = -1;
    }

    data.forEach((v, k) => {
      const x = xOfSlot(k + offset);
      if (v === null) {                               // no reading: small grey mark
        ctx.fillStyle = '#c9ccd3';
        ctx.fillRect(x - 3, base - 1, 6, 2);
        return;
      }
      const y = yOf(v);
      const newest = k === data.length - 1;
      const major = (data.length - 1 - k) % 2 === 0;
      if (newest) {
        ctx.strokeStyle = COL.blue; ctx.lineWidth = 2;
        ctx.beginPath(); ctx.moveTo(x, base); ctx.lineTo(x, y); ctx.stroke();
        // badge with a lightning bolt
        ctx.fillStyle = COL.blue;
        ctx.beginPath(); ctx.arc(x, y, 12, 0, Math.PI * 2); ctx.fill();
        ctx.strokeStyle = '#fff'; ctx.lineWidth = 2.5;
        ctx.beginPath(); ctx.arc(x, y, 8.5, 0, Math.PI * 2); ctx.stroke();
        ctx.fillStyle = COL.yellow;
        ctx.beginPath();
        ctx.moveTo(x + 1.2, y - 5.5); ctx.lineTo(x - 3.2, y + 0.8); ctx.lineTo(x - 0.2, y + 0.8);
        ctx.lineTo(x - 1.2, y + 5.5); ctx.lineTo(x + 3.2, y - 0.8); ctx.lineTo(x + 0.2, y - 0.8);
        ctx.closePath(); ctx.fill();
      } else if (major) {
        ctx.strokeStyle = k === hoverIdx ? COL.blue : '#5b5c66'; ctx.lineWidth = 1.5;
        ctx.beginPath(); ctx.moveTo(x, base); ctx.lineTo(x, y); ctx.stroke();
        ctx.fillStyle = ctx.strokeStyle;
        ctx.beginPath(); ctx.arc(x, y, 4.5, 0, Math.PI * 2); ctx.fill();
      } else {
        ctx.strokeStyle = k === hoverIdx ? COL.blue : '#c4c7ce'; ctx.lineWidth = 1.5;
        ctx.beginPath(); ctx.moveTo(x, base); ctx.lineTo(x, y); ctx.stroke();
      }
    });

    // Tap / hover: show that reading
    if (hoverIdx >= 0) {
      const x = xOfSlot(hoverIdx + offset);
      const secs = (data.length - 1 - hoverIdx) * SAMPLE_S;
      const label = fmt(data[hoverIdx], S.kUnit) + ' · ' + (secs ? secs + ' s ago' : 'now');
      ctx.font = '500 11px ' + FONT;
      const tw = ctx.measureText(label).width + 16;
      pill(ctx, clamp(x - tw / 2, L, w - R - tw), 11, label, COL.blue, '#fff');
    }
  }

  // ---------- Real power curve (last 10 minutes) ----------
  function drawCurve() {
    const { ctx, w, h } = fit(curve);
    if (!w || !h) return;

    // dotted background
    ctx.fillStyle = '#d3d6dc';
    for (let x = 7; x < w; x += 14) for (let y = 7; y < h; y += 14) ctx.fillRect(x - 0.75, y - 0.75, 1.5, 1.5);

    // Average groups of 4 samples (20 s each) so the line is smooth, like the picture
    const raw = S.buf.p.slice(-KEEP);
    const pts = [];
    for (let s = 0; s < raw.length; s += 4) pts.push(mean(raw.slice(s, s + 4)));
    const vals = nums(pts);
    if (vals.length < 2) {
      ctx.fillStyle = COL.muted; ctx.font = '13px ' + FONT; ctx.textAlign = 'center';
      ctx.fillText('Collecting readings…', w / 2, h / 2);
      return;
    }
    const slots = KEEP / 4;
    const T = 34, B = 14, L = 6, R = 10;
    let lo = Math.min(...vals), hi = Math.max(...vals);
    if (hi - lo < 1e-6) { hi += 0.5; lo -= 0.5; }
    const pad = (hi - lo) * 0.25; hi += pad; lo -= pad;
    const xOf = (k) => L + ((slots - pts.length + k) / (slots - 1)) * (w - L - R);
    const yOf = (v) => T + (1 - (v - lo) / (hi - lo)) * (h - T - B);

    // smooth line through the points (breaks where there was no data)
    ctx.strokeStyle = COL.blue; ctx.lineWidth = 3; ctx.lineCap = 'round'; ctx.lineJoin = 'round';
    ctx.shadowColor = 'rgba(30, 64, 175, 0.25)'; ctx.shadowBlur = 8; ctx.shadowOffsetY = 3;
    let run = [];
    const flush = () => {
      if (run.length > 1) {
        ctx.beginPath(); ctx.moveTo(run[0][0], run[0][1]);
        for (let k = 1; k < run.length - 1; k++) {
          const mx = (run[k][0] + run[k + 1][0]) / 2, my = (run[k][1] + run[k + 1][1]) / 2;
          ctx.quadraticCurveTo(run[k][0], run[k][1], mx, my);
        }
        const last = run[run.length - 1];
        ctx.lineTo(last[0], last[1]);
        ctx.stroke();
      }
      run = [];
    };
    pts.forEach((v, k) => (v === null ? flush() : run.push([xOf(k), yOf(v)])));
    flush();
    ctx.shadowColor = 'transparent';

    // Highest point, labelled
    let mk = 0;
    pts.forEach((v, k) => { if (v !== null && (pts[mk] === null || v > pts[mk])) mk = k; });
    const mx = xOf(mk), my = yOf(pts[mk]);
    ctx.fillStyle = COL.blue; ctx.strokeStyle = '#fff'; ctx.lineWidth = 2.5;
    ctx.beginPath(); ctx.arc(mx, my, 6.5, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
    ctx.font = '11px ' + FONT; ctx.fillStyle = '#6b6b78';
    const lab = (raw.length >= KEEP ? 'Max this 10 min ' : 'Max so far ') + fmt(Math.max(...nums(raw)), S.pUnit);
    const tw = ctx.measureText(lab).width;
    ctx.textAlign = 'left';
    ctx.fillText(lab, clamp(mx - tw / 2, 2, w - tw - 2), my - 13);

    // "Now" dot at the end
    const li = pts.length - 1;
    if (pts[li] !== null) {
      ctx.fillStyle = COL.yellow;
      ctx.beginPath(); ctx.arc(xOf(li), yOf(pts[li]), 4.5, 0, Math.PI * 2); ctx.fill();
    }
  }

  trackPointer(lolli, (x) => { S.lolliHover = x; });

  function frame() {
    drawGauge();
    drawLolli();
    drawCurve();
    requestAnimationFrame(frame);
  }

  seed();
  update();
  setInterval(update, 500);
  setInterval(sample, SAMPLE_S * 1000);
  requestAnimationFrame(frame);
}


// =====================================================================
//  HISTORY PAGE: V rms, I pk and Real power saved on the ESP32
// =====================================================================
function drawHistChart(canvas, all, every, minutes, color, unit, hoverX) {
  const { ctx, w, h } = fit(canvas);
  if (!w || !h) return;
  const slots = Math.round(minutes * 60 / every);           // full width = chosen time range
  const pts = all.slice(-slots);
  const vals = nums(pts);
  if (!vals.length) {
    ctx.fillStyle = COL.muted; ctx.font = '13px ' + FONT; ctx.textAlign = 'center';
    ctx.fillText('No readings saved in this time yet', w / 2, h / 2);
    return;
  }

  const L = 54, R = 10, T = 12, B = 24;
  let lo = Math.min(...vals), hi = Math.max(...vals);
  if (hi - lo < 1e-6) { hi += 1; lo -= 1; }
  const pad = (hi - lo) * 0.15; hi += pad; lo -= pad;
  const xOf = (k) => L + ((slots - pts.length + k) / (slots - 1)) * (w - L - R);
  const yOf = (v) => T + (1 - (v - lo) / (hi - lo)) * (h - T - B);

  // dotted grid + labels
  ctx.font = '11px ' + FONT;
  ctx.fillStyle = COL.muted;
  ctx.textAlign = 'right';
  for (let g = 0; g <= 3; g++) {
    const v = lo + (hi - lo) * g / 3, y = yOf(v);
    ctx.fillStyle = '#d3d6dc';
    for (let x = L; x < w - R; x += 6) ctx.fillRect(x, y, 2, 1);
    ctx.fillStyle = COL.muted;
    ctx.fillText(v.toFixed(digits(hi)) + unit, L - 6, y + 4);
  }
  ctx.textAlign = 'center';
  [[0, '-' + minutes + ' min'], [0.5, '-' + minutes / 2 + ' min'], [1, 'now']].forEach(([f, t]) => {
    ctx.fillText(t, L + f * (w - L - R), h - 6);
  });

  // shade the gaps (monitor unplugged)
  let gapStart = null;
  pts.forEach((v, k) => {
    if (v === null && gapStart === null) gapStart = k;
    if ((v !== null || k === pts.length - 1) && gapStart !== null) {
      const x0 = xOf(gapStart), x1 = xOf(v === null ? k : k - 1);
      ctx.fillStyle = 'rgba(0, 0, 0, 0.035)';
      ctx.fillRect(x0, T, Math.max(2, x1 - x0), h - T - B);
      if (x1 - x0 > 50) {
        ctx.fillStyle = '#a0a0ad'; ctx.font = '11px ' + FONT;
        ctx.fillText('no data', (x0 + x1) / 2, T + 14);
      }
      gapStart = null;
    }
  });

  // line + soft fill
  const grad = ctx.createLinearGradient(0, T, 0, h - B);
  grad.addColorStop(0, color + '30');
  grad.addColorStop(1, color + '00');
  let run = [];
  const flush = () => {
    if (run.length > 1) {
      ctx.beginPath(); ctx.moveTo(run[0][0], h - B);
      run.forEach(([x, y]) => ctx.lineTo(x, y));
      ctx.lineTo(run[run.length - 1][0], h - B);
      ctx.fillStyle = grad; ctx.fill();
      ctx.beginPath();
      run.forEach(([x, y], k) => (k ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
      ctx.strokeStyle = color; ctx.lineWidth = 2; ctx.lineJoin = 'round'; ctx.stroke();
    } else if (run.length === 1) {
      ctx.beginPath(); ctx.arc(run[0][0], run[0][1], 2, 0, Math.PI * 2);
      ctx.fillStyle = color; ctx.fill();
    }
    run = [];
  };
  pts.forEach((v, k) => (v === null ? flush() : run.push([xOf(k), yOf(v)])));
  flush();

  // tap / hover: value at that moment
  if (hoverX !== null) {
    let best = -1, bestD = 1e9;
    pts.forEach((v, k) => {
      if (v === null) return;
      const d = Math.abs(xOf(k) - hoverX);
      if (d < bestD) { bestD = d; best = k; }
    });
    if (best >= 0 && bestD < 30) {
      const x = xOf(best), y = yOf(pts[best]);
      ctx.strokeStyle = 'rgba(0, 0, 0, 0.25)';
      ctx.setLineDash([3, 3]);
      ctx.beginPath(); ctx.moveTo(x, T); ctx.lineTo(x, h - B); ctx.stroke();
      ctx.setLineDash([]);
      ctx.beginPath(); ctx.arc(x, y, 4.5, 0, Math.PI * 2);
      ctx.fillStyle = color; ctx.fill();
      const sec = (pts.length - 1 - best) * every;
      const ago = sec < 60 ? Math.round(sec) + ' s ago' : (sec / 60).toFixed(sec < 600 ? 1 : 0) + ' min ago';
      const label = fmt(pts[best], unit) + ' · ' + ago;
      ctx.font = '500 11px ' + FONT;
      const tw = ctx.measureText(label).width + 16;
      pill(ctx, clamp(x - tw / 2, L, w - R - tw), T + 11, label, COL.text, '#fff');
    }
  }
}

function initHistory() {
  const H = {
    data: null, minutes: 60,
    units: { v: 'V', k: 'mA', p: 'W' },
    hover: { v: null, k: null, p: null },
  };
  const charts = [
    { key: 'v', canvas: document.getElementById('chV'), color: COL.volt },
    { key: 'k', canvas: document.getElementById('chK'), color: COL.amber },
    { key: 'p', canvas: document.getElementById('chP'), color: COL.blue },
  ];

  function draw() {
    if (!H.data) return;
    const every = H.data.every || SAMPLE_S;
    const slots = Math.round(H.minutes * 60 / every);
    charts.forEach(c => {
      const all = H.data[c.key];
      const note = document.getElementById('st' + c.key);
      if (!all) {                                   // older main.cpp: no I pk history yet
        fit(c.canvas);
        note.innerHTML = 'Upload the new <b>main.cpp</b> to start saving I pk history';
        return;
      }
      const pts = all.slice(-slots), u = H.units[c.key];
      const vals = nums(pts);
      document.getElementById('now' + c.key).textContent = fmt(nums(all).slice(-1)[0], u);
      note.innerHTML = vals.length
        ? 'Min <b>' + fmt(Math.min(...vals), u) + '</b> · Avg <b>' + fmt(mean(vals), u) +
          '</b> · Max <b>' + fmt(Math.max(...vals), u) + '</b>'
        : 'Nothing recorded in this time';
      drawHistChart(c.canvas, all, every, H.minutes, c.color, u, H.hover[c.key]);
    });
    const rec = H.data.p ? Math.round(H.data.p.length * every / 60) : 0;
    document.getElementById('histNote').textContent =
      'Saved on the ESP32 · one sample every ' + every + ' s · ' + rec + ' min recorded since it was switched on';
  }

  async function load() {
    try {
      H.data = await getHistory();
      setStatus(DEMO ? 'demo' : 'live');
      draw();
    } catch (e) {
      setStatus('offline');
      document.getElementById('histNote').textContent = 'Could not load history from the ESP32';
    }
  }
  async function loadUnits() {                      // units (V, mA, W) from the live readings
    try {
      const d = await getData();
      const u = { v: split(d.rV), k: split(d.pC), p: split(d.rP) };
      for (const key in u) if (u[key] && u[key].unit) H.units[key] = u[key].unit;
      draw();
    } catch (e) {}
  }

  const range = document.getElementById('range');
  range.addEventListener('click', (e) => {
    const b = e.target.closest('button');
    if (!b) return;
    range.querySelectorAll('button').forEach(x => x.classList.toggle('on', x === b));
    H.minutes = Number(b.dataset.m);
    draw();
  });
  charts.forEach(c => trackPointer(c.canvas, (x) => { H.hover[c.key] = x; draw(); }));
  window.addEventListener('resize', draw);

  loadUnits();
  load();
  setInterval(load, SAMPLE_S * 1000);
}


// =====================================================================
//  ENERGY PAGE: energy used, NZ$ cost and CO2, from the saved power history
// =====================================================================
function initEnergy() {
  const E = { data: null, unit: 'W', hover: null };
  const $ = (id) => document.getElementById(id);
  const canvas = $('blocks');

  function toWatts(x) { return E.unit === 'mW' ? x / 1000 : E.unit === 'kW' ? x * 1000 : x; }

  function draw() {
    if (!E.data || !E.data.p) return;
    const every = E.data.every || SAMPLE_S;
    const p = E.data.p.map(x => (x === null ? null : toWatts(x)));
    const vals = nums(p);
    const minutes = vals.length * every / 60;
    const wh = vals.reduce((s, x) => s + x * every / 3600, 0);   // energy = power x time
    const avgW = vals.length ? wh / (vals.length * every / 3600) : null;

    $('eWh').innerHTML = wh >= 100 ? (wh / 1000).toFixed(3) + '<small>kWh</small>' : wh.toFixed(2) + '<small>Wh</small>';
    $('eMins').textContent = Math.round(minutes) + ' min';
    $('eCost').textContent = 'Cost so far ≈ ' + (wh / 1000 * PRICE_C_PER_KWH).toFixed(3) + ' c';
    $('eAvg').innerHTML = avgW === null ? '--' : avgW.toFixed(2) + '<small>W</small>';

    if (avgW !== null) {
      const kwhYear = avgW * 24 * 365 / 1000;
      $('eYear').innerHTML = kwhYear.toFixed(1) + '<small>kWh</small>';
      $('eYearCost').textContent = '≈ $' + (kwhYear * PRICE_C_PER_KWH / 100).toFixed(2) + ' NZD a year';
      $('eCo2').innerHTML = (kwhYear * CO2_KG_PER_KWH).toFixed(2) + '<small>kg CO₂e</small>';
    }

    // Bars: energy in each 5-minute block of the last hour
    const { ctx, w, h } = fit(canvas);
    if (!w || !h) return;
    const per = Math.round(300 / every);           // samples per 5 min
    const blocks = [];
    for (let b = 0; b < 12; b++) {
      const end = p.length - (11 - b) * per;
      const seg = p.slice(Math.max(0, end - per), Math.max(0, end));
      const got = nums(seg);
      blocks.push(got.length ? got.reduce((s, x) => s + x * every / 3600, 0) : null);
    }
    const max = Math.max(1e-9, ...nums(blocks));
    const B = 20, T = 22, gap = 6;
    const bw = (w - gap * 11) / 12;
    let hoverB = -1;
    if (E.hover !== null) hoverB = clamp(Math.floor(E.hover / (bw + gap)), 0, 11);
    blocks.forEach((v, b) => {
      const x = b * (bw + gap);
      ctx.fillStyle = '#e3e5ea';
      ctx.beginPath(); ctx.roundRect(x, T, bw, h - T - B, 4); ctx.fill();
      if (v !== null) {
        const bh = (v / max) * (h - T - B);
        ctx.fillStyle = b === hoverB ? COL.yellow : b === 11 ? COL.blue : '#5b6fbf';
        ctx.beginPath(); ctx.roundRect(x, h - B - bh, bw, bh, 4); ctx.fill();
      }
    });
    ctx.font = '11px ' + FONT; ctx.fillStyle = COL.muted; ctx.textAlign = 'center';
    ctx.fillText('-60 min', bw / 2, h - 5);
    ctx.fillText('-30 min', 6 * (bw + gap) - gap / 2, h - 5);
    ctx.fillText('now', 11 * (bw + gap) + bw / 2, h - 5);
    if (hoverB >= 0 && blocks[hoverB] !== null) {
      const label = blocks[hoverB].toFixed(3) + ' Wh in these 5 min';
      ctx.font = '500 11px ' + FONT;
      const tw = ctx.measureText(label).width + 16;
      pill(ctx, clamp(hoverB * (bw + gap) + bw / 2 - tw / 2, 0, w - tw), 10, label, COL.text, '#fff');
    }
  }

  async function load() {
    try {
      E.data = await getHistory();
      setStatus(DEMO ? 'demo' : 'live');
      draw();
    } catch (e) {
      setStatus('offline');
      $('eMins').textContent = 'no history';
    }
  }
  async function loadUnit() {
    try { const s = split((await getData()).rP); if (s && s.unit) E.unit = s.unit; draw(); } catch (e) {}
  }

  trackPointer(canvas, (x) => { E.hover = x; draw(); });
  window.addEventListener('resize', draw);
  loadUnit();
  load();
  setInterval(load, SAMPLE_S * 1000);
}


// ---------- Start whichever page this is ----------
const PAGE = document.body.dataset.page;
if (DEMO) setStatus('demo');
if (PAGE === 'home') initHome();
if (PAGE === 'history') initHistory();
if (PAGE === 'energy') initEnergy();
