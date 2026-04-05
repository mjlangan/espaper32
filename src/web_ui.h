#pragma once

#include <Arduino.h>

static const char WEB_UI_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>E-Paper Display</title>
<style>
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif;
    background: #1a1a2e;
    color: #eee;
    min-height: 100vh;
    display: flex;
    flex-direction: column;
    align-items: center;
    padding: 20px;
  }
  h1 {
    font-size: 1.8em;
    margin-bottom: 8px;
    color: #e94560;
  }
  .subtitle {
    color: #888;
    margin-bottom: 30px;
    font-size: 0.9em;
  }
  .card {
    background: #16213e;
    border-radius: 12px;
    padding: 30px;
    max-width: 600px;
    width: 100%;
    margin-bottom: 20px;
    box-shadow: 0 4px 20px rgba(0,0,0,0.3);
  }
  .drop-zone {
    border: 2px dashed #e94560;
    border-radius: 10px;
    padding: 50px 20px;
    text-align: center;
    cursor: pointer;
    transition: all 0.3s ease;
    margin-bottom: 20px;
  }
  .drop-zone:hover, .drop-zone.drag-over {
    background: rgba(233, 69, 96, 0.1);
    border-color: #fff;
  }
  .drop-zone p { margin-bottom: 10px; font-size: 1.1em; }
  .drop-zone .formats { color: #888; font-size: 0.85em; }
  .drop-zone .icon { font-size: 2.5em; margin-bottom: 15px; }
  .preview-container {
    display: none;
    margin-bottom: 20px;
    text-align: center;
  }
  .preview-container img {
    max-width: 100%;
    max-height: 300px;
    border-radius: 8px;
    border: 1px solid #333;
  }
  .preview-container .file-info {
    color: #888;
    font-size: 0.85em;
    margin-top: 8px;
  }
  .btn {
    display: inline-block;
    background: #e94560;
    color: white;
    border: none;
    padding: 14px 40px;
    border-radius: 8px;
    font-size: 1.1em;
    cursor: pointer;
    transition: all 0.2s;
    width: 100%;
  }
  .btn:hover { background: #c73a52; transform: translateY(-1px); }
  .btn:disabled { background: #555; cursor: not-allowed; transform: none; }
  .progress-bar {
    display: none;
    background: #0f3460;
    border-radius: 6px;
    overflow: hidden;
    height: 24px;
    margin-bottom: 15px;
  }
  .progress-bar .fill {
    height: 100%;
    background: linear-gradient(90deg, #e94560, #0f3460);
    width: 0%;
    transition: width 0.3s;
    border-radius: 6px;
  }
  .status {
    text-align: center;
    padding: 10px;
    margin-top: 10px;
    border-radius: 6px;
    display: none;
  }
  .status.success { display: block; background: rgba(0,200,100,0.15); color: #4caf50; }
  .status.error { display: block; background: rgba(255,0,0,0.15); color: #f44336; }
  .status.processing { display: block; background: rgba(233,69,96,0.15); color: #e94560; }
  .info-grid {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 10px;
    font-size: 0.9em;
  }
  .info-item { padding: 8px 12px; background: #0f3460; border-radius: 6px; }
  .info-item .label { color: #888; font-size: 0.8em; }
  .info-item .value { color: #eee; margin-top: 2px; }
  input[type="file"] { display: none; }
</style>
</head>
<body>

<h1>E-Paper Display</h1>
<p class="subtitle">800 x 480 &middot; 6-color Spectra</p>

<div class="card">
  <div class="drop-zone" id="dropZone">
    <div class="icon">&#x1F5BC;</div>
    <p>Drop an image here or click to browse</p>
    <span class="formats">JPEG, PNG, BMP, GIF</span>
  </div>

  <div class="preview-container" id="preview">
    <img id="previewImg" alt="Preview">
    <div class="file-info" id="fileInfo"></div>
  </div>

  <div class="progress-bar" id="progressBar">
    <div class="fill" id="progressFill"></div>
  </div>

  <button class="btn" id="uploadBtn" disabled>Upload to Display</button>

  <div class="status" id="status"></div>
</div>

<div class="card">
  <div class="info-grid" id="infoGrid">
    <div class="info-item">
      <div class="label">Display</div>
      <div class="value">800 x 480</div>
    </div>
    <div class="info-item">
      <div class="label">Colors</div>
      <div class="value">6 (Spectra)</div>
    </div>
    <div class="info-item">
      <div class="label">WiFi</div>
      <div class="value" id="wifiSsid">--</div>
    </div>
    <div class="info-item">
      <div class="label">IP Address</div>
      <div class="value" id="ipAddr">--</div>
    </div>
  </div>
</div>

<input type="file" id="fileInput" accept="image/jpeg,image/png,image/bmp,image/gif">

<script>
const dropZone = document.getElementById('dropZone');
const fileInput = document.getElementById('fileInput');
const preview = document.getElementById('preview');
const previewImg = document.getElementById('previewImg');
const fileInfo = document.getElementById('fileInfo');
const uploadBtn = document.getElementById('uploadBtn');
const progressBar = document.getElementById('progressBar');
const progressFill = document.getElementById('progressFill');
const status = document.getElementById('status');

let selectedFile = null;

dropZone.addEventListener('click', () => fileInput.click());
dropZone.addEventListener('dragover', (e) => {
  e.preventDefault();
  dropZone.classList.add('drag-over');
});
dropZone.addEventListener('dragleave', () => dropZone.classList.remove('drag-over'));
dropZone.addEventListener('drop', (e) => {
  e.preventDefault();
  dropZone.classList.remove('drag-over');
  if (e.dataTransfer.files.length) handleFile(e.dataTransfer.files[0]);
});
fileInput.addEventListener('change', () => {
  if (fileInput.files.length) handleFile(fileInput.files[0]);
});

function handleFile(file) {
  const validTypes = ['image/jpeg', 'image/png', 'image/bmp', 'image/gif'];
  if (!validTypes.includes(file.type)) {
    showStatus('Unsupported file type: ' + file.type, 'error');
    return;
  }
  selectedFile = file;
  const reader = new FileReader();
  reader.onload = (e) => {
    previewImg.src = e.target.result;
    preview.style.display = 'block';
  };
  reader.readAsDataURL(file);
  const sizeKB = (file.size / 1024).toFixed(1);
  fileInfo.textContent = file.name + ' (' + sizeKB + ' KB)';
  uploadBtn.disabled = false;
  status.className = 'status';
  status.style.display = 'none';
}

uploadBtn.addEventListener('click', () => {
  if (!selectedFile) return;
  uploadBtn.disabled = true;
  progressBar.style.display = 'block';
  progressFill.style.width = '0%';
  status.className = 'status';
  status.style.display = 'none';

  const formData = new FormData();
  formData.append('image', selectedFile);

  const xhr = new XMLHttpRequest();
  xhr.open('POST', '/upload');

  xhr.upload.onprogress = (e) => {
    if (e.lengthComputable) {
      const pct = (e.loaded / e.total * 100).toFixed(0);
      progressFill.style.width = pct + '%';
    }
  };

  xhr.onload = () => {
    progressBar.style.display = 'none';
    if (xhr.status === 200) {
      showStatus('Processing image on display... This takes about 15-30 seconds.', 'processing');
      // Poll for completion
      pollStatus();
    } else {
      showStatus('Upload failed: ' + xhr.responseText, 'error');
      uploadBtn.disabled = false;
    }
  };

  xhr.onerror = () => {
    progressBar.style.display = 'none';
    showStatus('Upload failed. Check connection.', 'error');
    uploadBtn.disabled = false;
  };

  xhr.send(formData);
});

function showStatus(msg, type) {
  status.textContent = msg;
  status.className = 'status ' + type;
}

function pollStatus() {
  fetch('/status')
    .then(r => r.json())
    .then(data => {
      if (data.state === 'idle') {
        showStatus('Image displayed successfully!', 'success');
        uploadBtn.disabled = false;
      } else if (data.state === 'error') {
        showStatus('Error: ' + (data.error || 'Unknown error'), 'error');
        uploadBtn.disabled = false;
      } else {
        setTimeout(pollStatus, 2000);
      }
    })
    .catch(() => setTimeout(pollStatus, 3000));
}

// Fetch initial status
fetch('/status')
  .then(r => r.json())
  .then(data => {
    if (data.ssid) document.getElementById('wifiSsid').textContent = data.ssid;
    if (data.ip) document.getElementById('ipAddr').textContent = data.ip;
  })
  .catch(() => {});
</script>

</body>
</html>
)rawliteral";

// WiFi provisioning page served during AP mode
static const char PROVISION_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>E-Paper WiFi Setup</title>
<style>
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif;
    background: #1a1a2e;
    color: #eee;
    min-height: 100vh;
    display: flex;
    flex-direction: column;
    align-items: center;
    padding: 20px;
  }
  h1 { font-size: 1.6em; margin-bottom: 5px; color: #e94560; }
  .subtitle { color: #888; margin-bottom: 25px; font-size: 0.9em; }
  .card {
    background: #16213e;
    border-radius: 12px;
    padding: 24px;
    max-width: 420px;
    width: 100%;
    margin-bottom: 16px;
    box-shadow: 0 4px 20px rgba(0,0,0,0.3);
  }
  .card h2 { font-size: 1.1em; margin-bottom: 14px; color: #ccc; }
  .network-list { list-style: none; max-height: 300px; overflow-y: auto; }
  .network-list li {
    padding: 12px 14px;
    border-radius: 8px;
    cursor: pointer;
    display: flex;
    justify-content: space-between;
    align-items: center;
    transition: background 0.15s;
    margin-bottom: 2px;
  }
  .network-list li:hover { background: rgba(233,69,96,0.15); }
  .network-list li.selected { background: #e94560; color: #fff; }
  .network-list li .ssid { font-weight: 500; }
  .network-list li .meta { font-size: 0.8em; color: #aaa; }
  .network-list li.selected .meta { color: #ddd; }
  .signal { display: flex; align-items: flex-end; gap: 2px; height: 16px; }
  .signal .bar {
    width: 4px;
    background: #555;
    border-radius: 1px;
  }
  .signal .bar.active { background: #4caf50; }
  .selected .signal .bar.active { background: #fff; }
  label { display: block; margin-bottom: 6px; font-size: 0.9em; color: #aaa; }
  input[type="password"], input[type="text"] {
    width: 100%;
    padding: 12px;
    border: 1px solid #333;
    border-radius: 8px;
    background: #0f3460;
    color: #eee;
    font-size: 1em;
    margin-bottom: 14px;
    outline: none;
  }
  input:focus { border-color: #e94560; }
  .show-pass { display: flex; align-items: center; gap: 6px; margin-bottom: 16px; font-size: 0.85em; color: #aaa; cursor: pointer; }
  .show-pass input { width: auto; margin: 0; }
  .btn {
    display: block;
    width: 100%;
    background: #e94560;
    color: white;
    border: none;
    padding: 14px;
    border-radius: 8px;
    font-size: 1.05em;
    cursor: pointer;
    transition: background 0.2s;
  }
  .btn:hover { background: #c73a52; }
  .btn:disabled { background: #555; cursor: not-allowed; }
  .btn.scan-btn { background: #0f3460; margin-bottom: 12px; }
  .btn.scan-btn:hover { background: #1a4a8a; }
  .status-msg {
    text-align: center;
    padding: 10px;
    border-radius: 6px;
    margin-top: 12px;
    display: none;
  }
  .status-msg.show { display: block; }
  .status-msg.info { background: rgba(233,69,96,0.15); color: #e94560; }
  .status-msg.success { background: rgba(0,200,100,0.15); color: #4caf50; }
  .status-msg.error { background: rgba(255,0,0,0.15); color: #f44336; }
  .spinner { display: inline-block; width: 16px; height: 16px; border: 2px solid #e94560;
    border-top-color: transparent; border-radius: 50%; animation: spin 0.8s linear infinite; }
  @keyframes spin { to { transform: rotate(360deg); } }
  .hidden { display: none; }
</style>
</head>
<body>

<h1>E-Paper WiFi Setup</h1>
<p class="subtitle">Connect your display to WiFi</p>

<div class="card">
  <h2>1. Select Network</h2>
  <button class="btn scan-btn" id="scanBtn" onclick="scan()">Scan for Networks</button>
  <ul class="network-list" id="networkList"></ul>
</div>

<div class="card hidden" id="passCard">
  <h2>2. Enter Password</h2>
  <p id="selectedSSID" style="margin-bottom:12px; color:#e94560; font-weight:500;"></p>
  <label for="pass">Password</label>
  <input type="password" id="pass" placeholder="WiFi password" autocomplete="off">
  <label class="show-pass"><input type="checkbox" onchange="togglePass(this)"> Show password</label>
  <button class="btn" id="connectBtn" onclick="connect()">Connect</button>
  <div class="status-msg" id="statusMsg"></div>
</div>

<script>
let networks = [];
let selectedIdx = -1;

function signalBars(rssi) {
  const bars = rssi > -50 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1;
  let h = '';
  for (let i = 0; i < 4; i++) {
    const height = 4 + i * 4;
    h += '<div class="bar' + (i < bars ? ' active' : '') + '" style="height:' + height + 'px"></div>';
  }
  return '<div class="signal">' + h + '</div>';
}

function scan() {
  const btn = document.getElementById('scanBtn');
  btn.disabled = true;
  btn.innerHTML = '<span class="spinner"></span> Scanning...';
  fetch('/scan')
    .then(r => r.json())
    .then(data => {
      networks = data;
      const list = document.getElementById('networkList');
      list.innerHTML = '';
      networks.forEach((n, i) => {
        const li = document.createElement('li');
        li.innerHTML = '<div><div class="ssid">' + n.ssid + '</div><div class="meta">' +
          (n.open ? 'Open' : 'Secured') + '</div></div>' + signalBars(n.rssi);
        li.onclick = () => selectNetwork(i);
        list.appendChild(li);
      });
      btn.disabled = false;
      btn.textContent = 'Rescan';
    })
    .catch(() => {
      btn.disabled = false;
      btn.textContent = 'Scan for Networks';
    });
}

function selectNetwork(idx) {
  selectedIdx = idx;
  const items = document.querySelectorAll('.network-list li');
  items.forEach((li, i) => li.classList.toggle('selected', i === idx));
  const card = document.getElementById('passCard');
  card.classList.remove('hidden');
  document.getElementById('selectedSSID').textContent = networks[idx].ssid;
  document.getElementById('pass').value = '';
  document.getElementById('pass').focus();
  document.getElementById('statusMsg').className = 'status-msg';
  if (networks[idx].open) {
    document.getElementById('pass').placeholder = 'No password needed';
    document.getElementById('pass').disabled = true;
  } else {
    document.getElementById('pass').placeholder = 'WiFi password';
    document.getElementById('pass').disabled = false;
  }
}

function togglePass(cb) {
  document.getElementById('pass').type = cb.checked ? 'text' : 'password';
}

function connect() {
  if (selectedIdx < 0) return;
  const btn = document.getElementById('connectBtn');
  const msg = document.getElementById('statusMsg');
  btn.disabled = true;
  btn.innerHTML = '<span class="spinner"></span> Connecting...';
  msg.className = 'status-msg show info';
  msg.textContent = 'Connecting to ' + networks[selectedIdx].ssid + '...';

  const body = JSON.stringify({
    ssid: networks[selectedIdx].ssid,
    password: document.getElementById('pass').value
  });

  fetch('/connect', { method: 'POST', headers: {'Content-Type':'application/json'}, body: body })
    .then(r => r.json())
    .then(data => {
      if (data.success) {
        msg.className = 'status-msg show success';
        msg.innerHTML = 'Connected! IP: <strong>' + data.ip + '</strong><br>The display will restart. ' +
          'Open <a href="http://' + data.ip + '" style="color:#4caf50">' + data.ip + '</a> to upload images.';
        btn.textContent = 'Connected!';
      } else {
        msg.className = 'status-msg show error';
        msg.textContent = 'Failed: ' + (data.error || 'Could not connect');
        btn.disabled = false;
        btn.textContent = 'Connect';
      }
    })
    .catch(() => {
      msg.className = 'status-msg show error';
      msg.textContent = 'Connection error. Try again.';
      btn.disabled = false;
      btn.textContent = 'Connect';
    });
}

// Auto-scan on load
scan();
</script>

</body>
</html>
)rawliteral";
