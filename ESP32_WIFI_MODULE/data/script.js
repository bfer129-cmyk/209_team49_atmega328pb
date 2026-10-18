// ---------- Settings you can change ----------
const CYCLES_SHOWN = 2;     // how many waves fit across the box
const SCROLL_SPEED = 1.2;   // how fast the wave moves (cycles per second, slowed down so you can see it)

// ---------- The two waves ----------
// target = latest peak from the ATmega, amp = what's drawn (eases toward target)
const waves = {
  v: { canvas: document.getElementById('waveV'), name: 'Voltage', color: '#1d4ed8',
       target: 0, amp: 0, scale: 0, unit: 'V', shift: 0 },
  i: { canvas: document.getElementById('waveI'), name: 'Current', color: '#eab308',
       target: 0, amp: 0, scale: 0, unit: 'A', shift: 0 },
};

// "15.83V" -> { num: 15.83, unit: "V" }
function split(text) {
  const m = String(text).match(/(-?\d+(?:\.\d+)?)\s*([a-zA-Z]*)/);
  return m ? { num: parseFloat(m[1]), unit: m[2] } : null;
}

// =====================================================================
//  DEMO MODE: fake readings so you can preview without the power monitor
//  Turns on when you open index.html straight from your Mac (double-click),
//  or when you add ?demo to the address, e.g. http://192.168.4.1/?demo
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
    rP: p.toFixed(2) + 'W',  fq: (506 + Math.sin(t / 3)).toFixed(1) + 'Hz',
    th: th.toFixed(2) + 'deg',
  };
}

function fakeHistory() {
  const p = [], v = [], i = [];
  for (let k = 0; k < 720; k++) {                          // 60 min of 5 s samples
    if (k > 400 && k < 440) { p.push(null); v.push(null); i.push(null); continue; } // "unplugged"
    p.push(+(2.3 + 0.8 * Math.sin(k / 40) + 0.15 * Math.sin(k / 3)).toFixed(2));
    v.push(+(11.3 + 0.4 * Math.sin(k / 55)).toFixed(2));
    i.push(Math.round(300 + 50 * Math.sin(k / 40)));
  }
  return { every: 5, p, v, i };
}

// Status pill in the top bar: Live (green) / Offline (red) / Demo
function setStatus(state) {
  const pill = document.getElementById('status');
  pill.className = 'status ' + state;
  document.getElementById('statusText').textContent =
    state === 'live' ? 'Live' : state === 'demo' ? 'Demo data' : 'Offline';
}

// ---------- Get new data from the ESP32 ----------
const keys = ['rV', 'pV', 'rC', 'pC', 'rP'];

async function update() {
  try {
    const d = DEMO ? fakeData() : await (await fetch('/data')).json();
    setStatus(DEMO ? 'demo' : 'live');

    keys.forEach(k => {
      document.getElementById(k).textContent = d[k];
    });
    document.querySelectorAll('.fq').forEach(el => {
      el.textContent = d.fq;
    });

    // Peaks set the height of each wave
    const pv = split(d.pV);
    if (pv) { waves.v.target = pv.num; waves.v.unit = pv.unit || 'V'; }
    const pc = split(d.pC);
    if (pc) { waves.i.target = pc.num; waves.i.unit = pc.unit || 'A'; }

    // Remember units for the history graph
    const u = { p: split(d.rP), v: split(d.rV), i: split(d.rC) };
    for (const k in u) if (u[k] && u[k].unit) hist.units[k] = u[k].unit;

    // Phase angle: current lags voltage by th degrees
    const th = split(d.th);
    if (th) waves.i.shift = th.num * Math.PI / 180;
  } catch (e) {
    setStatus('offline');      // ESP32 not reachable - keep showing the last values
  }
}

