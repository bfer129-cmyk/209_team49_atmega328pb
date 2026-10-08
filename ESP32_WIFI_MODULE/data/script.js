const keys = ['rV', 'pV', 'rC', 'pC', 'rP'];

async function update() {
  try {
    const r = await fetch('/data');
    const d = await r.json();
    keys.forEach(k => {
      document.getElementById(k).textContent = d[k];
    });
  } catch (e) {
    // ESP32 not reachable - keep showing the last values
  }
}

setInterval(update, 500);
update();