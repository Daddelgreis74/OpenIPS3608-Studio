/**
 * FNIRSI IPS3608 Studio - Main Renderer Application
 */

(function () {
  'use strict';

const ipsApi = (typeof window !== 'undefined' && window.ipsApi) ? window.ipsApi : null;

// ==========================================================================
// i18n Initialization (German, English, French)
// ==========================================================================
const LANGUAGES = ['de', 'en', 'fr'];
const translator = I18nCore.createTranslator(
  I18nLocales,
  I18nCore.resolveLanguage(localStorage.getItem('language'), navigator.language, LANGUAGES)
);
const t = translator.t;

// Application State
const state = {
  connected: false,
  connecting: false,
  manualDisconnect: false,
  keyLocked: localStorage.getItem('pcControlMode') !== 'false',
  preferredComPort: localStorage.getItem('preferredComPort') || 'AUTO',
  isRefreshingPorts: false,
  detectedPortName: null,
  outputOn: false,
  targetVoltage: 12.00,
  targetCurrent: 2.00,
  inputVoltage: 0.00,
  actualVoltage: 0.00,
  actualCurrent: 0.00,
  actualPower: 0.00,
  temperature: 24.5,
  mode: 'CV',
  capacityAh: 0.00,
  energyWh: 0.00,
  startTime: null,
  brightness: 15,
  buzzer: 1,
  meteringOn: false,
  maxVoltage: 36.0,
  maxCurrent: 8.2,
  maxPower: 300.0,
  maxLimits: {
    ovp: 38.0,
    ocp: 8.5,
    opp: 320.0,
    otp: 95.0,
    lvp: 36.0
  },
  hwPresets: [],
  hwPresetSaveMode: false,

  // Scope & Automation State
  scopeZoom: 1.0,
  scopeHoverX: null,
  activeTab: 'scope',
  automation: {
    active: null,
    timer: null,
    steps: [],
    stepIndex: 0,
    cycle: 1,
    totalCycles: 1,
    autoOff: true
  },
  hwPulser: {
    supported: false,
    running: false,
    waveform: 'ramp',
    autoOff: true,
    beep: true,
    phaseOn: false,
    voltage: 1.0,
    current: 1.5,
    riseSec: 1.5,
    fallSec: 1.5,
    cycles: 0,
    currentCycle: 0
  },

  // Serial Communication Buffers
  readBuffer: new Uint8Array(0),
  pnpPorts: [],
  awaitingLimitsRefresh: false,
  webSerialPort: null,
  webSerialReader: null,
  webSerialWriter: null,

  // Data Logger
  logging: false,
  logData: [],

  // Protection Status
  protection: {
    code: 0,
    ovp: false,
    ocp: false,
    opp: false,
    otp: false,
    scp: false,
    lvp: false
  },

  // Scope Waveform History
  history: [],
  timebaseSeconds: 30,

  // Hardware Protection Limits (Registers 0xD1 - 0xD5)
  protectionLimits: {
    ovp: 38.00,
    ocp: 8.20,
    opp: 300.0,
    otp: 80.0,
    lvp: 0.00
  },

  // Device Hardware Info
  deviceInfo: {
    model: 'IPS3608',
    firmware: '',
    serial: ''
  },

  // SW3518S USB-C / USB-A Fast Charger (OpenFW v1.1+)
  usbCharger: null,
  usbPollTick: 0,

  // GitHub Updater
  updateInfo: null,
  updating: false
};

// UI Element References
const elements = {
  selLanguage: document.getElementById('selLanguage'),
  selSerialPort: document.getElementById('selSerialPort'),
  btnCheckUpdate: document.getElementById('btnCheckUpdate'),
  btnCheckUpdateText: document.getElementById('btnCheckUpdateText'),

  // Device Info Chip
  deviceInfoChip: document.getElementById('deviceInfoChip'),
  chipModelText: document.getElementById('chipModelText'),
  chipFwText: document.getElementById('chipFwText'),
  chipSnText: document.getElementById('chipSnText'),
  btnKeyLock: document.getElementById('btnKeyLock'),
  btnKeyLockText: document.getElementById('btnKeyLockText'),
  btnOpenProtectionModal: document.getElementById('btnOpenProtectionModal'),
  btnBootloader: document.getElementById('btnBootloader'),

  usbStatusPill: document.getElementById('usbStatusPill'),
  usbStatusLabel: document.getElementById('usbStatusLabel'),

  outputPill: document.getElementById('outputPill'),
  outputPillText: document.getElementById('outputPillText'),
  btnMasterPower: document.getElementById('btnMasterPower'),
  btnMasterPowerLabel: document.getElementById('btnMasterPowerLabel'),

  dispActualVoltage: document.getElementById('dispActualVoltage'),
  dispActualCurrent: document.getElementById('dispActualCurrent'),
  dispActualPower: document.getElementById('dispActualPower'),
  barVoltage: document.getElementById('barVoltage'),
  barCurrent: document.getElementById('barCurrent'),
  barPower: document.getElementById('barPower'),

  modeBadge: document.getElementById('modeBadge'),
  vinBadge: document.getElementById('vinBadge'),
  tempBadge: document.getElementById('tempBadge'),
  meteringBadge: document.getElementById('meteringBadge'),
  dispCapacityAh: document.getElementById('dispCapacityAh'),
  dispEnergyWh: document.getElementById('dispEnergyWh'),
  dispUptime: document.getElementById('dispUptime'),
  btnResetCapacity: document.getElementById('btnResetCapacity'),

  // Protection Indicators (Pills)
  flagOvp: document.getElementById('flagOvp'),
  flagOcp: document.getElementById('flagOcp'),
  flagOpp: document.getElementById('flagOpp'),
  flagOtp: document.getElementById('flagOtp'),
  flagScp: document.getElementById('flagScp'),

  // Hardware Protection Modal
  modalProtectionSettings: document.getElementById('modalProtectionSettings'),
  btnCloseProtectionModal: document.getElementById('btnCloseProtectionModal'),
  btnRefreshProtectionLimits: document.getElementById('btnRefreshProtectionLimits'),
  btnSaveProtectionLimits: document.getElementById('btnSaveProtectionLimits'),
  protectionSaveFeedback: document.getElementById('protectionSaveFeedback'),
  inputLimitOvp: document.getElementById('inputLimitOvp'),
  inputLimitOcp: document.getElementById('inputLimitOcp'),
  inputLimitOpp: document.getElementById('inputLimitOpp'),
  inputLimitOtp: document.getElementById('inputLimitOtp'),
  inputLimitLvp: document.getElementById('inputLimitLvp'),
  sliderBrightness: document.getElementById('sliderBrightness'),
  dispBrightnessVal: document.getElementById('dispBrightnessVal'),
  sliderBuzzer: document.getElementById('sliderBuzzer'),
  dispBuzzerVal: document.getElementById('dispBuzzerVal'),
  btnSaveHwPresetMode: document.getElementById('btnSaveHwPresetMode'),
  hwPresetsGrid: document.getElementById('hwPresetsGrid'),

  inputTargetVoltage: document.getElementById('inputTargetVoltage'),
  sliderVoltage: document.getElementById('sliderVoltage'),
  inputTargetCurrent: document.getElementById('inputTargetCurrent'),
  sliderCurrent: document.getElementById('sliderCurrent'),

  scopeCanvas: document.getElementById('scopeCanvas'),
  scopeControlsBar: document.getElementById('scopeControlsBar'),
  scopeLegendGroup: document.getElementById('scopeLegendGroup'),
  timebaseSelect: document.getElementById('timebaseSelect'),
  btnToggleLog: document.getElementById('btnToggleLog'),
  btnRecordText: document.getElementById('btnRecordText'),
  logCounter: document.getElementById('logCounter'),
  btnExportCsv: document.getElementById('btnExportCsv'),

  // Paket B: Tabs, Sweep & Sequencer
  tabBtnScope: document.getElementById('tabBtnScope'),
  tabBtnSweep: document.getElementById('tabBtnSweep'),
  tabBtnSequencer: document.getElementById('tabBtnSequencer'),
  tabBtnPulser: document.getElementById('tabBtnPulser'),
  tabBtnUsb: document.getElementById('tabBtnUsb'),
  tabPaneScope: document.getElementById('tabPaneScope'),
  tabPaneSweep: document.getElementById('tabPaneSweep'),
  tabPaneSequencer: document.getElementById('tabPaneSequencer'),
  tabPanePulser: document.getElementById('tabPanePulser'),
  tabPaneUsb: document.getElementById('tabPaneUsb'),
  usbChipBadge: document.getElementById('usbChipBadge'),
  usbProtoBadge: document.getElementById('usbProtoBadge'),
  usbPortCBadge: document.getElementById('usbPortCBadge'),
  usbPortABadge: document.getElementById('usbPortABadge'),
  dispUsbVoltage: document.getElementById('dispUsbVoltage'),
  dispUsbCurrentC: document.getElementById('dispUsbCurrentC'),
  dispUsbCurrentA: document.getElementById('dispUsbCurrentA'),
  dispUsbPower: document.getElementById('dispUsbPower'),
  usbModeSelect: document.getElementById('usbModeSelect'),
  usbMaxCurrent: document.getElementById('usbMaxCurrent'),
  usbStatusText: document.getElementById('usbStatusText'),
  btnResetUsbPd: document.getElementById('btnResetUsbPd'),
  btnApplyUsbConfig: document.getElementById('btnApplyUsbConfig'),
  automationRunningBadge: document.getElementById('automationRunningBadge'),
  pulserWaveform: document.getElementById('pulserWaveform'),
  pulserVoltage: document.getElementById('pulserVoltage'),
  pulserCurrent: document.getElementById('pulserCurrent'),
  pulserRise: document.getElementById('pulserRise'),
  pulserFall: document.getElementById('pulserFall'),
  pulserCycles: document.getElementById('pulserCycles'),
  pulserAutoOff: document.getElementById('pulserAutoOff'),
  pulserBeep: document.getElementById('pulserBeep'),
  pulserProgressText: document.getElementById('pulserProgressText'),
  btnTogglePulser: document.getElementById('btnTogglePulser'),
  sweepMode: document.getElementById('sweepMode'),
  sweepFixedLabel: document.getElementById('sweepFixedLabel'),
  sweepFixedVal: document.getElementById('sweepFixedVal'),
  sweepStart: document.getElementById('sweepStart'),
  sweepStop: document.getElementById('sweepStop'),
  sweepStep: document.getElementById('sweepStep'),
  sweepDwell: document.getElementById('sweepDwell'),
  sweepAutoOff: document.getElementById('sweepAutoOff'),
  sweepProgressText: document.getElementById('sweepProgressText'),
  btnToggleSweep: document.getElementById('btnToggleSweep'),
  seqCycles: document.getElementById('seqCycles'),
  seqAutoOff: document.getElementById('seqAutoOff'),
  btnAddSeqRow: document.getElementById('btnAddSeqRow'),
  seqTableBody: document.getElementById('seqTableBody'),
  seqProgressText: document.getElementById('seqProgressText'),
  btnToggleSeq: document.getElementById('btnToggleSeq')
};

// ==========================================================================
// Serial Communication & Auto-Detection Engine (Preload Serial Bridge)
// ==========================================================================

async function scanSystemComPorts() {
  if (!ipsApi) return [];
  try {
    if (typeof ipsApi.listSerialPorts === 'function') {
      const info = await ipsApi.listSerialPorts();
      state.pnpPorts = (info && Array.isArray(info.ports)) ? info.ports : [];
      return state.pnpPorts;
    }
    const ports = await ipsApi.scanPorts();
    state.pnpPorts = Array.isArray(ports) ? ports : [];
    return state.pnpPorts;
  } catch (err) {
    console.warn('PnP scan failed:', err);
    return [];
  }
}

function renderSerialPortOptions() {
  const sel = elements.selSerialPort;
  if (!sel) return;

  const currentVal = state.preferredComPort || 'AUTO';
  sel.innerHTML = '';

  const autoOpt = document.createElement('option');
  autoOpt.value = 'AUTO';
  autoOpt.textContent = t('header.com_auto');
  sel.appendChild(autoOpt);

  const seen = new Set(['AUTO']);
  for (const entry of state.pnpPorts || []) {
    const portName = entry && (entry.comPort || entry.port);
    if (!portName || seen.has(portName)) continue;
    seen.add(portName);
    const opt = document.createElement('option');
    opt.value = portName;
    if (entry.isFnirsi) {
      opt.textContent = `${portName} (IPS3608)`;
    } else if (entry.isOpenDws) {
      opt.textContent = `${portName} (DWS-200)`;
    } else if (entry.is2c23t) {
      opt.textContent = `${portName} (2C23T)`;
    } else {
      opt.textContent = portName;
    }
    sel.appendChild(opt);
  }

  if (currentVal !== 'AUTO' && !seen.has(currentVal)) {
    const savedOpt = document.createElement('option');
    savedOpt.value = currentVal;
    savedOpt.textContent = currentVal;
    sel.appendChild(savedOpt);
  }
  sel.value = currentVal;
}

function syncUsbLedFromState() {
  if (state.connected) {
    updateUsbLedUI('connected', state.detectedPortName);
  } else if (state.connecting) {
    updateUsbLedUI('connecting', state.detectedPortName);
  } else {
    const best = state.preferredComPort !== 'AUTO'
      ? state.pnpPorts.find(p => (p.comPort || p.port) === state.preferredComPort)
      : (state.pnpPorts.find(p => p.isFnirsi) || state.pnpPorts.find(p => !p.isOpenDws && !p.is2c23t && (p.isKnownUsb || p.isUsb)));
    updateUsbLedUI('searching', best ? (best.comPort || best.port) : 'USB');
  }
}

function updateUsbLedUI(statusMode, portName = null) {
  if (!elements.usbStatusPill || !elements.usbStatusLabel) return;
  elements.usbStatusPill.classList.remove('usb-led-searching', 'usb-led-connecting', 'usb-led-connected');

  if (statusMode === 'connected') {
    elements.usbStatusPill.classList.add('usb-led-connected');
    elements.usbStatusLabel.textContent = portName || 'USB';
    elements.usbStatusPill.title = t('header.usb_connected', { port: portName || 'USB' });
  } else if (statusMode === 'connecting') {
    elements.usbStatusPill.classList.add('usb-led-connecting');
    elements.usbStatusLabel.textContent = portName || 'USB';
    elements.usbStatusPill.title = t('header.usb_connecting', { port: portName || 'USB' });
  } else {
    elements.usbStatusPill.classList.add('usb-led-searching');
    elements.usbStatusLabel.textContent = portName || 'USB';
    elements.usbStatusPill.title = t('header.usb_searching');
  }
}

async function refreshPortList() {
  if (state.isRefreshingPorts) return state.pnpPorts;
  state.isRefreshingPorts = true;
  try {
    await scanSystemComPorts();
    renderSerialPortOptions();
    syncUsbLedFromState();
  } catch (err) {
    console.error('Error fetching ports:', err);
  } finally {
    state.isRefreshingPorts = false;
  }
  return state.pnpPorts;
}

let connectTimeoutTimer = null;
const KNOWN_WEB_SERIAL_VIDS = new Set([0x2e3c, 0x1a86, 0x10c4, 0x0403, 0x0483, 0x067b]);

function hasWebSerial() {
  return typeof navigator !== 'undefined' && 'serial' in navigator;
}

function isIpsWebSerialPort(port) {
  if (!port || typeof port.getInfo !== 'function') return false;
  const info = port.getInfo() || {};
  return info.usbVendorId === 0x2e3c || KNOWN_WEB_SERIAL_VIDS.has(info.usbVendorId);
}

function resolveWebSerialLabel(port) {
  const info = (port && typeof port.getInfo === 'function') ? (port.getInfo() || {}) : {};
  const vidHex = info.usbVendorId ? info.usbVendorId.toString(16).padStart(4, '0') : '';
  if (vidHex && Array.isArray(state.pnpPorts)) {
    const match = state.pnpPorts.find(p => p.vid === vidHex);
    if (match && match.comPort) return match.comPort;
  }
  if (info.usbVendorId === 0x2e3c) return 'IPS3608 USB';
  return 'USB';
}

async function writeSerialBytes(bytes) {
  const payload = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes);
  if (state.webSerialWriter) {
    await state.webSerialWriter.write(payload);
    return;
  }
  if (ipsApi) {
    ipsApi.send(Array.from(payload));
  }
}

async function startWebSerialReadLoop(readable) {
  if (!readable) return;
  const reader = readable.getReader();
  state.webSerialReader = reader;
  try {
    while (state.connected || state.connecting) {
      const { value, done } = await reader.read();
      if (done) break;
      if (value && value.length > 0) {
        handleIncomingBytes(value);
      }
    }
  } catch (err) {
    if (state.connected) {
      console.warn('Web Serial read error:', err.message);
    }
  } finally {
    try {
      reader.releaseLock();
    } catch {}
    if (state.webSerialReader === reader) {
      state.webSerialReader = null;
    }
    if (state.connected) {
      await disconnectSerial(true);
    }
  }
}

async function openWebSerialPort(port) {
  await port.open({ baudRate: 115200 });
  try {
    await port.setSignals({ dataTerminalReady: true, requestToSend: false }).catch(() => {});
    state.webSerialPort = port;
    state.webSerialWriter = port.writable ? port.writable.getWriter() : null;
  } catch (err) {
    state.webSerialPort = null;
    state.webSerialWriter = null;
    await port.close().catch(() => {});
    throw err;
  }

  const label = resolveWebSerialLabel(port);
  state.readBuffer = new Uint8Array(0);
  startWebSerialReadLoop(port.readable);
  await onSerialConnected(label);
}

async function connectWebSerial(silent = false) {
  if (state.connecting || !hasWebSerial()) return;
  state.connecting = true;
  state.manualDisconnect = false;
  state.silentConnect = silent;
  const labelHint = state.preferredComPort !== 'AUTO' ? state.preferredComPort : 'USB';
  updateUsbLedUI('connecting', labelHint);

  try {
    const hasForeignFnirsi = (state.pnpPorts || []).some(p => p.isOpenDws || p.is2c23t);
    if (!hasForeignFnirsi && state.preferredComPort === 'AUTO' && typeof navigator.serial.getPorts === 'function') {
      const granted = await navigator.serial.getPorts();
      const sorted = [...granted].sort((a, b) => {
        const ai = (a.getInfo && a.getInfo().usbVendorId === 0x2e3c) ? 1 : 0;
        const bi = (b.getInfo && b.getInfo().usbVendorId === 0x2e3c) ? 1 : 0;
        return bi - ai;
      });
      const known = sorted.find(isIpsWebSerialPort) || sorted[0];
      if (known) {
        try {
          await openWebSerialPort(known);
          return;
        } catch (_err) {
          // Fall through to requestPort if previously granted handle failed to reopen
        }
      }
    }

    if (ipsApi && typeof ipsApi.setAutoSelect === 'function') {
      await ipsApi.setAutoSelect(true).catch(() => {});
    }
    const port = await navigator.serial.requestPort();
    await openWebSerialPort(port);
  } catch (err) {
    console.warn('Web Serial connect failed:', err && err.name, err && err.message);
    state.connecting = false;
    updateConnectionUI(false);
  refreshPortList();
    if (!silent && err && err.name !== 'NotFoundError') {
      alert(t('dialog.connect_error', { message: err.message }));
    }
  } finally {
    state.connecting = false;
  }
}

async function autoScanAndConnect() {
  if (state.connected || state.connecting || state.manualDisconnect) return;

  const pnpPorts = await refreshPortList();
  const preferred = state.preferredComPort || 'AUTO';

  if (preferred !== 'AUTO') {
    const hasPreferred = pnpPorts.some(p => (p.comPort || p.port) === preferred);
    if (!hasPreferred) {
      updateUsbLedUI('searching', preferred);
      return;
    }
    if (hasWebSerial()) {
      await connectWebSerial(true);
      return;
    }
    await connectSerial(true, preferred);
    return;
  }

  if (hasWebSerial()) {
    await connectWebSerial(true);
    return;
  }

  if (!ipsApi) return;
  try {
    const fnirsiOrUsb = pnpPorts.find(p => p.isFnirsi) || pnpPorts.find(p => !p.isOpenDws && !p.is2c23t && (p.isKnownUsb || p.isUsb));
    if (fnirsiOrUsb) {
      await connectSerial(true, fnirsiOrUsb.comPort);
    } else {
      updateUsbLedUI('searching', 'USB');
    }
  } catch (err) {
    console.debug('Auto-scan pass:', err.message);
  }
}

async function connectSerial(silent = false, explicitPort = null) {
  if (state.connected) {
    state.manualDisconnect = true;
    await disconnectSerial();
    return;
  }

  const targetPreferred = explicitPort || (state.preferredComPort !== 'AUTO' ? state.preferredComPort : null);

  if (hasWebSerial() && !explicitPort) {
    await connectWebSerial(silent);
    return;
  }

  if (state.connecting || !ipsApi) return;
  state.connecting = true;
  state.manualDisconnect = false;
  state.silentConnect = silent;

  if (connectTimeoutTimer) clearTimeout(connectTimeoutTimer);
  connectTimeoutTimer = setTimeout(() => {
    if (state.connecting && !state.connected) {
      console.warn('Serial connect timed out, resetting state');
      state.connecting = false;
      ipsApi.disconnect().catch(() => {});
      updateConnectionUI(false);
  refreshPortList();
    }
  }, 12000);

  try {
    let targetPort = targetPreferred;
    if (!targetPort) {
      const ports = state.pnpPorts.length > 0 ? state.pnpPorts : await scanSystemComPorts();
      const best = ports.find(p => p.isFnirsi) || ports.find(p => !p.isOpenDws && !p.is2c23t && (p.isKnownUsb || p.isUsb));
      targetPort = best ? best.comPort : null;
    }

    if (!targetPort) {
      if (connectTimeoutTimer) clearTimeout(connectTimeoutTimer);
      state.connecting = false;
      updateUsbLedUI('searching', 'USB');
      if (!silent) {
        alert(t('dialog.connect_error', { message: t('header.usb_searching') }));
      }
      return;
    }

    state.detectedPortName = targetPort;
    updateUsbLedUI('connecting', targetPort);
    state.readBuffer = new Uint8Array(0);
    await ipsApi.connect(targetPort);
  } catch (err) {
    if (connectTimeoutTimer) clearTimeout(connectTimeoutTimer);
    console.error('Serial connection failed:', err);
    if (!silent) {
      alert(t('dialog.connect_error', { message: err.message }));
    }
    state.connecting = false;
    updateConnectionUI(false);
  refreshPortList();
  }
}

async function onSerialConnected(portName) {
  if (connectTimeoutTimer) {
    clearTimeout(connectTimeoutTimer);
    connectTimeoutTimer = null;
  }
  state.connecting = false;
  state.connected = true;
  state.lastRxTime = Date.now();
  state.detectedPortName = portName;
  clearTxQueues();
  updateConnectionUI(true);
  refreshPortList();

  // Let USB-CDC settle, then pace handshake & metadata queries cleanly (80ms spacing)
  await new Promise(r => setTimeout(r, 150));
  if (!state.connected) return;

  sendFrame(IPS3608Protocol.connectPacket(), true);
  await new Promise(r => setTimeout(r, 80));
  if (!state.connected) return;
  sendFrame(IPS3608Protocol.initHandshake(), true);
  await new Promise(r => setTimeout(r, 80));
  if (!state.connected) return;
  sendFrame(IPS3608Protocol.queryModel(), true);
  await new Promise(r => setTimeout(r, 80));
  if (!state.connected) return;
  sendFrame(IPS3608Protocol.queryFirmware(), true);
  await new Promise(r => setTimeout(r, 80));
  if (!state.connected) return;
  sendFrame(IPS3608Protocol.querySerial(), true);
  await new Promise(r => setTimeout(r, 80));
  if (!state.connected) return;

  // Keep front-panel knob & buttons unlocked unless user explicitly locked them
  if (!state.keyLocked) {
    sendFrame(IPS3608Protocol.disconnectPacket(), true);
    await new Promise(r => setTimeout(r, 80));
    if (!state.connected) return;
  }

  startPolling();
}

function updateKeyLockUI() {
  if (!elements.btnKeyLock || !elements.btnKeyLockText) return;
  elements.btnKeyLock.classList.toggle('btn-tool-active', state.keyLocked);
  elements.btnKeyLockText.textContent = state.keyLocked
    ? t('header.keylock_locked')
    : t('header.keylock_unlocked');
}

function toggleKeyLock() {
  state.keyLocked = !state.keyLocked;
  localStorage.setItem('pcControlMode', state.keyLocked ? 'true' : 'false');
  updateKeyLockUI();

  if (state.keyLocked) {
    state.manualDisconnect = false;
    state.lastRxTime = Date.now();
    if (state.connected) {
      sendFrame(IPS3608Protocol.connectPacket(), true);
      sendFrame(IPS3608Protocol.initHandshake(), true);
      sendFrame(IPS3608Protocol.queryAll(), true);
    } else {
      autoScanAndConnect();
    }
  } else if (state.connected) {
    sendFrame(IPS3608Protocol.disconnectPacket(), true);
  }
}

async function disconnectSerial(skipUnlock = false) {
  stopAutomation('disconnect');
  if (connectTimeoutTimer) {
    clearTimeout(connectTimeoutTimer);
    connectTimeoutTimer = null;
  }
  if (pollTimer) {
    clearTimeout(pollTimer);
    pollTimer = null;
  }
  clearTxQueues();

  // Send official disconnect/unlock packet (CMD_2: F1 C1 00 01 00 01) directly before closing
  if (!skipUnlock && state.connected) {
    try {
      await writeSerialBytes(IPS3608Protocol.disconnectPacket());
      await new Promise(r => setTimeout(r, 60));
    } catch (e) {}
  }

  state.connected = false;
  state.connecting = false;
  state.hwPulser.supported = false;
  state.hwPulser.running = false;

  if (state.webSerialReader) {
    try { await state.webSerialReader.cancel(); } catch (e) {}
    state.webSerialReader = null;
  }
  if (state.webSerialWriter) {
    try { await state.webSerialWriter.close(); } catch (e) {}
    try { state.webSerialWriter.releaseLock(); } catch (e) {}
    state.webSerialWriter = null;
  }
  if (state.webSerialPort) {
    try { await state.webSerialPort.close(); } catch (e) {}
    state.webSerialPort = null;
  }

  if (ipsApi) {
    try {
      await ipsApi.disconnect();
    } catch (e) {}
  }

  updateConnectionUI(false);
  refreshPortList();
  state.protection = { code: 0, ovp: false, ocp: false, opp: false, otp: false, scp: false, lvp: false };
  state.deviceInfo = { model: 'IPS3608', firmware: '', serial: '' };
  state.usbCharger = null;
  updateTelemetryDisplays();
  updateUsbChargerUI();
  renderHwPresets();
  updateAutomationUI();
  if (elements.dispBuzzerVal) {
    elements.dispBuzzerVal.textContent = state.buzzer === 0 ? t('modal.buzzer_off') : String(state.buzzer);
  }
  if (elements.sweepFixedLabel && elements.sweepMode) {
    elements.sweepFixedLabel.textContent = elements.sweepMode.value === 'current'
      ? t('sweep.fixed_v')
      : t('sweep.fixed_a');
  }
}

const MAX_READ_BUFFER_BYTES = 4096;

function handleIncomingBytes(chunk) {
  const combined = new Uint8Array(state.readBuffer.length + chunk.length);
  combined.set(state.readBuffer);
  combined.set(chunk, state.readBuffer.length);
  state.readBuffer = combined;

  const { frames, remainingBuffer } = IPS3608Protocol.parseStream(state.readBuffer);
  // Guard against unbounded buffer growth on corrupted serial noise
  state.readBuffer = remainingBuffer.length > MAX_READ_BUFFER_BYTES
    ? remainingBuffer.slice(remainingBuffer.length - 256)
    : remainingBuffer;

  if (frames.length > 0) {
    state.lastRxTime = Date.now();
  }

  for (const frame of frames) {
    const data = IPS3608Protocol.decodeTelemetry(frame);
    applyTelemetry(data);
  }
}

// Serialized FIFO TX Queues (priority commands ahead of background polls, preserving exact order)
let priorityQueue = [];
let pollQueue = [];
let txDraining = false;

function clearTxQueues() {
  priorityQueue = [];
  pollQueue = [];
}

function sendFrame(frameBytes, priority = true) {
  if (!state.connected || (!state.webSerialWriter && !ipsApi)) return;
  if (!priority) {
    if (priorityQueue.length > 0 || pollQueue.length > 0) return;
    pollQueue.push(frameBytes);
  } else {
    priorityQueue.push(frameBytes);
  }
  drainTxQueue();
}

async function drainTxQueue() {
  if (txDraining) return;
  txDraining = true;
  try {
    while ((priorityQueue.length > 0 || pollQueue.length > 0) && state.connected && (state.webSerialWriter || ipsApi)) {
      const next = priorityQueue.length > 0 ? priorityQueue.shift() : pollQueue.shift();
      await writeSerialBytes(next);
      await new Promise(r => setTimeout(r, 45));
    }
  } finally {
    txDraining = false;
  }
}

function ensurePcControlMode() {
  if (state.connected && !state.keyLocked) {
    state.keyLocked = true;
    state.lastRxTime = Date.now();
    localStorage.setItem('pcControlMode', 'true');
    updateKeyLockUI();
    sendFrame(IPS3608Protocol.connectPacket(), true);
    sendFrame(IPS3608Protocol.initHandshake(), true);
  }
}

let pollTimer = null;
function startPolling() {
  if (pollTimer) clearTimeout(pollTimer);

  async function pollCycle() {
    if (!state.connected) return;

    // Watchdog: only enforce 4.5s RX timeout while in active PC-Control mode
    if (state.keyLocked && state.lastRxTime && (Date.now() - state.lastRxTime > 4500)) {
      console.warn('RX Watchdog timeout: no telemetry for 4.5s, disconnecting');
      await disconnectSerial();
      return;
    }

    if (state.keyLocked) {
      sendFrame(IPS3608Protocol.queryAll(), false);
      const isOpenFw = String(state.deviceInfo.firmware || '').includes('OpenFW');
      state.usbPollTick = (state.usbPollTick + 1) % 4;
      if (state.usbPollTick === 0 && (state.activeTab === 'usb' || isOpenFw)) {
        sendFrame(IPS3608Protocol.queryUsbStatus(), true);
      }
      if (isOpenFw && (state.hwPulser.running || state.activeTab === 'pulser' || state.usbPollTick === 2)) {
        sendFrame(IPS3608Protocol.queryPulserStatus(), true);
      }
    }

    if (state.connected) {
      pollTimer = setTimeout(pollCycle, 250);
    }
  }

  pollCycle();
}

// ==========================================================================
// Telemetry & UI Dispatcher
// ==========================================================================

function applyDynamicHardwareLimits() {
  const maxV = state.maxVoltage > 0.5 ? state.maxVoltage : 36.0;
  const maxA = state.maxCurrent > 0.1 ? state.maxCurrent : 8.2;
  if (elements.inputTargetVoltage) elements.inputTargetVoltage.max = maxV.toFixed(2);
  if (elements.sliderVoltage) elements.sliderVoltage.max = maxV.toFixed(2);
  if (elements.inputTargetCurrent) elements.inputTargetCurrent.max = maxA.toFixed(2);
  if (elements.sliderCurrent) elements.sliderCurrent.max = maxA.toFixed(2);

  const ml = state.maxLimits || {};
  if (elements.inputLimitOvp && ml.ovp > 0.5) elements.inputLimitOvp.max = ml.ovp.toFixed(2);
  if (elements.inputLimitOcp && ml.ocp > 0.1) elements.inputLimitOcp.max = ml.ocp.toFixed(2);
  if (elements.inputLimitOpp && ml.opp > 1.0) elements.inputLimitOpp.max = ml.opp.toFixed(1);
  if (elements.inputLimitOtp && ml.otp > 20.0) elements.inputLimitOtp.max = ml.otp.toFixed(1);
  if (elements.inputLimitLvp && ml.lvp > 0.5) elements.inputLimitLvp.max = ml.lvp.toFixed(2);
}

function renderHwPresets() {
  if (elements.btnSaveHwPresetMode) {
    elements.btnSaveHwPresetMode.classList.toggle('active', state.hwPresetSaveMode);
    elements.btnSaveHwPresetMode.textContent = state.hwPresetSaveMode
      ? t('control.hw_presets_saving')
      : t('control.hw_presets_save');
  }
  if (!elements.hwPresetsGrid) return;
  const buttons = elements.hwPresetsGrid.querySelectorAll('.hw-preset-btn');
  buttons.forEach((btn) => {
    const slot = parseInt(btn.getAttribute('data-slot'), 10);
    const preset = (state.hwPresets || []).find((p) => p.slot === slot);
    btn.classList.toggle('hw-preset-save-mode', state.hwPresetSaveMode);
    if (preset && Number.isFinite(preset.voltage) && Number.isFinite(preset.current)) {
      btn.textContent = `M${slot} ${preset.voltage.toFixed(1)}V/${preset.current.toFixed(1)}A`;
    } else {
      btn.textContent = `M${slot} --`;
    }
  });
}

function applyTelemetry(data) {
  if (data.outputOn !== undefined) updateOutputState(data.outputOn);
  if (data.inputVoltage !== undefined && Number.isFinite(data.inputVoltage)) {
    state.inputVoltage = data.inputVoltage;
  }
  if (data.voltage !== undefined) state.actualVoltage = data.voltage;
  if (data.current !== undefined) state.actualCurrent = data.current;
  if (data.power !== undefined) state.actualPower = data.power;
  if (!state.outputOn) {
    if (state.actualVoltage < 0.25) {
      state.actualVoltage = 0;
      state.actualPower = 0;
    }
    if (state.actualCurrent < 0.015) {
      state.actualCurrent = 0;
    }
  }
  if (data.temperature !== undefined) state.temperature = data.temperature;
  if (data.mode !== undefined) state.mode = data.mode;
  if (data.capacityAh !== undefined) state.capacityAh = data.capacityAh;
  if (data.energyWh !== undefined) state.energyWh = data.energyWh;
  if (data.meteringOn !== undefined) state.meteringOn = !!data.meteringOn;

  if (data.brightness !== undefined && data.brightness <= 20) {
    state.brightness = data.brightness;
    if (elements.sliderBrightness && document.activeElement !== elements.sliderBrightness) {
      elements.sliderBrightness.value = String(data.brightness);
      if (elements.dispBrightnessVal) elements.dispBrightnessVal.textContent = String(data.brightness);
    }
  }
  if (data.buzzer !== undefined && data.buzzer <= 6) {
    state.buzzer = data.buzzer;
    if (elements.sliderBuzzer && document.activeElement !== elements.sliderBuzzer) {
      elements.sliderBuzzer.value = String(data.buzzer);
      if (elements.dispBuzzerVal) {
        elements.dispBuzzerVal.textContent = data.buzzer === 0 ? t('modal.buzzer_off') : String(data.buzzer);
      }
    }
  }

  let limitsChanged = false;
  if (data.maxVoltage !== undefined && data.maxVoltage > 0.5 && data.maxVoltage <= 120) {
    state.maxVoltage = data.maxVoltage;
    limitsChanged = true;
  }
  if (data.maxCurrent !== undefined && data.maxCurrent > 0.1 && data.maxCurrent <= 50) {
    state.maxCurrent = data.maxCurrent;
    limitsChanged = true;
  }
  if (data.maxLimits) {
    const ml = data.maxLimits;
    if (ml.ovp > 0.5 && ml.ovp <= 120) state.maxLimits.ovp = ml.ovp;
    if (ml.ocp > 0.1 && ml.ocp <= 50) state.maxLimits.ocp = ml.ocp;
    if (ml.opp > 1.0 && ml.opp <= 2000) state.maxLimits.opp = ml.opp;
    if (ml.otp > 20.0 && ml.otp <= 150) state.maxLimits.otp = ml.otp;
    if (ml.lvp > 0.5 && ml.lvp <= 120) state.maxLimits.lvp = ml.lvp;
    limitsChanged = true;
  }
  if (limitsChanged) applyDynamicHardwareLimits();

  if (Array.isArray(data.presets)) {
    state.hwPresets = data.presets;
    renderHwPresets();
  }

  // Sync setpoints from device if user is not actively editing sliders
  if (!state.lastUserEditTime || (Date.now() - state.lastUserEditTime > 1500)) {
    if (data.targetVoltage !== undefined && data.targetVoltage >= 0 && data.targetVoltage <= state.maxVoltage) {
      state.targetVoltage = data.targetVoltage;
      if (document.activeElement !== elements.inputTargetVoltage) {
        elements.inputTargetVoltage.value = data.targetVoltage.toFixed(2);
      }
      elements.sliderVoltage.value = data.targetVoltage;
    }
    if (data.targetCurrent !== undefined && data.targetCurrent >= 0 && data.targetCurrent <= state.maxCurrent) {
      state.targetCurrent = data.targetCurrent;
      if (document.activeElement !== elements.inputTargetCurrent) {
        elements.inputTargetCurrent.value = data.targetCurrent.toFixed(2);
      }
      elements.sliderCurrent.value = data.targetCurrent;
    }
  }

  // Device Info
  if (data.model !== undefined && data.model.length > 0) state.deviceInfo.model = data.model;
  if (data.firmware !== undefined && data.firmware.length > 0) state.deviceInfo.firmware = data.firmware;
  if (data.serial !== undefined && data.serial.length > 0) state.deviceInfo.serial = data.serial;

  // Hardware Protection Limits
  let hasLimitsUpdate = false;
  if (data.ovpLimit !== undefined && data.ovpLimit > 0) { state.protectionLimits.ovp = data.ovpLimit; hasLimitsUpdate = true; }
  if (data.ocpLimit !== undefined && data.ocpLimit > 0) { state.protectionLimits.ocp = data.ocpLimit; hasLimitsUpdate = true; }
  if (data.oppLimit !== undefined && data.oppLimit > 0) { state.protectionLimits.opp = data.oppLimit; hasLimitsUpdate = true; }
  if (data.otpLimit !== undefined && data.otpLimit > 0) { state.protectionLimits.otp = data.otpLimit; hasLimitsUpdate = true; }
  if (data.lvpLimit !== undefined) { state.protectionLimits.lvp = data.lvpLimit; hasLimitsUpdate = true; }

  if (hasLimitsUpdate && state.awaitingLimitsRefresh) {
    state.awaitingLimitsRefresh = false;
    updateProtectionModalInputs();
  }

  if (data.protection !== undefined) {
    state.protection = data.protection;
    if (data.protection.code !== 0 && state.automation.active) {
      stopAutomation('protection');
    }
  }

  if (data.usbCharger) {
    state.usbCharger = data.usbCharger;
    updateUsbChargerUI();
  }
  if (data.firmware && data.firmware.includes('OpenFW') && !state.hwPulser.supported && state.connected) {
    sendFrame(IPS3608Protocol.queryPulserStatus(), true);
  }
  if (data.pulser) {
    const prevRunning = state.hwPulser.running;
    const prevPhaseOn = state.hwPulser.phaseOn;
    const prevCycle = state.hwPulser.currentCycle;
    state.hwPulser = { supported: true, ...data.pulser };
    if (data.pulser.running && state.automation.active === 'pulser') {
      if (state.automation.timer) {
        clearTimeout(state.automation.timer);
        state.automation.timer = null;
      }
      state.automation.active = null;
    }
    const pulseStarted = data.pulser.running && data.pulser.phaseOn && (
      !prevRunning || !prevPhaseOn || (data.pulser.currentCycle > 0 && data.pulser.currentCycle !== prevCycle)
    );
    if (pulseStarted) {
      const beepOn = elements.pulserBeep ? elements.pulserBeep.checked : data.pulser.beep;
      if (beepOn) playPulserBeep();
    }
  }

  updateTelemetryDisplays();
  renderHwPresets();
  updateAutomationUI();
  if (elements.dispBuzzerVal) {
    elements.dispBuzzerVal.textContent = state.buzzer === 0 ? t('modal.buzzer_off') : String(state.buzzer);
  }
  if (elements.sweepFixedLabel && elements.sweepMode) {
    elements.sweepFixedLabel.textContent = elements.sweepMode.value === 'current'
      ? t('sweep.fixed_v')
      : t('sweep.fixed_a');
  }
  recordHistoryPoint();
}

function updateTelemetryDisplays() {
  elements.dispActualVoltage.textContent = state.actualVoltage.toFixed(2).padStart(5, '0');
  elements.dispActualCurrent.textContent = state.actualCurrent.toFixed(2);
  elements.dispActualPower.textContent = state.actualPower.toFixed(2);

  // Meter bars
  const vMax = state.maxVoltage > 0.5 ? state.maxVoltage : 36.0;
  const aMax = state.maxCurrent > 0.1 ? state.maxCurrent : 8.2;
  elements.barVoltage.style.width = Math.min(100, (state.actualVoltage / vMax) * 100) + '%';
  elements.barCurrent.style.width = Math.min(100, (state.actualCurrent / aMax) * 100) + '%';
  elements.barPower.style.width = Math.min(100, (state.actualPower / state.maxPower) * 100) + '%';

  // Badges
  if (elements.vinBadge) {
    elements.vinBadge.textContent = state.inputVoltage > 0.1
      ? `IN ${state.inputVoltage.toFixed(1)} V`
      : 'IN --.- V';
  }
  elements.modeBadge.textContent = `${state.mode} ${t('telemetry.mode_suffix')}`;
  elements.modeBadge.className = 'badge ' + (state.mode === 'CC' ? 'badge-cc' : 'badge-cv');
  if (elements.tempBadge) {
    elements.tempBadge.textContent = `${state.temperature.toFixed(1)} °C`;
    if (elements.tempBadge.parentElement && elements.tempBadge.parentElement.classList.contains('badge-temp')) {
      elements.tempBadge.parentElement.classList.toggle('badge-temp-hot', state.temperature >= 55);
    }
  }
  if (elements.meteringBadge) {
    elements.meteringBadge.textContent = state.meteringOn ? t('acc.metering_on') : t('acc.metering_off');
    elements.meteringBadge.classList.toggle('badge-metering-on', state.meteringOn);
  }

  elements.dispCapacityAh.textContent = state.capacityAh.toFixed(3) + ' Ah';
  elements.dispEnergyWh.textContent = state.energyWh.toFixed(3) + ' Wh';

  if (state.startTime) {
    const elapsedSec = Math.floor((Date.now() - state.startTime) / 1000);
    const h = String(Math.floor(elapsedSec / 3600)).padStart(2, '0');
    const m = String(Math.floor((elapsedSec % 3600) / 60)).padStart(2, '0');
    const s = String(elapsedSec % 60).padStart(2, '0');
    elements.dispUptime.textContent = `${h}:${m}:${s}`;
  } else {
    elements.dispUptime.textContent = '00:00:00';
  }

  // Device Info Chip
  if (elements.chipModelText && state.deviceInfo.model) {
    elements.chipModelText.textContent = state.deviceInfo.model;
  }
  if (elements.chipFwText) {
    elements.chipFwText.textContent = state.deviceInfo.firmware ? (`FW: ${state.deviceInfo.firmware}`) : t('header.fw_unknown');
  }
  if (elements.chipSnText) {
    elements.chipSnText.textContent = state.deviceInfo.serial ? (`SN: ${state.deviceInfo.serial}`) : t('header.sn_unknown');
  }

  // Protection Pills (OVP, OCP, OPP, OTP, LVP / SCP)
  const prot = state.protection || {};
  if (elements.flagOvp) elements.flagOvp.classList.toggle('flag-alert', !!prot.ovp);
  if (elements.flagOcp) elements.flagOcp.classList.toggle('flag-alert', !!prot.ocp);
  if (elements.flagOpp) elements.flagOpp.classList.toggle('flag-alert', !!prot.opp);
  if (elements.flagOtp) elements.flagOtp.classList.toggle('flag-alert', !!prot.otp);
  if (elements.flagScp) elements.flagScp.classList.toggle('flag-alert', !!(prot.scp || prot.lvp));
}

function updateConnectionUI(connected) {
  state.connected = connected;
  if (connected) {
    updateUsbLedUI('connected', state.detectedPortName);
  } else {
    updateUsbLedUI('searching', 'USB');
  }
}

function updateOutputState(on) {
  state.outputOn = on;
  if (on) {
    if (!state.startTime) state.startTime = Date.now();
    elements.outputPill.className = 'output-status-pill status-on';
    elements.outputPillText.textContent = t('header.output_on');
    elements.btnMasterPower.className = 'master-power-btn btn-power-on';
    elements.btnMasterPowerLabel.textContent = t('control.power_on');
  } else {
    if (state.actualVoltage < 0.25) {
      state.actualVoltage = 0;
      state.actualPower = 0;
    }
    if (state.actualCurrent < 0.015) {
      state.actualCurrent = 0;
    }
    state.startTime = null;
    elements.outputPill.className = 'output-status-pill status-off';
    elements.outputPillText.textContent = t('header.output_off');
    elements.btnMasterPower.className = 'master-power-btn btn-power-off';
    elements.btnMasterPowerLabel.textContent = t('control.power_off');
  }
}

// ==========================================================================
// Setpoint Controls
// ==========================================================================

let voltageTxTimer = null;
let currentTxTimer = null;

function setTargetVoltage(v, immediate = true) {
  const maxV = state.maxVoltage > 0.5 ? state.maxVoltage : 36.0;
  const val = Math.max(0, Math.min(maxV, parseFloat(v) || 0));
  state.targetVoltage = val;
  state.lastUserEditTime = Date.now();
  elements.inputTargetVoltage.value = val.toFixed(2);
  elements.sliderVoltage.value = val;

  if (!state.connected) return;
  if (immediate) {
    if (voltageTxTimer) { clearTimeout(voltageTxTimer); voltageTxTimer = null; }
    ensurePcControlMode();
    sendFrame(IPS3608Protocol.setVoltage(val), true);
  } else if (!voltageTxTimer) {
    voltageTxTimer = setTimeout(() => {
      voltageTxTimer = null;
      if (state.connected) {
        ensurePcControlMode();
        sendFrame(IPS3608Protocol.setVoltage(state.targetVoltage), true);
      }
    }, 80);
  }
}

function setTargetCurrent(a, immediate = true) {
  const maxA = state.maxCurrent > 0.1 ? state.maxCurrent : 8.2;
  const val = Math.max(0, Math.min(maxA, parseFloat(a) || 0));
  state.targetCurrent = val;
  state.lastUserEditTime = Date.now();
  elements.inputTargetCurrent.value = val.toFixed(2);
  elements.sliderCurrent.value = val;

  if (!state.connected) return;
  if (immediate) {
    if (currentTxTimer) { clearTimeout(currentTxTimer); currentTxTimer = null; }
    ensurePcControlMode();
    sendFrame(IPS3608Protocol.setCurrent(val), true);
  } else if (!currentTxTimer) {
    currentTxTimer = setTimeout(() => {
      currentTxTimer = null;
      if (state.connected) {
        ensurePcControlMode();
        sendFrame(IPS3608Protocol.setCurrent(state.targetCurrent), true);
      }
    }, 80);
  }
}

function toggleMasterOutput() {
  const newState = !state.outputOn;
  updateOutputState(newState);

  if (newState) {
    state.protection = { code: 0, ovp: false, ocp: false, opp: false, otp: false, scp: false, lvp: false };
    updateTelemetryDisplays();
  renderHwPresets();
  updateAutomationUI();
  if (elements.dispBuzzerVal) {
    elements.dispBuzzerVal.textContent = state.buzzer === 0 ? t('modal.buzzer_off') : String(state.buzzer);
  }
  if (elements.sweepFixedLabel && elements.sweepMode) {
    elements.sweepFixedLabel.textContent = elements.sweepMode.value === 'current'
      ? t('sweep.fixed_v')
      : t('sweep.fixed_a');
  }
  }

  if (state.connected) {
    ensurePcControlMode();
    sendFrame(IPS3608Protocol.setOutput(newState), true);
  }
}

// ==========================================================================
// Advanced Hardware Commands (Capacity Reset, Bootloader & Safety Limits)
// ==========================================================================

async function resetCapacityCounter() {
  state.capacityAh = 0.00;
  state.energyWh = 0.00;
  updateTelemetryDisplays();
  renderHwPresets();
  updateAutomationUI();
  if (elements.dispBuzzerVal) {
    elements.dispBuzzerVal.textContent = state.buzzer === 0 ? t('modal.buzzer_off') : String(state.buzzer);
  }
  if (elements.sweepFixedLabel && elements.sweepMode) {
    elements.sweepFixedLabel.textContent = elements.sweepMode.value === 'current'
      ? t('sweep.fixed_v')
      : t('sweep.fixed_a');
  }

  if (state.connected) {
    ensurePcControlMode();
    sendFrame(IPS3608Protocol.resetCapacity(), true);
    setTimeout(() => {
      if (state.connected) sendFrame(IPS3608Protocol.startCapacity(), true);
    }, 150);
  }
}

async function triggerBootloader() {
  const confirmed = confirm(t('dialog.bootloader_confirm'));
  if (!confirmed) return;

  if (state.connected) {
    ensurePcControlMode();
    sendFrame(IPS3608Protocol.enterBootloader(), true);
    setTimeout(() => {
      disconnectSerial(true);
    }, 300);
  }
}

function updateProtectionModalInputs() {
  if (elements.inputLimitOvp) elements.inputLimitOvp.value = state.protectionLimits.ovp.toFixed(2);
  if (elements.inputLimitOcp) elements.inputLimitOcp.value = state.protectionLimits.ocp.toFixed(2);
  if (elements.inputLimitOpp) elements.inputLimitOpp.value = state.protectionLimits.opp.toFixed(1);
  if (elements.inputLimitOtp) elements.inputLimitOtp.value = state.protectionLimits.otp.toFixed(1);
  if (elements.inputLimitLvp) elements.inputLimitLvp.value = state.protectionLimits.lvp.toFixed(2);
}

function openProtectionModal() {
  updateProtectionModalInputs();
  if (elements.protectionSaveFeedback) {
    elements.protectionSaveFeedback.className = 'save-feedback hidden';
    elements.protectionSaveFeedback.textContent = '';
  }
  elements.modalProtectionSettings.classList.remove('hidden');

  if (state.connected) {
    state.awaitingLimitsRefresh = true;
    sendFrame(IPS3608Protocol.queryAll(), true);
  }
}

function closeProtectionModal() {
  elements.modalProtectionSettings.classList.add('hidden');
}

async function refreshProtectionLimits() {
  if (state.connected) {
    state.awaitingLimitsRefresh = true;
    sendFrame(IPS3608Protocol.queryAll(), true);
  }
  updateProtectionModalInputs();
  if (elements.protectionSaveFeedback) {
    elements.protectionSaveFeedback.className = 'save-feedback success';
    elements.protectionSaveFeedback.textContent = t('modal.refreshed_msg');
    setTimeout(() => {
      if (elements.protectionSaveFeedback) elements.protectionSaveFeedback.className = 'save-feedback hidden';
    }, 2500);
  }
}

async function saveProtectionLimits() {
  const ml = state.maxLimits || {};
  const maxOvp = ml.ovp > 0.5 ? ml.ovp : 38.0;
  const maxOcp = ml.ocp > 0.1 ? ml.ocp : 8.5;
  const maxOpp = ml.opp > 1.0 ? ml.opp : 320.0;
  const maxOtp = ml.otp > 20.0 ? ml.otp : 95.0;
  const maxLvp = ml.lvp > 0.5 ? ml.lvp : 36.0;

  const ovp = Math.max(0, Math.min(maxOvp, parseFloat(elements.inputLimitOvp.value) || 38.0));
  const ocp = Math.max(0, Math.min(maxOcp, parseFloat(elements.inputLimitOcp.value) || 8.2));
  const opp = Math.max(0, Math.min(maxOpp, parseFloat(elements.inputLimitOpp.value) || 300.0));
  const otp = Math.max(30.0, Math.min(maxOtp, parseFloat(elements.inputLimitOtp.value) || 80.0));
  const lvp = Math.max(0, Math.min(maxLvp, parseFloat(elements.inputLimitLvp.value) || 0.0));

  state.protectionLimits = { ovp, ocp, opp, otp, lvp };

  if (state.connected) {
    ensurePcControlMode();
    sendFrame(IPS3608Protocol.setOvpLimit(ovp), true);
    sendFrame(IPS3608Protocol.setOcpLimit(ocp), true);
    sendFrame(IPS3608Protocol.setOppLimit(opp), true);
    sendFrame(IPS3608Protocol.setOtpLimit(otp), true);
    sendFrame(IPS3608Protocol.setLvpLimit(lvp), true);
  }

  if (elements.protectionSaveFeedback) {
    elements.protectionSaveFeedback.className = 'save-feedback success';
    elements.protectionSaveFeedback.textContent = t('modal.saved_msg');
    setTimeout(() => {
      if (elements.protectionSaveFeedback) elements.protectionSaveFeedback.className = 'save-feedback hidden';
    }, 3000);
  }
}

// ==========================================================================
// Canvas Oscilloscope Waveform Renderer (Throttled / Demand-Driven)
// ==========================================================================

let scopeNeedsRedraw = true;
let lastScopeDrawTime = 0;

function recordHistoryPoint() {
  const now = Date.now();
  state.history.push({
    time: now,
    v: state.actualVoltage,
    a: state.actualCurrent
  });

  const cutoff = now - (state.timebaseSeconds * 1000);
  while (state.history.length > 0 && state.history[0].time < cutoff) {
    state.history.shift();
  }
  scopeNeedsRedraw = true;

  if (state.logging) {
    state.logData.push({
      timestamp: new Date().toISOString(),
      voltage: state.actualVoltage.toFixed(3),
      current: state.actualCurrent.toFixed(4),
      power: state.actualPower.toFixed(2),
      mode: state.mode
    });
    elements.logCounter.textContent = t('scope.log_count', { count: state.logData.length });
  }
}

function drawScope(ts = 0) {
  const canvas = elements.scopeCanvas;
  if (!canvas) return;

  if (typeof document !== 'undefined' && document.hidden) {
    requestAnimationFrame(drawScope);
    return;
  }

  const shouldRedraw = scopeNeedsRedraw || (state.connected && state.history.length >= 2 && (ts - lastScopeDrawTime >= 50));
  if (!shouldRedraw) {
    requestAnimationFrame(drawScope);
    return;
  }

  scopeNeedsRedraw = false;
  lastScopeDrawTime = ts;

  const ctx = canvas.getContext('2d');
  const dpr = Math.min(2, (typeof window !== 'undefined' && window.devicePixelRatio) || 1);
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  const w = canvas.width / dpr;
  const h = canvas.height / dpr;
  const padTop = 22;
  const padBot = 14;
  const plotH = Math.max(10, h - padTop - padBot);

  // Obsidian scope background
  ctx.fillStyle = '#07090d';
  ctx.fillRect(0, 0, w, h);

  // Subtle graticule grid with brighter center crosshair
  const gridCols = 8;
  const gridRows = 5;
  for (let c = 1; c < gridCols; c++) {
    const x = Math.round((w / gridCols) * c) + 0.5;
    ctx.strokeStyle = c === gridCols / 2 ? 'rgba(148, 163, 184, 0.14)' : 'rgba(148, 163, 184, 0.07)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(x, 0);
    ctx.lineTo(x, h);
    ctx.stroke();
  }
  for (let r = 1; r < gridRows; r++) {
    const y = Math.round(padTop + (plotH / (gridRows - 1)) * (r - 1)) + 0.5;
    ctx.strokeStyle = r === 3 ? 'rgba(148, 163, 184, 0.14)' : 'rgba(148, 163, 184, 0.07)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(0, y);
    ctx.lineTo(w, y);
    ctx.stroke();
  }

  const now = Date.now();
  const windowMs = (state.timebaseSeconds * 1000) / Math.max(1, state.scopeZoom);
  const startTime = now - windowMs;
  const peakV = state.history.reduce((m, pt) => (pt.time >= startTime ? Math.max(m, pt.v) : m), state.targetVoltage);
  const peakA = state.history.reduce((m, pt) => (pt.time >= startTime ? Math.max(m, pt.a) : m), state.targetCurrent);
  const maxV = Math.max(5, Math.ceil(peakV * 1.15));
  const maxA = Math.max(1, Math.ceil(peakA * 1.15 * 10) / 10);

  // Axis scale labels inside scope margins
  ctx.font = '600 11px "Bahnschrift", "Cascadia Mono", "Consolas", monospace';
  ctx.fillStyle = '#00d8ff';
  ctx.textAlign = 'left';
  ctx.fillText(`${maxV.toFixed(0)} V`, 8, 14);
  ctx.fillStyle = '#2be38a';
  ctx.textAlign = 'right';
  ctx.fillText(`${maxA.toFixed(1)} A`, w - 8, 14);
  ctx.fillStyle = '#5a6578';
  ctx.textAlign = 'left';
  ctx.fillText('0', 8, h - 4);
  ctx.textAlign = 'left';

  if (state.history.length < 2) {
    requestAnimationFrame(drawScope);
    return;
  }

  const ptsV = [];
  const ptsA = [];
  for (const pt of state.history) {
    if (pt.time < startTime) continue;
    const x = ((pt.time - startTime) / windowMs) * w;
    const yv = padTop + plotH - (Math.min(maxV, Math.max(0, pt.v)) / maxV) * plotH;
    const ya = padTop + plotH - (Math.min(maxA, Math.max(0, pt.a)) / maxA) * plotH;
    ptsV.push({ x, y: yv });
    ptsA.push({ x, y: ya });
  }

  const baseY = padTop + plotH;

  // Translucent area fill + crisp Voltage trace (Cyan)
  if (ptsV.length >= 2) {
    const gradV = ctx.createLinearGradient(0, padTop, 0, baseY);
    gradV.addColorStop(0, 'rgba(0, 216, 255, 0.16)');
    gradV.addColorStop(1, 'rgba(0, 216, 255, 0)');
    ctx.beginPath();
    ctx.moveTo(ptsV[0].x, baseY);
    for (const p of ptsV) ctx.lineTo(p.x, p.y);
    ctx.lineTo(ptsV[ptsV.length - 1].x, baseY);
    ctx.closePath();
    ctx.fillStyle = gradV;
    ctx.fill();

    ctx.strokeStyle = '#00d8ff';
    ctx.lineWidth = 2;
    ctx.lineJoin = 'round';
    ctx.shadowColor = 'rgba(0, 216, 255, 0.45)';
    ctx.shadowBlur = 4;
    ctx.beginPath();
    ptsV.forEach((p, idx) => (idx === 0 ? ctx.moveTo(p.x, p.y) : ctx.lineTo(p.x, p.y)));
    ctx.stroke();
    ctx.shadowBlur = 0;
  }

  // Translucent area fill + crisp Current trace (Emerald Green)
  if (ptsA.length >= 2) {
    const gradA = ctx.createLinearGradient(0, padTop, 0, baseY);
    gradA.addColorStop(0, 'rgba(43, 227, 138, 0.12)');
    gradA.addColorStop(1, 'rgba(43, 227, 138, 0)');
    ctx.beginPath();
    ctx.moveTo(ptsA[0].x, baseY);
    for (const p of ptsA) ctx.lineTo(p.x, p.y);
    ctx.lineTo(ptsA[ptsA.length - 1].x, baseY);
    ctx.closePath();
    ctx.fillStyle = gradA;
    ctx.fill();

    ctx.strokeStyle = '#2be38a';
    ctx.lineWidth = 2;
    ctx.lineJoin = 'round';
    ctx.shadowColor = 'rgba(43, 227, 138, 0.4)';
    ctx.shadowBlur = 4;
    ctx.beginPath();
    ptsA.forEach((p, idx) => (idx === 0 ? ctx.moveTo(p.x, p.y) : ctx.lineTo(p.x, p.y)));
    ctx.stroke();
    ctx.shadowBlur = 0;
  }

  // Zoom badge
  if (state.scopeZoom > 1.05) {
    const zw = 52;
    const zx = w - zw - 60;
    ctx.fillStyle = 'rgba(16, 19, 25, 0.9)';
    ctx.strokeStyle = '#2e3748';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.roundRect(zx, 4, zw, 18, 4);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = '#00d8ff';
    ctx.font = '600 11px "Bahnschrift", "Cascadia Mono", "Consolas", monospace';
    ctx.textAlign = 'center';
    ctx.fillText(`${state.scopeZoom.toFixed(1)}×`, zx + zw / 2, 17);
    ctx.textAlign = 'left';
  }

  // Interactive Hover Crosshair, trace dots & rounded readout pill
  if (state.scopeHoverX !== null && state.scopeHoverX >= 0 && state.scopeHoverX <= w) {
    const hoverTime = startTime + (state.scopeHoverX / w) * windowMs;
    let nearest = null;
    let minDiff = Infinity;
    for (const pt of state.history) {
      if (pt.time < startTime) continue;
      const diff = Math.abs(pt.time - hoverTime);
      if (diff < minDiff) { minDiff = diff; nearest = pt; }
    }
    if (nearest) {
      const px = ((nearest.time - startTime) / windowMs) * w;
      const pyV = padTop + plotH - (Math.min(maxV, Math.max(0, nearest.v)) / maxV) * plotH;
      const pyA = padTop + plotH - (Math.min(maxA, Math.max(0, nearest.a)) / maxA) * plotH;

      ctx.strokeStyle = 'rgba(203, 213, 225, 0.35)';
      ctx.lineWidth = 1;
      ctx.setLineDash([4, 4]);
      ctx.beginPath();
      ctx.moveTo(px, padTop);
      ctx.lineTo(px, baseY);
      ctx.stroke();
      ctx.setLineDash([]);

      // Markers on hovered curves
      ctx.fillStyle = '#00d8ff';
      ctx.beginPath();
      ctx.arc(px, pyV, 3.5, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = '#07090d';
      ctx.lineWidth = 1.5;
      ctx.stroke();

      ctx.fillStyle = '#2be38a';
      ctx.beginPath();
      ctx.arc(px, pyA, 3.5, 0, Math.PI * 2);
      ctx.fill();
      ctx.strokeStyle = '#07090d';
      ctx.lineWidth = 1.5;
      ctx.stroke();

      const label = `${nearest.v.toFixed(2)} V  |  ${nearest.a.toFixed(3)} A  |  ${(nearest.v * nearest.a).toFixed(2)} W`;
      ctx.font = '600 11px "Bahnschrift", "Cascadia Mono", "Consolas", monospace';
      const boxW = Math.ceil(ctx.measureText(label).width) + 18;
      const boxX = Math.min(w - boxW - 8, Math.max(8, px + 10));
      ctx.fillStyle = 'rgba(16, 19, 25, 0.94)';
      ctx.strokeStyle = '#323b4c';
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.roundRect(boxX, 22, boxW, 22, 5);
      ctx.fill();
      ctx.stroke();
      ctx.fillStyle = '#f1f5f9';
      ctx.fillText(label, boxX + 9, 36);
    }
  }

  requestAnimationFrame(drawScope);
}

function resizeCanvas() {
  const container = elements.scopeCanvas.parentElement;
  if (container) {
    const dpr = Math.min(2, (typeof window !== 'undefined' && window.devicePixelRatio) || 1);
    elements.scopeCanvas.width = Math.max(1, Math.round(container.clientWidth * dpr));
    elements.scopeCanvas.height = Math.max(1, Math.round(container.clientHeight * dpr));
    scopeNeedsRedraw = true;
  }
}

// ==========================================================================
// i18n Refresh & Event Listeners
// ==========================================================================

function updateUpdaterUI() {
  if (!elements.btnCheckUpdate || !elements.btnCheckUpdateText) return;
  if (state.updating) return;
  if (state.updateInfo && state.updateInfo.available) {
    elements.btnCheckUpdate.classList.add('btn-update-available');
    elements.btnCheckUpdateText.textContent = t('updater.available', { version: state.updateInfo.latestVersion });
  } else {
    elements.btnCheckUpdate.classList.remove('btn-update-available');
    elements.btnCheckUpdateText.textContent = t('updater.check');
  }
}

async function handleUpdateButtonClick() {
  if (!ipsApi || state.updating) return;

  if (state.updateInfo && state.updateInfo.available && state.updateInfo.asset) {
    const ok = confirm(t('updater.confirm', { version: state.updateInfo.latestVersion }));
    if (!ok) return;
    state.updating = true;
    elements.btnCheckUpdateText.textContent = t('updater.downloading', { pct: 0 });
    try {
      await ipsApi.installUpdate();
    } catch (err) {
      state.updating = false;
      updateUpdaterUI();
      alert(t('updater.error', { message: err.message }));
    }
    return;
  }

  elements.btnCheckUpdateText.textContent = t('updater.checking');
  try {
    const info = await ipsApi.checkForUpdates();
    if (info && info.error) {
      alert(t('updater.error', { message: info.error }));
      updateUpdaterUI();
      return;
    }
    state.updateInfo = info;
    if (info && info.available) {
      updateUpdaterUI();
      handleUpdateButtonClick();
    } else {
      elements.btnCheckUpdateText.textContent = t('updater.up_to_date', { version: info ? info.currentVersion : '' });
      setTimeout(updateUpdaterUI, 3000);
    }
  } catch (err) {
    alert(t('updater.error', { message: err.message }));
    updateUpdaterUI();
  }
}

function refreshDynamicTexts() {
  updateConnectionUI(state.connected);
  renderSerialPortOptions();
  syncUsbLedFromState();
  updateKeyLockUI();
  updateUpdaterUI();
  updateOutputState(state.outputOn);
  updateTelemetryDisplays();
  updateUsbChargerUI();
  renderHwPresets();
  updateAutomationUI();
  if (elements.dispBuzzerVal) {
    elements.dispBuzzerVal.textContent = state.buzzer === 0 ? t('modal.buzzer_off') : String(state.buzzer);
  }
  if (elements.sweepFixedLabel && elements.sweepMode) {
    elements.sweepFixedLabel.textContent = elements.sweepMode.value === 'current'
      ? t('sweep.fixed_v')
      : t('sweep.fixed_a');
  }
  elements.btnRecordText.textContent = state.logging ? t('scope.rec_stop') : t('scope.rec_start');
  elements.logCounter.textContent = state.logData.length > 0
    ? t('scope.log_count', { count: state.logData.length })
    : t('scope.log_count_init');
}

function initLanguage() {
  document.documentElement.lang = translator.lang;
  if (elements.selLanguage) {
    elements.selLanguage.value = translator.lang;
    elements.selLanguage.addEventListener('change', (e) => {
      const lang = e.target.value;
      translator.setLang(lang);
      localStorage.setItem('language', translator.lang);
      document.documentElement.lang = translator.lang;
      I18nCore.applyTranslations(document, t);
      refreshDynamicTexts();
    });
  }
  I18nCore.applyTranslations(document, t);
}

function initEvents() {
  initLanguage();
  refreshDynamicTexts();

  window.addEventListener('resize', () => {
    resizeCanvas();
  });
  resizeCanvas();
  requestAnimationFrame(drawScope);

  // USB Status LED & COM Port Dropdown
  if (elements.selSerialPort) {
    if (ipsApi && typeof ipsApi.setSerialPort === 'function') {
      ipsApi.setSerialPort(state.preferredComPort).catch(() => {});
    }
    renderSerialPortOptions();
    elements.selSerialPort.addEventListener('focus', () => refreshPortList());
    elements.selSerialPort.addEventListener('mousedown', () => refreshPortList());
    elements.selSerialPort.addEventListener('change', async () => {
      const val = elements.selSerialPort.value || 'AUTO';
      state.preferredComPort = val;
      localStorage.setItem('preferredComPort', val);
      if (ipsApi && typeof ipsApi.setSerialPort === 'function') {
        await ipsApi.setSerialPort(val).catch(() => {});
      }
      state.manualDisconnect = false;
      if (state.connected || state.connecting) {
        await disconnectSerial(true);
      }
      await autoScanAndConnect();
    });
  }

  if (elements.usbStatusPill) {
    elements.usbStatusPill.addEventListener('click', () => {
      refreshPortList();
      if (!state.connected) {
        state.manualDisconnect = false;
        autoScanAndConnect();
      }
    });
  }

  // Native Serial & Updater Preload Bridge Listeners
  if (elements.btnCheckUpdate) {
    elements.btnCheckUpdate.addEventListener('click', handleUpdateButtonClick);
  }

  if (ipsApi) {
    ipsApi.onUpdaterAvailable((info) => {
      state.updateInfo = info;
      updateUpdaterUI();
    });

    ipsApi.onUpdaterProgress((pct) => {
      if (elements.btnCheckUpdateText) {
        elements.btnCheckUpdateText.textContent = t('updater.downloading', { pct });
      }
    });

    ipsApi.onSerialRx((bytes) => {
      handleIncomingBytes(new Uint8Array(bytes));
    });

    ipsApi.onSerialStatus((status) => {
      if (status.connected) {
        onSerialConnected(status.port);
      } else {
        state.connecting = false;
        const wasConnected = state.connected;
        state.connected = false;
        if (pollTimer) {
          clearTimeout(pollTimer);
          pollTimer = null;
        }
        updateConnectionUI(false);
  refreshPortList();
        if (status.error && !state.silentConnect) {
          alert(t('dialog.connect_error', { message: status.error }));
        }
        if (wasConnected) {
          state.protection = { code: 0, ovp: false, ocp: false, opp: false, otp: false, scp: false, lvp: false };
          state.deviceInfo = { model: 'IPS3608', firmware: '', serial: '' };
          updateTelemetryDisplays();
  renderHwPresets();
  updateAutomationUI();
  if (elements.dispBuzzerVal) {
    elements.dispBuzzerVal.textContent = state.buzzer === 0 ? t('modal.buzzer_off') : String(state.buzzer);
  }
  if (elements.sweepFixedLabel && elements.sweepMode) {
    elements.sweepFixedLabel.textContent = elements.sweepMode.value === 'current'
      ? t('sweep.fixed_v')
      : t('sweep.fixed_a');
  }
          refreshPortList();
        }
      }
    });
  }

  // Master Power
  elements.btnMasterPower.addEventListener('click', toggleMasterOutput);

  // Setpoint Sliders (throttled on drag, immediate on release/input)
  elements.sliderVoltage.addEventListener('input', (e) => setTargetVoltage(e.target.value, false));
  elements.sliderVoltage.addEventListener('change', (e) => setTargetVoltage(e.target.value, true));
  elements.inputTargetVoltage.addEventListener('change', (e) => setTargetVoltage(e.target.value, true));
  elements.sliderCurrent.addEventListener('input', (e) => setTargetCurrent(e.target.value, false));
  elements.sliderCurrent.addEventListener('change', (e) => setTargetCurrent(e.target.value, true));
  elements.inputTargetCurrent.addEventListener('change', (e) => setTargetCurrent(e.target.value, true));

  // Stepper Buttons
  document.querySelectorAll('.step-btn').forEach(btn => {
    btn.addEventListener('click', () => {
      const type = btn.getAttribute('data-type');
      const step = parseFloat(btn.getAttribute('data-step'));
      if (type === 'v') setTargetVoltage(state.targetVoltage + step);
      if (type === 'a') setTargetCurrent(state.targetCurrent + step);
    });
  });

  // Presets
  document.querySelectorAll('.preset-btn').forEach(btn => {
    btn.addEventListener('click', () => {
      const v = parseFloat(btn.getAttribute('data-v'));
      const a = parseFloat(btn.getAttribute('data-a'));
      setTargetVoltage(v);
      setTargetCurrent(a);
    });
  });

  // Hardware EEPROM Presets M1..M6
  if (elements.btnSaveHwPresetMode) {
    elements.btnSaveHwPresetMode.addEventListener('click', () => {
      state.hwPresetSaveMode = !state.hwPresetSaveMode;
      renderHwPresets();
    });
  }
  if (elements.hwPresetsGrid) {
    elements.hwPresetsGrid.addEventListener('click', (e) => {
      const btn = e.target.closest('.hw-preset-btn');
      if (!btn) return;
      const slot = parseInt(btn.getAttribute('data-slot'), 10);
      if (!slot) return;
      if (state.hwPresetSaveMode) {
        if (state.connected) {
          ensurePcControlMode();
          const { vFrame, aFrame } = IPS3608Protocol.setDevicePreset(slot, state.targetVoltage, state.targetCurrent);
          sendFrame(vFrame, true);
          sendFrame(aFrame, true);
          setTimeout(() => {
            if (state.connected) sendFrame(IPS3608Protocol.queryAll(), true);
          }, 180);
        }
        state.hwPresetSaveMode = false;
        renderHwPresets();
        btn.classList.add('hw-preset-saved');
        btn.textContent = t('control.hw_preset_saved', { slot });
        setTimeout(() => {
          btn.classList.remove('hw-preset-saved');
          renderHwPresets();
        }, 1200);
      } else {
        const preset = (state.hwPresets || []).find((p) => p.slot === slot);
        if (preset && Number.isFinite(preset.voltage) && Number.isFinite(preset.current)) {
          setTargetVoltage(preset.voltage, true);
          setTargetCurrent(preset.current, true);
        }
      }
    });
  }

  // Scope Timebase, Zoom & Hover Crosshair
  elements.timebaseSelect.addEventListener('change', (e) => {
    state.timebaseSeconds = parseInt(e.target.value, 10);
    scopeNeedsRedraw = true;
  });

  if (elements.scopeCanvas) {
    elements.scopeCanvas.addEventListener('wheel', (e) => {
      e.preventDefault();
      const factor = e.deltaY < 0 ? 1.25 : 0.8;
      state.scopeZoom = Math.max(1.0, Math.min(10.0, state.scopeZoom * factor));
      scopeNeedsRedraw = true;
    }, { passive: false });
    elements.scopeCanvas.addEventListener('mousemove', (e) => {
      const rect = elements.scopeCanvas.getBoundingClientRect();
      if (rect.width > 0) {
        state.scopeHoverX = e.clientX - rect.left;
        scopeNeedsRedraw = true;
      }
    });
    elements.scopeCanvas.addEventListener('mouseleave', () => {
      state.scopeHoverX = null;
      scopeNeedsRedraw = true;
    });
  }

  // Paket B: Tabs, Sweep & Sequencer
  initAutomationEvents();

  // Data Logger
  elements.btnToggleLog.addEventListener('click', () => {
    state.logging = !state.logging;
    if (state.logging) {
      elements.btnToggleLog.classList.add('btn-recording-active');
      elements.btnRecordText.textContent = t('scope.rec_stop');
      elements.btnExportCsv.disabled = false;
    } else {
      elements.btnToggleLog.classList.remove('btn-recording-active');
      elements.btnRecordText.textContent = t('scope.rec_start');
    }
  });

  elements.btnExportCsv.addEventListener('click', exportCsv);

  // Advanced Hardware Actions
  if (elements.btnKeyLock) {
    elements.btnKeyLock.addEventListener('click', toggleKeyLock);
  }
  if (elements.btnResetCapacity) {
    elements.btnResetCapacity.addEventListener('click', resetCapacityCounter);
  }
  if (elements.btnBootloader) {
    elements.btnBootloader.addEventListener('click', triggerBootloader);
  }

  // Protection Modal Actions
  if (elements.btnOpenProtectionModal) {
    elements.btnOpenProtectionModal.addEventListener('click', openProtectionModal);
  }
  if (elements.btnCloseProtectionModal) {
    elements.btnCloseProtectionModal.addEventListener('click', closeProtectionModal);
  }
  if (elements.btnRefreshProtectionLimits) {
    elements.btnRefreshProtectionLimits.addEventListener('click', refreshProtectionLimits);
  }
  if (elements.btnSaveProtectionLimits) {
    elements.btnSaveProtectionLimits.addEventListener('click', saveProtectionLimits);
  }
  if (elements.sliderBrightness) {
    const savedBrightness = localStorage.getItem('displayBrightness');
    if (savedBrightness !== null) {
      elements.sliderBrightness.value = savedBrightness;
      if (elements.dispBrightnessVal) elements.dispBrightnessVal.textContent = savedBrightness;
    }
    elements.sliderBrightness.addEventListener('input', (e) => {
      const level = parseInt(e.target.value, 10);
      if (elements.dispBrightnessVal) elements.dispBrightnessVal.textContent = level;
    });
    elements.sliderBrightness.addEventListener('change', (e) => {
      const level = parseInt(e.target.value, 10);
      localStorage.setItem('displayBrightness', String(level));
      if (elements.dispBrightnessVal) elements.dispBrightnessVal.textContent = level;
      if (state.connected) {
        ensurePcControlMode();
        sendFrame(IPS3608Protocol.setBrightness(level), true);
      }
    });
  }
  if (elements.sliderBuzzer) {
    const savedBuzzer = localStorage.getItem('buzzerLevel');
    if (savedBuzzer !== null) {
      const bVal = parseInt(savedBuzzer, 10);
      state.buzzer = Number.isFinite(bVal) ? bVal : 1;
      elements.sliderBuzzer.value = String(state.buzzer);
      if (elements.dispBuzzerVal) {
        elements.dispBuzzerVal.textContent = state.buzzer === 0 ? t('modal.buzzer_off') : String(state.buzzer);
      }
    }
    elements.sliderBuzzer.addEventListener('input', (e) => {
      const level = parseInt(e.target.value, 10);
      if (elements.dispBuzzerVal) {
        elements.dispBuzzerVal.textContent = level === 0 ? t('modal.buzzer_off') : String(level);
      }
    });
    elements.sliderBuzzer.addEventListener('change', (e) => {
      const level = parseInt(e.target.value, 10);
      state.buzzer = level;
      localStorage.setItem('buzzerLevel', String(level));
      if (elements.dispBuzzerVal) {
        elements.dispBuzzerVal.textContent = level === 0 ? t('modal.buzzer_off') : String(level);
      }
      if (state.connected) {
        ensurePcControlMode();
        sendFrame(IPS3608Protocol.setBuzzer(level), true);
      }
    });
  }
  if (elements.modalProtectionSettings) {
    elements.modalProtectionSettings.addEventListener('click', (e) => {
      if (e.target === elements.modalProtectionSettings) {
        closeProtectionModal();
      }
    });
  }

  // Initial port scan & automatic connection, plus periodic background scan when disconnected
  if (hasWebSerial()) {
    navigator.serial.addEventListener('connect', () => {
      if (!state.connected && !state.connecting && !state.manualDisconnect) {
        autoScanAndConnect();
      }
    });
    navigator.serial.addEventListener('disconnect', (event) => {
      if (state.webSerialPort && event.target === state.webSerialPort) {
        disconnectSerial(true);
      }
    });
  }

  autoScanAndConnect();
  setInterval(() => {
    if (!state.connected && !state.connecting && !state.manualDisconnect) {
      autoScanAndConnect();
    }
  }, 2500);
}

// ==========================================================================
// Paket B: Sweep & List Sequencer Engine
// ==========================================================================

const DEFAULT_SEQ_ROWS = [
  { voltage: 3.3, current: 1.0, dwellSec: 2.0 },
  { voltage: 5.0, current: 1.0, dwellSec: 2.0 },
  { voltage: 12.0, current: 1.5, dwellSec: 2.0 }
];

let seqRows = (() => {
  try {
    const raw = JSON.parse(localStorage.getItem('ips3608SequencerConfig') || 'null');
    if (raw && Array.isArray(raw.rows) && raw.rows.length > 0) return raw.rows;
  } catch (e) {}
  return DEFAULT_SEQ_ROWS.map(r => ({ ...r }));
})();

function switchScopeTab(tabName) {
  state.activeTab = tabName;
  const panes = {
    scope: elements.tabPaneScope,
    sweep: elements.tabPaneSweep,
    sequencer: elements.tabPaneSequencer,
    pulser: elements.tabPanePulser,
    usb: elements.tabPaneUsb
  };
  const btns = {
    scope: elements.tabBtnScope,
    sweep: elements.tabBtnSweep,
    sequencer: elements.tabBtnSequencer,
    pulser: elements.tabBtnPulser,
    usb: elements.tabBtnUsb
  };
  Object.keys(panes).forEach((key) => {
    if (panes[key]) panes[key].classList.toggle('hidden', key !== tabName);
    if (btns[key]) btns[key].classList.toggle('active', key === tabName);
  });
  if (elements.scopeControlsBar) {
    elements.scopeControlsBar.classList.toggle('hidden', tabName !== 'scope');
  }
  if (elements.scopeLegendGroup) {
    elements.scopeLegendGroup.classList.toggle('hidden', tabName !== 'scope');
  }
  if (tabName === 'scope') {
    resizeCanvas();
  } else if (tabName === 'usb' && state.connected) {
    sendFrame(IPS3608Protocol.queryUsbStatus(), true);
  }
}

function updateUsbChargerUI() {
  const u = state.usbCharger;
  if (elements.usbChipBadge) {
    if (!u) {
      elements.usbChipBadge.textContent = t('usb.need_openfw');
      elements.usbChipBadge.className = 'badge badge-temp';
    } else if (u.detected) {
      elements.usbChipBadge.textContent = t('usb.chip_ok');
      elements.usbChipBadge.className = 'badge badge-metering-on';
    } else {
      elements.usbChipBadge.textContent = t('usb.chip_missing');
      elements.usbChipBadge.className = 'badge badge-cc';
    }
  }
  if (elements.usbProtoBadge) {
    elements.usbProtoBadge.textContent = u && u.detected
      ? (u.protocolName + (u.protocolCode === 5 || u.protocolCode === 6 ? ` (PD${u.pdVersion})` : ''))
      : '5V / Standard';
  }
  if (elements.usbPortCBadge) {
    elements.usbPortCBadge.classList.toggle('flag-active-c', Boolean(u && u.portC));
  }
  if (elements.usbPortABadge) {
    elements.usbPortABadge.classList.toggle('flag-active-a', Boolean(u && u.portA));
  }
  if (elements.dispUsbVoltage) elements.dispUsbVoltage.textContent = (u ? u.voltage : 0).toFixed(2);
  if (elements.dispUsbCurrentC) elements.dispUsbCurrentC.textContent = (u ? u.currentC : 0).toFixed(2);
  if (elements.dispUsbCurrentA) elements.dispUsbCurrentA.textContent = (u ? u.currentA : 0).toFixed(2);
  if (elements.dispUsbPower) elements.dispUsbPower.textContent = (u ? u.power : 0).toFixed(1);
  if (u && elements.usbModeSelect && document.activeElement !== elements.usbModeSelect) {
    elements.usbModeSelect.value = String(u.mode);
  }
  if (u && elements.usbMaxCurrent && document.activeElement !== elements.usbMaxCurrent) {
    elements.usbMaxCurrent.value = (u.maxCurrentMa / 1000).toFixed(2);
  }
}

function saveSweepConfig() {
  if (!elements.sweepMode) return;
  try {
    localStorage.setItem('ips3608SweepConfig', JSON.stringify({
      mode: elements.sweepMode.value,
      fixedValue: elements.sweepFixedVal ? elements.sweepFixedVal.value : '2.00',
      start: elements.sweepStart ? elements.sweepStart.value : '1.00',
      stop: elements.sweepStop ? elements.sweepStop.value : '12.00',
      step: elements.sweepStep ? elements.sweepStep.value : '1.00',
      dwellSec: elements.sweepDwell ? elements.sweepDwell.value : '1.0',
      autoOff: elements.sweepAutoOff ? elements.sweepAutoOff.checked : true
    }));
  } catch (e) {}
}

function saveSeqConfig() {
  try {
    localStorage.setItem('ips3608SequencerConfig', JSON.stringify({
      cycles: elements.seqCycles ? elements.seqCycles.value : '1',
      autoOff: elements.seqAutoOff ? elements.seqAutoOff.checked : true,
      rows: seqRows
    }));
  } catch (e) {}
}

function getPulserUiConfig() {
  return {
    waveform: elements.pulserWaveform ? elements.pulserWaveform.value : 'ramp',
    voltage: elements.pulserVoltage ? (parseFloat(elements.pulserVoltage.value) || 0) : 1.0,
    current: elements.pulserCurrent ? (parseFloat(elements.pulserCurrent.value) || 0) : 1.5,
    riseSec: elements.pulserRise ? (parseFloat(elements.pulserRise.value) || 1.5) : 1.5,
    fallSec: elements.pulserFall ? (parseFloat(elements.pulserFall.value) || 1.5) : 1.5,
    cycles: elements.pulserCycles ? (parseInt(elements.pulserCycles.value, 10) || 0) : 0,
    autoOff: elements.pulserAutoOff ? elements.pulserAutoOff.checked : true,
    beep: elements.pulserBeep ? elements.pulserBeep.checked : true
  };
}

function savePulserConfig() {
  if (!elements.pulserWaveform) return;
  const cfg = getPulserUiConfig();
  try {
    localStorage.setItem('ips3608PulserConfig', JSON.stringify({
      waveform: cfg.waveform,
      voltage: elements.pulserVoltage ? elements.pulserVoltage.value : '1.00',
      current: elements.pulserCurrent ? elements.pulserCurrent.value : '1.50',
      riseSec: elements.pulserRise ? elements.pulserRise.value : '1.5',
      fallSec: elements.pulserFall ? elements.pulserFall.value : '1.5',
      cycles: elements.pulserCycles ? elements.pulserCycles.value : '0',
      autoOff: cfg.autoOff,
      beep: cfg.beep
    }));
  } catch (e) {}
  if (state.connected && state.hwPulser && state.hwPulser.supported) {
    sendFrame(IPS3608Protocol.setPulserControl({ cmd: 2, ...cfg }), true);
  }
}

let pulserAudioCtx = null;

function ensurePulserAudio() {
  try {
    const AudioCtx = window.AudioContext || window.webkitAudioContext;
    if (!AudioCtx) return null;
    if (!pulserAudioCtx) pulserAudioCtx = new AudioCtx();
    if (pulserAudioCtx.state === 'suspended') {
      pulserAudioCtx.resume().catch(() => {});
    }
    return pulserAudioCtx;
  } catch (_err) {
    return null;
  }
}

function playPulserBeep() {
  try {
    const ctx = ensurePulserAudio();
    if (!ctx) return;
    const now = ctx.currentTime;
    const osc = ctx.createOscillator();
    const gain = ctx.createGain();
    osc.type = 'sine';
    osc.frequency.setValueAtTime(1200, now);
    gain.gain.setValueAtTime(0.24, now);
    gain.gain.exponentialRampToValueAtTime(0.001, now + 0.095);
    osc.connect(gain);
    gain.connect(ctx.destination);
    osc.start(now);
    osc.stop(now + 0.10);
  } catch (_err) {}
}

function updateAutomationUI(reason = null) {
  const auto = state.automation;
  const isSweep = auto.active === 'sweep';
  const isSeq = auto.active === 'sequencer';
  const isHwPulser = !!(state.hwPulser && state.hwPulser.supported && state.hwPulser.running);
  const isPulser = auto.active === 'pulser' || isHwPulser;

  if (elements.btnToggleSweep) {
    elements.btnToggleSweep.textContent = isSweep ? t('sweep.stop_btn') : t('sweep.start_btn');
    elements.btnToggleSweep.classList.toggle('btn-stop-active', isSweep);
  }
  if (elements.btnToggleSeq) {
    elements.btnToggleSeq.textContent = isSeq ? t('seq.stop_btn') : t('seq.start_btn');
    elements.btnToggleSeq.classList.toggle('btn-stop-active', isSeq);
  }
  if (elements.btnTogglePulser) {
    elements.btnTogglePulser.textContent = isPulser ? t('pulser.stop_btn') : t('pulser.start_btn');
    elements.btnTogglePulser.classList.toggle('btn-stop-active', isPulser);
  }

  if (elements.automationRunningBadge) {
    if (isHwPulser) {
      elements.automationRunningBadge.classList.remove('hidden');
      elements.automationRunningBadge.textContent = t('pulser.running', {
        cycle: state.hwPulser.currentCycle || 1,
        cycles: state.hwPulser.cycles === 0 ? '∞' : state.hwPulser.cycles,
        v: state.hwPulser.voltage.toFixed(2),
        a: state.hwPulser.current.toFixed(2)
      });
    } else if (auto.active && auto.steps.length > 0) {
      const cur = auto.steps[Math.min(auto.stepIndex, auto.steps.length - 1)];
      elements.automationRunningBadge.classList.remove('hidden');
      if (isSweep) {
        elements.automationRunningBadge.textContent = t('sweep.running', { step: auto.stepIndex + 1, total: auto.steps.length, v: cur.voltage.toFixed(2), a: cur.current.toFixed(2) });
      } else if (isPulser) {
        elements.automationRunningBadge.textContent = t('pulser.running', { cycle: auto.cycle, cycles: auto.totalCycles === 0 ? '∞' : auto.totalCycles, v: cur.voltage.toFixed(2), a: cur.current.toFixed(2) });
      } else {
        elements.automationRunningBadge.textContent = t('seq.running', { cycle: auto.cycle, cycles: auto.totalCycles === 0 ? '∞' : auto.totalCycles, step: auto.stepIndex + 1, total: auto.steps.length });
      }
    } else {
      elements.automationRunningBadge.classList.add('hidden');
      elements.automationRunningBadge.textContent = '';
    }
  }

  if (elements.sweepProgressText && !isSweep) {
    elements.sweepProgressText.textContent = reason === 'done-sweep'
      ? t('sweep.done', { total: auto.steps.length })
      : t('sweep.idle');
  }
  if (elements.seqProgressText && !isSeq) {
    elements.seqProgressText.textContent = reason === 'done-seq'
      ? t('seq.done')
      : t('seq.idle');
  }
  if (elements.pulserProgressText && !isPulser) {
    elements.pulserProgressText.textContent = reason === 'done-pulser'
      ? t('pulser.done')
      : t('pulser.idle');
  }
  if (isSweep && elements.sweepProgressText && auto.steps[auto.stepIndex]) {
    const cur = auto.steps[auto.stepIndex];
    elements.sweepProgressText.textContent = t('sweep.running', {
      step: auto.stepIndex + 1,
      total: auto.steps.length,
      v: cur.voltage.toFixed(2),
      a: cur.current.toFixed(2)
    });
  }
  if (isSeq && elements.seqProgressText) {
    elements.seqProgressText.textContent = t('seq.running', {
      cycle: auto.cycle,
      cycles: auto.totalCycles === 0 ? '∞' : auto.totalCycles,
      step: auto.stepIndex + 1,
      total: auto.steps.length
    });
  }
  if (isHwPulser && elements.pulserProgressText) {
    elements.pulserProgressText.textContent = t('pulser.running', {
      cycle: state.hwPulser.currentCycle || 1,
      cycles: state.hwPulser.cycles === 0 ? '∞' : state.hwPulser.cycles,
      v: state.hwPulser.voltage.toFixed(2),
      a: state.hwPulser.current.toFixed(2)
    });
  } else if (isPulser && elements.pulserProgressText && auto.steps[auto.stepIndex]) {
    const cur = auto.steps[auto.stepIndex];
    elements.pulserProgressText.textContent = t('pulser.running', {
      cycle: auto.cycle,
      cycles: auto.totalCycles === 0 ? '∞' : auto.totalCycles,
      v: cur.voltage.toFixed(2),
      a: cur.current.toFixed(2)
    });
  }

  if (elements.seqTableBody) {
    const rows = elements.seqTableBody.querySelectorAll('tr');
    rows.forEach((tr, idx) => {
      tr.classList.toggle('seq-row-active', isSeq && idx === auto.stepIndex);
    });
  }
}

function stopAutomation(reason = 'manual') {
  const wasActive = state.automation.active;
  if (state.automation.timer) {
    clearTimeout(state.automation.timer);
    state.automation.timer = null;
  }
  const autoOff = state.automation.autoOff;
  state.automation.active = null;

  if (wasActive && autoOff && state.connected && (reason === 'completed' || (wasActive === 'pulser' && reason === 'manual'))) {
    sendFrame(IPS3608Protocol.setOutput(false), true);
    updateOutputState(false);
  }
  let doneReason = null;
  if (reason === 'completed') {
    if (wasActive === 'sweep') doneReason = 'done-sweep';
    else if (wasActive === 'pulser') doneReason = 'done-pulser';
    else doneReason = 'done-seq';
  }
  updateAutomationUI(doneReason);
}

function runNextAutomationStep() {
  const auto = state.automation;
  if (!auto.active || !state.connected) {
    stopAutomation('disconnect');
    return;
  }

  if (auto.stepIndex >= auto.steps.length) {
    if ((auto.active === 'sequencer' || auto.active === 'pulser') && (auto.totalCycles === 0 || auto.cycle < auto.totalCycles)) {
      auto.cycle += 1;
      auto.stepIndex = 0;
    } else {
      stopAutomation('completed');
      return;
    }
  }

  const step = auto.steps[auto.stepIndex];
  if (step.outputOn === false) {
    if (state.outputOn) {
      updateOutputState(false);
      sendFrame(IPS3608Protocol.setOutput(false), true);
    }
  } else {
    setTargetVoltage(step.voltage, true);
    setTargetCurrent(step.current, true);
    if (!state.outputOn) {
      updateOutputState(true);
      sendFrame(IPS3608Protocol.setOutput(true), true);
    }
  }
  if (auto.active === 'pulser' && auto.stepIndex === 0 && step.outputOn !== false) {
    const beepOn = elements.pulserBeep ? elements.pulserBeep.checked : !!auto.beepOnPulse;
    if (beepOn) playPulserBeep();
  }
  updateAutomationUI();

  auto.timer = setTimeout(() => {
    auto.stepIndex += 1;
    runNextAutomationStep();
  }, step.dwellMs);
}

function startSweep() {
  if (state.automation.active === 'sweep') {
    stopAutomation('manual');
    return;
  }
  if (!state.connected) {
    if (elements.sweepProgressText) elements.sweepProgressText.textContent = t('sweep.need_connect');
    return;
  }
  if (state.automation.active) stopAutomation('switch');
  saveSweepConfig();

  const steps = IPS3608Automation.generateSweepSteps({
    mode: elements.sweepMode ? elements.sweepMode.value : 'voltage',
    fixedValue: elements.sweepFixedVal ? elements.sweepFixedVal.value : 2.0,
    start: elements.sweepStart ? elements.sweepStart.value : 1.0,
    stop: elements.sweepStop ? elements.sweepStop.value : 12.0,
    step: elements.sweepStep ? elements.sweepStep.value : 1.0,
    dwellSec: elements.sweepDwell ? elements.sweepDwell.value : 1.0,
    maxV: state.maxVoltage,
    maxA: state.maxCurrent
  });
  if (steps.length === 0) {
    if (elements.sweepProgressText) elements.sweepProgressText.textContent = t('sweep.invalid');
    return;
  }

  ensurePcControlMode();
  state.automation = {
    active: 'sweep',
    timer: null,
    steps,
    stepIndex: 0,
    cycle: 1,
    totalCycles: 1,
    autoOff: elements.sweepAutoOff ? elements.sweepAutoOff.checked : true
  };
  runNextAutomationStep();
}

function renderSeqTable() {
  if (!elements.seqTableBody) return;
  elements.seqTableBody.innerHTML = '';
  seqRows.forEach((row, idx) => {
    const tr = document.createElement('tr');
    tr.innerHTML = `
      <td>${idx + 1}</td>
      <td><input type="number" class="seq-v" min="0" max="${state.maxVoltage.toFixed(2)}" step="0.01" value="${Number(row.voltage).toFixed(2)}"></td>
      <td><input type="number" class="seq-a" min="0" max="${state.maxCurrent.toFixed(2)}" step="0.01" value="${Number(row.current).toFixed(2)}"></td>
      <td><input type="number" class="seq-d" min="0.2" max="3600" step="0.1" value="${Number(row.dwellSec).toFixed(1)}"></td>
      <td><button type="button" class="btn-seq-del" data-idx="${idx}">×</button></td>
    `;
    tr.querySelector('.seq-v').addEventListener('change', (e) => {
      seqRows[idx].voltage = parseFloat(e.target.value) || 0;
      saveSeqConfig();
    });
    tr.querySelector('.seq-a').addEventListener('change', (e) => {
      seqRows[idx].current = parseFloat(e.target.value) || 0;
      saveSeqConfig();
    });
    tr.querySelector('.seq-d').addEventListener('change', (e) => {
      seqRows[idx].dwellSec = Math.max(0.2, parseFloat(e.target.value) || 1);
      saveSeqConfig();
    });
    tr.querySelector('.btn-seq-del').addEventListener('click', () => {
      if (seqRows.length <= 1) return;
      seqRows.splice(idx, 1);
      saveSeqConfig();
      renderSeqTable();
    });
    elements.seqTableBody.appendChild(tr);
  });
}

function startSequencer() {
  if (state.automation.active === 'sequencer') {
    stopAutomation('manual');
    return;
  }
  if (!state.connected) {
    if (elements.seqProgressText) elements.seqProgressText.textContent = t('seq.need_connect');
    return;
  }
  if (state.automation.active) stopAutomation('switch');
  saveSeqConfig();

  const normalized = IPS3608Automation.normalizeSequenceSteps(seqRows, {
    maxV: state.maxVoltage,
    maxA: state.maxCurrent,
    cycles: elements.seqCycles ? elements.seqCycles.value : 1
  });
  if (normalized.steps.length === 0) return;

  ensurePcControlMode();
  state.automation = {
    active: 'sequencer',
    timer: null,
    steps: normalized.steps,
    stepIndex: 0,
    cycle: 1,
    totalCycles: normalized.cycles,
    autoOff: elements.seqAutoOff ? elements.seqAutoOff.checked : true
  };
  runNextAutomationStep();
}

function startPulser() {
  ensurePulserAudio();
  const cfg = getPulserUiConfig();
  if (state.hwPulser && state.hwPulser.supported) {
    if (state.hwPulser.running) {
      sendFrame(IPS3608Protocol.setPulserControl({ cmd: 0, ...cfg }), true);
      return;
    }
    if (!state.connected) {
      if (elements.pulserProgressText) elements.pulserProgressText.textContent = t('pulser.need_connect');
      return;
    }
    if (state.automation.active) stopAutomation('switch');
    savePulserConfig();
    ensurePcControlMode();
    sendFrame(IPS3608Protocol.setPulserControl({ cmd: 1, ...cfg }), true);
    return;
  }

  if (state.automation.active === 'pulser') {
    stopAutomation('manual');
    return;
  }
  if (!state.connected) {
    if (elements.pulserProgressText) elements.pulserProgressText.textContent = t('pulser.need_connect');
    return;
  }
  if (state.automation.active) stopAutomation('switch');
  savePulserConfig();

  const generated = IPS3608Automation.generatePulseSteps({
    waveform: elements.pulserWaveform ? elements.pulserWaveform.value : 'ramp',
    voltage: elements.pulserVoltage ? elements.pulserVoltage.value : 1.0,
    current: elements.pulserCurrent ? elements.pulserCurrent.value : 1.5,
    riseSec: elements.pulserRise ? elements.pulserRise.value : 1.5,
    fallSec: elements.pulserFall ? elements.pulserFall.value : 1.5,
    cycles: elements.pulserCycles ? elements.pulserCycles.value : 0,
    maxV: state.maxVoltage,
    maxA: state.maxCurrent
  });
  if (generated.steps.length === 0) {
    if (elements.pulserProgressText) elements.pulserProgressText.textContent = t('pulser.invalid');
    return;
  }

  ensurePcControlMode();
  ensurePulserAudio();
  state.automation = {
    active: 'pulser',
    timer: null,
    steps: generated.steps,
    stepIndex: 0,
    cycle: 1,
    totalCycles: generated.cycles,
    autoOff: elements.pulserAutoOff ? elements.pulserAutoOff.checked : true,
    beepOnPulse: elements.pulserBeep ? elements.pulserBeep.checked : true
  };
  runNextAutomationStep();
}

function initAutomationEvents() {
  if (elements.tabBtnScope) elements.tabBtnScope.addEventListener('click', () => switchScopeTab('scope'));
  if (elements.tabBtnSweep) elements.tabBtnSweep.addEventListener('click', () => switchScopeTab('sweep'));
  if (elements.tabBtnSequencer) elements.tabBtnSequencer.addEventListener('click', () => switchScopeTab('sequencer'));
  if (elements.tabBtnPulser) {
    elements.tabBtnPulser.addEventListener('click', () => {
      ensurePulserAudio();
      switchScopeTab('pulser');
    });
  }
  if (elements.tabBtnUsb) elements.tabBtnUsb.addEventListener('click', () => switchScopeTab('usb'));

  if (elements.btnApplyUsbConfig) {
    elements.btnApplyUsbConfig.addEventListener('click', () => {
      if (!state.connected) {
        if (elements.usbStatusText) elements.usbStatusText.textContent = t('usb.need_openfw');
        return;
      }
      const mode = parseInt(elements.usbModeSelect ? elements.usbModeSelect.value : '0', 10) || 0;
      const amps = Math.max(0.5, Math.min(3.0, parseFloat(elements.usbMaxCurrent ? elements.usbMaxCurrent.value : '3.0') || 3.0));
      ensurePcControlMode();
      sendFrame(IPS3608Protocol.setUsbConfig(mode, Math.round(amps * 1000)), true);
      if (elements.usbStatusText) elements.usbStatusText.textContent = t('usb.applied');
    });
  }
  if (elements.btnResetUsbPd) {
    elements.btnResetUsbPd.addEventListener('click', () => {
      if (!state.connected) {
        if (elements.usbStatusText) elements.usbStatusText.textContent = t('usb.need_openfw');
        return;
      }
      ensurePcControlMode();
      sendFrame(IPS3608Protocol.resetUsbPd(), true);
      if (elements.usbStatusText) elements.usbStatusText.textContent = t('usb.reset_sent');
    });
  }

  try {
    const savedSweep = JSON.parse(localStorage.getItem('ips3608SweepConfig') || 'null');
    if (savedSweep) {
      if (elements.sweepMode && savedSweep.mode) elements.sweepMode.value = savedSweep.mode;
      if (elements.sweepFixedVal && savedSweep.fixedValue !== undefined) elements.sweepFixedVal.value = savedSweep.fixedValue;
      if (elements.sweepStart && savedSweep.start !== undefined) elements.sweepStart.value = savedSweep.start;
      if (elements.sweepStop && savedSweep.stop !== undefined) elements.sweepStop.value = savedSweep.stop;
      if (elements.sweepStep && savedSweep.step !== undefined) elements.sweepStep.value = savedSweep.step;
      if (elements.sweepDwell && savedSweep.dwellSec !== undefined) elements.sweepDwell.value = savedSweep.dwellSec;
      if (elements.sweepAutoOff && savedSweep.autoOff !== undefined) elements.sweepAutoOff.checked = !!savedSweep.autoOff;
    }
    const savedSeq = JSON.parse(localStorage.getItem('ips3608SequencerConfig') || 'null');
    if (savedSeq) {
      if (elements.seqCycles && savedSeq.cycles !== undefined) elements.seqCycles.value = savedSeq.cycles;
      if (elements.seqAutoOff && savedSeq.autoOff !== undefined) elements.seqAutoOff.checked = !!savedSeq.autoOff;
    }
    const savedPulser = JSON.parse(localStorage.getItem('ips3608PulserConfig') || 'null');
    if (savedPulser) {
      if (elements.pulserWaveform && savedPulser.waveform) elements.pulserWaveform.value = savedPulser.waveform;
      if (elements.pulserVoltage && savedPulser.voltage !== undefined) elements.pulserVoltage.value = savedPulser.voltage;
      if (elements.pulserCurrent && savedPulser.current !== undefined) elements.pulserCurrent.value = savedPulser.current;
      if (elements.pulserRise && savedPulser.riseSec !== undefined) elements.pulserRise.value = savedPulser.riseSec;
      if (elements.pulserFall && savedPulser.fallSec !== undefined) elements.pulserFall.value = savedPulser.fallSec;
      if (elements.pulserCycles && savedPulser.cycles !== undefined) elements.pulserCycles.value = savedPulser.cycles;
      if (elements.pulserAutoOff && savedPulser.autoOff !== undefined) elements.pulserAutoOff.checked = !!savedPulser.autoOff;
      if (elements.pulserBeep && savedPulser.beep !== undefined) elements.pulserBeep.checked = !!savedPulser.beep;
    }
  } catch (e) {}

  if (elements.sweepMode) {
    const syncSweepLabel = () => {
      if (elements.sweepFixedLabel) {
        elements.sweepFixedLabel.textContent = elements.sweepMode.value === 'current'
          ? t('sweep.fixed_v')
          : t('sweep.fixed_a');
      }
      saveSweepConfig();
    };
    syncSweepLabel();
    elements.sweepMode.addEventListener('change', syncSweepLabel);
  }
  [elements.sweepFixedVal, elements.sweepStart, elements.sweepStop, elements.sweepStep, elements.sweepDwell, elements.sweepAutoOff]
    .filter(Boolean)
    .forEach(el => el.addEventListener('change', saveSweepConfig));

  if (elements.btnToggleSweep) elements.btnToggleSweep.addEventListener('click', startSweep);

  renderSeqTable();
  if (elements.btnAddSeqRow) {
    elements.btnAddSeqRow.addEventListener('click', () => {
      seqRows.push({ voltage: state.targetVoltage, current: state.targetCurrent, dwellSec: 2.0 });
      saveSeqConfig();
      renderSeqTable();
    });
  }
  [elements.seqCycles, elements.seqAutoOff].filter(Boolean).forEach(el => el.addEventListener('change', saveSeqConfig));
  if (elements.btnToggleSeq) elements.btnToggleSeq.addEventListener('click', startSequencer);

  [elements.pulserWaveform, elements.pulserVoltage, elements.pulserCurrent, elements.pulserRise, elements.pulserFall, elements.pulserCycles, elements.pulserAutoOff, elements.pulserBeep]
    .filter(Boolean)
    .forEach(el => el.addEventListener('change', savePulserConfig));
  if (elements.pulserBeep) {
    elements.pulserBeep.addEventListener('click', ensurePulserAudio);
    elements.pulserBeep.addEventListener('change', ensurePulserAudio);
  }
  document.addEventListener('pointerdown', ensurePulserAudio, { once: true });
  if (elements.btnTogglePulser) elements.btnTogglePulser.addEventListener('click', startPulser);

  if (ipsApi && typeof ipsApi.getAppVersion === 'function') {
    ipsApi.getAppVersion().then((v) => {
      const badge = document.getElementById('appVersionTag');
      if (badge && v) badge.textContent = `PRO CONTROL v${v}`;
    }).catch(() => {});
  }
}

function exportCsv() {
  if (state.logData.length === 0) return;
  const header = 'Timestamp,Voltage_V,Current_A,Power_W,Mode\n';
  const rows = state.logData.map(r => `${r.timestamp},${r.voltage},${r.current},${r.power},${r.mode}`).join('\n');
  const blob = new Blob([header + rows], { type: 'text/csv;charset=utf-8;' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = `IPS3608_Log_${new Date().toISOString().replace(/[:.]/g, '-')}.csv`;
  a.click();
  URL.revokeObjectURL(url);
}

// Start
document.addEventListener('DOMContentLoaded', initEvents);
})();