// ---------- Draw one wave ----------
function drawWave(w, time) {
  const c = w.canvas;
  const ctx = c.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  const width = c.clientWidth;
  const height = c.clientHeight;
  if (c.width !== width * dpr || c.height !== height * dpr) {
    c.width = width * dpr;
    c.height = height * dpr;
  }
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, width, height);
  if (!width || !height) return;      // hidden on this phone tab

  // Smoothly grow/shrink toward the newest peak
  w.amp += (w.target - w.amp) * 0.08;
  // The scale only grows, so you can SEE the peak go up and down
  if (w.target * 1.25 > w.scale) w.scale = w.target * 1.25;
  const scale = w.scale || 1;

  const mid = height / 2;
  const half = height / 2 - 14;        // room at top and bottom
  const yOf = (val) => mid - (val / scale) * half;

  // Name in the corner
  ctx.font = '600 14px -apple-system, sans-serif';
  ctx.fillStyle = '#16161d';
  ctx.textAlign = 'left';
  ctx.fillText(w.name, 4, 16);

  // Centre line (0)
  ctx.strokeStyle = 'rgba(0, 0, 0, 0.10)';
  ctx.lineWidth = 1;
  ctx.beginPath(); ctx.moveTo(0, mid); ctx.lineTo(width, mid); ctx.stroke();

  // Dashed lines at +peak and -peak, with the peak value
  if (w.amp > 0) {
    ctx.setLineDash([4, 4]);
    ctx.strokeStyle = 'rgba(0, 0, 0, 0.18)';
    [yOf(w.amp), yOf(-w.amp)].forEach(y => {
      ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke();
    });
    ctx.setLineDash([]);
    ctx.fillStyle = '#8a8a99';
    ctx.font = '12px -apple-system, sans-serif';
    ctx.textAlign = 'right';
    const txt = w.amp.toFixed(w.amp >= 100 ? 0 : 2) + w.unit;   // 445mA, 15.83V
    ctx.fillText('+' + txt, width - 4, yOf(w.amp) - 4);
    ctx.fillText('-' + txt, width - 4, yOf(-w.amp) + 14);
  }

  // The moving sine wave: y = peak * sin(kx - wt - shift)
  ctx.strokeStyle = w.color;
  ctx.lineWidth = 3;
  ctx.shadowColor = w.color + '66';   // soft glow
  ctx.shadowBlur = 6;
  ctx.beginPath();
  for (let x = 0; x <= width; x += 2) {
    const angle = (x / width) * CYCLES_SHOWN * 2 * Math.PI
                - time * SCROLL_SPEED * 2 * Math.PI
                - w.shift;
    const y = yOf(w.amp * Math.sin(angle));
    x === 0 ? ctx.moveTo(x, y) : ctx.lineTo(x, y);
  }
  ctx.stroke();
  ctx.shadowBlur = 0;
}

// =====================================================================
//  Real Power: interactive particle DNA helix
// =====================================================================
const POWER_MAX = 5;        // watts that count as "full power" - change to suit your circuit

const helix = {
  canvas: document.getElementById('helix'),
  particles: [],
  rot: 0,          // spin angle
  tilt: 0.35,      // forward/back tilt (drag up/down)
  vel: 0,          // leftover spin after you let go
  level: 0,        // 0..1, eases toward target
  target: 0,       // 0..1 from the latest power reading
  burst: 0,        // 0..1, explosion that fades out
  lastPower: null,
  mouse: null,
  dragging: false, lastX: 0, lastY: 0, moved: 0,
  lastNow: null,
};
document.getElementById('meterMax').textContent = POWER_MAX + ' W';

const clamp = (v, lo = 0, hi = 1) => Math.max(lo, Math.min(hi, v));

// Colours: one strand dark blue, the other yellow
const HELIX_BLUE   = [30, 64, 175];
const HELIX_YELLOW = [234, 179, 8];
function helixColour(kind, along) {
  if (kind === 0) return HELIX_BLUE;                                 // strand A
  if (kind === 1) return HELIX_YELLOW;                               // strand B
  if (kind === 2) return along < 0.5 ? HELIX_BLUE : HELIX_YELLOW;    // rung: half and half
  return Math.random() < 0.5 ? HELIX_BLUE : HELIX_YELLOW;            // dust: a mix of both
}

// Build the particles once
(function buildHelix() {
  const STEPS = 70;   // number of "rungs" (base pairs)
  function make(t, kind, along) {
    const [r, g, b] = helixColour(kind, along);
    return {
      t, kind, along, r, g, b,
      jx: Math.random() - 0.5, jy: Math.random() - 0.5, jz: Math.random() - 0.5,
      size: kind === 3 ? 0.5 + Math.random() * 1.0 : 0.7 + Math.random() * 1.3,
      seed: Math.random() * 1000,
    };
  }
  for (let s = 0; s < STEPS; s++) {
    const t = s / (STEPS - 1);
    for (let strand = 0; strand < 2; strand++) {            // the two backbones
      for (let k = 0; k < 9; k++) helix.particles.push(make(t + (Math.random() - 0.5) / STEPS, strand, 0));
    }
    for (let k = 0; k < 5; k++) helix.particles.push(make(t, 2, Math.random()));  // the rung
  }
  for (let k = 0; k < 250; k++) helix.particles.push(make(Math.random(), 3, Math.random())); // floating dust
})();

