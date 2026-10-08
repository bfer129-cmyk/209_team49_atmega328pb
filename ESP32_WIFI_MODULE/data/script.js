async function update() {
  try {
    const r = await fetch('/value');
    document.getElementById('value').textContent = await r.text();
  } catch (e) {
    document.getElementById('value').textContent = 'offline';
  }
}

setInterval(update, 500);
update();