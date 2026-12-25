const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('ipsApi', {
  getAppVersion: () => ipcRenderer.invoke('app:version'),
  setAutoSelect: (enabled) => ipcRenderer.invoke('serial:set-auto-select', enabled),
  listSerialPorts: () => ipcRenderer.invoke('serial:list-ports'),
  setSerialPort: (port) => ipcRenderer.invoke('serial:set-port', port),
  getSerialPort: () => ipcRenderer.invoke('serial:get-port'),
  scanPorts: () => ipcRenderer.invoke('serial:scan-ports'),
  connect: (portName) => ipcRenderer.invoke('serial:connect', portName),
  disconnect: () => ipcRenderer.invoke('serial:disconnect'),
  send: (bytes) => ipcRenderer.send('serial:send', bytes),
  onSerialRx: (cb) => ipcRenderer.on('serial:rx', (_event, bytes) => cb(bytes)),
  onSerialStatus: (cb) => ipcRenderer.on('serial:status', (_event, status) => cb(status)),
  checkForUpdates: () => ipcRenderer.invoke('updater:check'),
  installUpdate: () => ipcRenderer.invoke('updater:install'),
  onUpdaterAvailable: (cb) => ipcRenderer.on('updater:available', (_event, info) => cb(info)),
  onUpdaterProgress: (cb) => ipcRenderer.on('updater:progress', (_event, pct) => cb(pct))
});