// "2.30W" -> 2.30 (also handles mW / kW)
function parsePower(text) {
  const p = split(text);
  if (!p) return null;
  if (p.unit === 'mW') return p.num / 1000;
  if (p.unit === 'kW') return p.num * 1000;
  return p.num;
}

function drawHelix(now) {
  const c = helix.canvas;
  const ctx = c.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  const w = c.clientWidth, h = c.clientHeight;
  if (c.width !== w * dpr || c.height !== h * dpr) { c.width = w * dpr; c.height = h * dpr; }
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);
  if (!w || !h) { helix.lastNow = now; return; }   // hidden on this phone tab

  const dt = helix.lastNow === null ? 0 : Math.min(0.05, (now - helix.lastNow) / 1000);
  helix.lastNow = now;
  const time = now / 1000;

  // ---- React to the power reading ----
  const p = parsePower(document.getElementById('rP').textContent);
  if (p !== null) {
    helix.target = clamp(p / POWER_MAX);
    if (helix.lastPower !== null && Math.abs(p - helix.lastPower) > 0.1 * POWER_MAX) {
      helix.burst = Math.min(1, helix.burst + 0.4);          // pulse on a big power change
    }
    helix.lastPower = p;
    document.getElementById('meterFill').style.width = (helix.target * 100) + '%';
  }
  helix.level += (helix.target - helix.level) * Math.min(1, dt * 2);
  const L = helix.level;

  // ---- Spin: automatic (faster with more power) + your drag ----
  if (!helix.dragging) {
    helix.rot += (0.4 + L * 2.4) * dt + helix.vel;
    helix.vel *= 0.95;
  }
  helix.burst *= Math.pow(0.15, dt);

  // ---- Shape ----
  const cx = w / 2, cy = h / 2;
  const len = h * 0.8;                       // length of the helix
  const R = Math.min(w * 0.26, 70);          // radius
  const TURNS = 2.6;
  const lean = -0.3;                         // diagonal, like the picture
  const cosL = Math.cos(lean), sinL = Math.sin(lean);
  const cosT = Math.cos(helix.tilt), sinT = Math.sin(helix.tilt);

  for (const q of helix.particles) {
    const a = q.t * TURNS * 2 * Math.PI + helix.rot;
    let x, z, y = (q.t - 0.5) * len;
    if (q.kind < 2) {                        // backbone strand A or B
      const ang = a + q.kind * Math.PI;
      x = R * Math.cos(ang); z = R * Math.sin(ang);
    } else if (q.kind === 2) {               // rung from strand A to strand B
      const f = 1 - 2 * q.along;
      x = R * Math.cos(a) * f; z = R * Math.sin(a) * f;
    } else {                                 // dust floating around
      const ang = a + q.seed, rr = R * (0.6 + 1.6 * q.along);
      x = rr * Math.cos(ang); z = rr * Math.sin(ang);
    }

    // Ends break apart into dust - more with more power and when it bursts
    const edge = Math.pow(Math.abs(q.t - 0.5) * 2, 3);
    const energy = 2 + 4 * L + 45 * helix.burst + edge * (25 + 45 * L) + (q.kind === 3 ? 20 : 0);
    const wob = Math.sin(time * (1 + L * 3) + q.seed);
    x += q.jx * energy + wob * edge * 8;
    y += q.jy * energy;
    z += q.jz * energy;

    // Tilt, then 3D perspective, then lean
    const y2 = y * cosT - z * sinT;
    const z2 = y * sinT + z * cosT;
    const sc = 400 / (400 + z2);
    const sx = x * sc, sy = y2 * sc;
    let px = cx + sx * cosL - sy * sinL;
    let py = cy + sx * sinL + sy * cosL;

    // Your finger / cursor pushes particles away
    if (helix.mouse) {
      const dx = px - helix.mouse.x, dy = py - helix.mouse.y;
      const d2 = dx * dx + dy * dy;
      if (d2 < 3600) {
        const d = Math.sqrt(d2) || 1, push = ((60 - d) / 60) * 25;
        px += (dx / d) * push; py += (dy / d) * push;
      }
    }

    const depth = clamp((z2 + R) / (2 * R));               // 0 = front, 1 = back
    const alpha = clamp((0.45 + 0.45 * L - (q.kind === 3 ? 0.15 : 0)) * (1.1 - 0.5 * depth), 0.08, 0.95);
    ctx.fillStyle = `rgba(${q.r}, ${q.g}, ${q.b}, ${alpha})`;
    ctx.beginPath();
    ctx.arc(px, py, q.size * sc * (0.8 + 0.6 * L), 0, Math.PI * 2);
    ctx.fill();
  }
}

