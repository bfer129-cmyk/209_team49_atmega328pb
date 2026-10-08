// ---------- Settings you can change ----------
const CYCLES_SHOWN = 2;     // how many waves fit across the box
const SCROLL_SPEED = 1.2;   // how fast the wave moves (cycles per second, slowed down so you can see it)

// ---------- The two waves ----------
// target = latest peak from the ATmega, amp = what's drawn (eases toward target)
const waves = {
  v: { canvas: document.getElementById('waveV'), name: 'Voltage', color: '#7dd3fc',
       target: 0, amp: 0, scale: 0, unit: 'V', shift: 0 },
  i: { canvas: document.getElementById('waveI'), name: 'Current', color: '#fbbf24',
       target: 0, amp: 0, scale: 0, unit: 'A', shift: 0 },
};

// "15.83V" -> { num: 15.83, unit: "V" }
function split(text) {
  const m = String(text).match(/(-?\d+(?:\.\d+)?)\s*([a-zA-Z]*)/);
  return m ? { num: parseFloat(m[1]), unit: m[2] } : null;
}

// ---------- Get new data from the ESP32 ----------
const keys = ['rV', 'pV', 'rC', 'pC', 'rP'];

async function update() {
  try {
    const r = await fetch('/data');
    const d = await r.json();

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

    // Phase angle: current lags voltage by th degrees
    const th = split(d.th);
    if (th) waves.i.shift = th.num * Math.PI / 180;
  } catch (e) {
    // ESP32 not reachable - keep showing the last values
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
  ctx.fillStyle = '#f5f5f5';
  ctx.textAlign = 'left';
  ctx.fillText(w.name, 4, 16);

  // Centre line (0)
  ctx.strokeStyle = 'rgba(255, 255, 255, 0.15)';
  ctx.lineWidth = 1;
  ctx.beginPath(); ctx.moveTo(0, mid); ctx.lineTo(width, mid); ctx.stroke();

  // Dashed lines at +peak and -peak, with the peak value
  if (w.amp > 0) {
    ctx.setLineDash([4, 4]);
    ctx.strokeStyle = 'rgba(255, 255, 255, 0.25)';
    [yOf(w.amp), yOf(-w.amp)].forEach(y => {
      ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke();
    });
    ctx.setLineDash([]);
    ctx.fillStyle = '#a0a0b8';
    ctx.font = '12px -apple-system, sans-serif';
    ctx.textAlign = 'right';
    const txt = w.amp.toFixed(w.amp >= 100 ? 0 : 2) + w.unit;   // 445mA, 15.83V
    ctx.fillText('+' + txt, width - 4, yOf(w.amp) - 4);
    ctx.fillText('-' + txt, width - 4, yOf(-w.amp) + 14);
  }

  // The moving sine wave: y = peak * sin(kx - wt - shift)
  ctx.strokeStyle = w.color;
  ctx.lineWidth = 3;
  ctx.shadowColor = w.color;
  ctx.shadowBlur = 8;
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

// ---------- Animation loop (about 60 times a second) ----------
function animate(ms) {
  const time = ms / 1000;
  drawWave(waves.v, time);
  drawWave(waves.i, time);
  requestAnimationFrame(animate);
}

setInterval(update, 500);
update();
requestAnimationFrame(animate);