// ---- Touch / mouse controls ----
(function helixControls() {
  const c = helix.canvas;
  const pos = (e) => { const r = c.getBoundingClientRect(); return { x: e.clientX - r.left, y: e.clientY - r.top }; };
  c.addEventListener('pointerdown', (e) => {
    helix.dragging = true; helix.moved = 0;
    helix.lastX = e.clientX; helix.lastY = e.clientY;
    c.setPointerCapture(e.pointerId);
  });
  c.addEventListener('pointermove', (e) => {
    helix.mouse = pos(e);
    if (!helix.dragging) return;
    const dx = e.clientX - helix.lastX, dy = e.clientY - helix.lastY;
    helix.rot += dx * 0.01;
    helix.vel = dx * 0.002;
    helix.tilt = clamp(helix.tilt + dy * 0.005, -0.8, 0.8);
    helix.moved += Math.abs(dx) + Math.abs(dy);
    helix.lastX = e.clientX; helix.lastY = e.clientY;
  });
  const end = () => {
    if (helix.dragging && helix.moved < 6) helix.burst = 1;   // a tap = burst
    helix.dragging = false;
  };
  c.addEventListener('pointerup', end);
  c.addEventListener('pointercancel', () => { helix.dragging = false; });
  c.addEventListener('pointerleave', () => { helix.mouse = null; });
})();

// =====================================================================
//  History graph (data is saved on the ESP32, so you see what happened
//  even while nobody had the page open)
// =====================================================================
const hist = {
  canvas: document.getElementById('histChart'),
  data: null,                  // { every: 5, p: [...], v: [...], i: [...] }
  what: 'p',                   // 'p' power, 'v' voltage, 'i' current
  minutes: 60,
  units: { p: 'W', v: 'V', i: 'mA' },
  colors: { p: '#1e40af', v: '#1d4ed8', i: '#eab308' },
  hover: null,                 // x position of your finger / cursor
};

async function loadHistory() {
  try {
    hist.data = DEMO ? fakeHistory() : await (await fetch('/history', { cache: 'no-store' })).json();
    drawHistory();
  } catch (e) {
    document.getElementById('histNote').textContent = 'Could not load history';
  }
}

function fmtAgo(sec) {
  if (sec < 60) return Math.round(sec) + ' s ago';
  return (sec / 60).toFixed(sec < 600 ? 1 : 0) + ' min ago';
}

function drawHistory() {
  const c = hist.canvas;
  const ctx = c.getContext('2d');
  const dpr = window.devicePixelRatio || 1;
  const w = c.clientWidth, h = c.clientHeight;
  if (c.width !== w * dpr || c.height !== h * dpr) { c.width = w * dpr; c.height = h * dpr; }
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);
  const note = document.getElementById('histNote');
  if (!hist.data) return;

  const every = hist.data.every;
  const all = hist.data[hist.what];
  const n = Math.min(all.length, Math.round(hist.minutes * 60 / every));
  const pts = all.slice(all.length - n);              // newest is last
  const slots = Math.round(hist.minutes * 60 / every); // full width = chosen time range
  const unit = hist.units[hist.what];
  const color = hist.colors[hist.what];

  const nums = pts.filter(v => v !== null);
  if (!nums.length) {
    note.textContent = 'No readings saved yet - history fills up over time (one sample every ' + every + ' s)';
    return;
  }
  note.textContent = 'Saved on the ESP32 · one sample every ' + every + ' s · ' +
                     Math.round(pts.length * every / 60) + ' min recorded so far';

  // Axes
  const L = 52, R = 10, T = 10, B = 24;               // margins
  let lo = Math.min(...nums), hi = Math.max(...nums);
  if (hi - lo < 1e-6) { hi += 1; lo -= 1; }
  const pad = (hi - lo) * 0.15; hi += pad; lo -= pad;
  const xOf = (k) => L + ((slots - pts.length + k) / (slots - 1)) * (w - L - R);
  const yOf = (v) => T + (1 - (v - lo) / (hi - lo)) * (h - T - B);

  // Grid + labels
  ctx.font = '11px -apple-system, sans-serif';
  ctx.fillStyle = '#8a8a99';
  ctx.strokeStyle = 'rgba(0, 0, 0, 0.07)';
  ctx.lineWidth = 1;
  ctx.textAlign = 'right';
  for (let g = 0; g <= 3; g++) {
    const v = lo + (hi - lo) * g / 3, y = yOf(v);
    ctx.beginPath(); ctx.moveTo(L, y); ctx.lineTo(w - R, y); ctx.stroke();
    ctx.fillText(v.toFixed(Math.abs(hi) >= 100 ? 0 : 2) + unit, L - 6, y + 4);
  }
  ctx.textAlign = 'center';
  [[0, '-' + hist.minutes + ' min'], [0.5, '-' + hist.minutes / 2 + ' min'], [1, 'now']].forEach(([f, t]) => {
    ctx.fillText(t, L + f * (w - L - R), h - 6);
  });

  // Line (breaks where there was no data), with a soft fill underneath
  const grad = ctx.createLinearGradient(0, T, 0, h - B);
  grad.addColorStop(0, color + '33');
  grad.addColorStop(1, color + '00');
  let run = [];
  const flush = () => {
    if (run.length > 1) {
      ctx.beginPath();
      ctx.moveTo(run[0][0], h - B);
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

  // Hover / touch: show the value at that moment
  if (hist.hover !== null) {
    let best = -1, bestD = 1e9;
    pts.forEach((v, k) => {
      if (v === null) return;
      const d = Math.abs(xOf(k) - hist.hover);
      if (d < bestD) { bestD = d; best = k; }
    });
    if (best >= 0 && bestD < 30) {
      const x = xOf(best), y = yOf(pts[best]);
      ctx.strokeStyle = 'rgba(0, 0, 0, 0.25)';
      ctx.setLineDash([3, 3]);
      ctx.beginPath(); ctx.moveTo(x, T); ctx.lineTo(x, h - B); ctx.stroke();
      ctx.setLineDash([]);
      ctx.beginPath(); ctx.arc(x, y, 4, 0, Math.PI * 2);
      ctx.fillStyle = color; ctx.fill();
      const label = pts[best].toFixed(2) + unit + ' · ' + fmtAgo((pts.length - 1 - best) * every);
      ctx.font = '600 12px -apple-system, sans-serif';
      const tw = ctx.measureText(label).width + 14;
      const bx = Math.min(Math.max(x - tw / 2, L), w - R - tw);
      ctx.fillStyle = '#16161d';
      ctx.beginPath(); ctx.roundRect(bx, T, tw, 22, 6); ctx.fill();
      ctx.fillStyle = '#fff'; ctx.textAlign = 'center';
      ctx.fillText(label, bx + tw / 2, T + 15);
    }
  }
}

// Buttons: Power / Voltage / Current and 10 / 30 / 60 min
function setupTabs(id, onPick) {
  const box = document.getElementById(id);
  box.addEventListener('click', (e) => {
    const b = e.target.closest('button');
    if (!b) return;
    box.querySelectorAll('button').forEach(x => x.classList.toggle('on', x === b));
    onPick(b);
    drawHistory();
  });
}
setupTabs('histWhat', (b) => { hist.what = b.dataset.k; });
setupTabs('histRange', (b) => { hist.minutes = Number(b.dataset.m); });

hist.canvas.addEventListener('pointerdown', (e) => {   // tap on a phone
  hist.hover = e.clientX - hist.canvas.getBoundingClientRect().left;
  drawHistory();
});
hist.canvas.addEventListener('pointermove', (e) => {
  hist.hover = e.clientX - hist.canvas.getBoundingClientRect().left;
  drawHistory();
});
hist.canvas.addEventListener('pointerleave', (e) => {
  if (e.pointerType === 'mouse') { hist.hover = null; drawHistory(); }   // on a phone the value stays until you tap elsewhere
});
window.addEventListener('resize', drawHistory);

loadHistory();
setInterval(loadHistory, 5000);   // new sample every 5 s

// ---------- Animation loop (about 60 times a second) ----------
function animate(ms) {
  const time = ms / 1000;
  drawWave(waves.v, time);
  drawWave(waves.i, time);
  drawHelix(ms);
  requestAnimationFrame(animate);
}

// ---------- Phone tab bar: Live / Power / History ----------
function showView(name) {
  document.querySelectorAll('.card[data-view]').forEach(c => c.classList.toggle('show', c.dataset.view === name));
  document.querySelectorAll('.tabbar button').forEach(b => b.classList.toggle('on', b.dataset.go === name));
  window.scrollTo(0, 0);
  requestAnimationFrame(drawHistory);   // redraw the graph now that it's visible
}
document.querySelector('.tabbar').addEventListener('click', (e) => {
  const b = e.target.closest('button');
  if (b) showView(b.dataset.go);
});
showView('live');
if (DEMO) setStatus('demo');

setInterval(update, 500);
update();
requestAnimationFrame(animate);