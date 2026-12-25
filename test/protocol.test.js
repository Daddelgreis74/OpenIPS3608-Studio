const assert = require('assert');
const { CmdType, Register, ProtectionCode, IPS3608Protocol } = require('../src/renderer/protocol');
const SerialManager = require('../src/serial_manager');
const updater = require('../src/updater');

console.log('Running FNIRSI IPS3608 Protocol Tests...');

// 1. Test Frame Building & Checksum
{
  const frame = IPS3608Protocol.queryAll();
  assert.strictEqual(frame[0], 0xF1, 'Sync byte must be 0xF1');
  assert.strictEqual(frame[1], CmdType.READ, 'CmdType must be READ (0xA1)');
  assert.strictEqual(frame[2], Register.ALL, 'Register must be ALL (0xFF)');
  assert.strictEqual(frame[3], 1, 'Length must be 1');
  assert.strictEqual(frame[4], 0x00, 'Payload must be 0x00');
  const expectedCs = (0xFF + 1 + 0x00) & 0xFF;
  assert.strictEqual(frame[5], expectedCs, 'Checksum mismatch');
  console.log('✓ QueryAll frame structure & checksum verified');
}

// 2. Test Stream Parsing
{
  // Simulate incoming 0xF0 frame for LIVE_VALUES (12 bytes: 12.0V, 1.5A, 18.0W)
  const vBytes = IPS3608Protocol.floatToBytes(12.0);
  const cBytes = IPS3608Protocol.floatToBytes(1.5);
  const pBytes = IPS3608Protocol.floatToBytes(18.0);
  const payload = new Uint8Array([...vBytes, ...cBytes, ...pBytes]);
  const cs = IPS3608Protocol.calculateChecksum(Register.LIVE_VALUES, payload.length, payload);

  const rawBytes = new Uint8Array([0xF0, CmdType.READ, Register.LIVE_VALUES, payload.length, ...payload, cs]);
  const { frames, remainingBuffer } = IPS3608Protocol.parseStream(rawBytes);
  assert.strictEqual(frames.length, 1, 'Should parse exactly 1 frame');
  assert.strictEqual(remainingBuffer.length, 0, 'No remaining buffer');

  const decoded = IPS3608Protocol.decodeTelemetry(frames[0]);
  assert.strictEqual(Math.round(decoded.voltage), 12, 'Decoded voltage mismatch');
  assert.strictEqual(decoded.current, 1.5, 'Decoded current mismatch');
  assert.strictEqual(decoded.power, 18, 'Decoded power mismatch');
  console.log('✓ Fast Live Values telemetry stream decode verified');
}

// 3. Test Full Status Frame (0xFF) Normal Operation (CV Mode = 1, Protection = 0 OK)
{
  const payload = new Uint8Array(120);
  // Input 24V, Set 12V, Set 2A, Out 12V, Out 0.5A, Out 6W, Temp 28C
  payload.set(IPS3608Protocol.floatToBytes(24.0), 0);
  payload.set(IPS3608Protocol.floatToBytes(12.0), 4);
  payload.set(IPS3608Protocol.floatToBytes(2.0), 8);
  payload.set(IPS3608Protocol.floatToBytes(12.0), 12);
  payload.set(IPS3608Protocol.floatToBytes(0.5), 16);
  payload.set(IPS3608Protocol.floatToBytes(6.0), 20);
  payload.set(IPS3608Protocol.floatToBytes(28.5), 24);

  // Capacity Ah at 99, Wh at 103
  payload.set(IPS3608Protocol.floatToBytes(1.234), 99);
  payload.set(IPS3608Protocol.floatToBytes(14.808), 103);

  // Status bytes: 107 = outputOn (1), 108 = protection (0 OK), 109 = mode (1 CV)
  payload[107] = 1;
  payload[108] = 0; // OK - No protection tripped!
  payload[109] = 1; // CV Mode!

  const frame = { register: Register.ALL, data: payload };
  const decoded = IPS3608Protocol.decodeTelemetry(frame);

  assert.strictEqual(decoded.outputOn, true, 'Output must be ON');
  assert.strictEqual(decoded.mode, 'CV', 'Mode must be CV when byte 109 is 1');
  assert.strictEqual(decoded.protection.code, 0, 'Protection code must be 0 (OK)');
  assert.strictEqual(decoded.protection.ovp, false, 'OVP MUST NOT blink or be active in normal CV operation!');
  assert.strictEqual(decoded.protection.scp, false, 'SCP must be false');
  assert.strictEqual(decoded.protection.ocp, false, 'OCP must be false');
  assert.strictEqual(decoded.protection.opp, false, 'OPP must be false');
  assert.strictEqual(decoded.protection.otp, false, 'OTP must be false');
  console.log('✓ Normal CV operation: OVP is FALSE and Mode is CV verified');
}

// 4. Test Short Circuit Protection (SCP / Kurzschluss) Frame (0xFF, Byte 108 = 5)
{
  const payload = new Uint8Array(120);
  payload[107] = 0; // Output turned off by protection
  payload[108] = 5; // SCP Short Circuit Protection!
  payload[109] = 0; // CC or tripped

  const frame = { register: Register.ALL, data: payload };
  const decoded = IPS3608Protocol.decodeTelemetry(frame);

  assert.strictEqual(decoded.outputOn, false, 'Output must be OFF after short circuit');
  assert.strictEqual(decoded.protection.code, 5, 'Protection code must be 5 (SCP)');
  assert.strictEqual(decoded.protection.scp, true, 'SCP (Kurzschluss) flag MUST be TRUE!');
  assert.strictEqual(decoded.protection.ovp, false, 'OVP must be FALSE during SCP');
  assert.strictEqual(decoded.protection.ocp, false, 'OCP must be FALSE during SCP');
  console.log('✓ Short Circuit (SCP) detection: Kurzschluss flag is TRUE verified');
}

// 5. Test Over-Voltage Protection (OVP, Byte 108 = 1)
{
  const payload = new Uint8Array(120);
  payload[107] = 0;
  payload[108] = 1; // OVP
  payload[109] = 1;

  const frame = { register: Register.ALL, data: payload };
  const decoded = IPS3608Protocol.decodeTelemetry(frame);

  assert.strictEqual(decoded.protection.ovp, true, 'OVP must be TRUE');
  assert.strictEqual(decoded.protection.scp, false, 'SCP must be FALSE');
  console.log('✓ Over-Voltage (OVP) detection verified');
}

// 6. Test Over-Current Protection (OCP, Byte 108 = 2)
{
  const payload = new Uint8Array(120);
  payload[107] = 0;
  payload[108] = 2; // OCP
  payload[109] = 0;

  const frame = { register: Register.ALL, data: payload };
  const decoded = IPS3608Protocol.decodeTelemetry(frame);

  assert.strictEqual(decoded.protection.ocp, true, 'OCP must be TRUE');
  assert.strictEqual(decoded.protection.scp, false, 'SCP must be FALSE');
  assert.strictEqual(decoded.protection.ovp, false, 'OVP must be FALSE');
  console.log('✓ Over-Current (OCP) detection verified');
}

// 7. Test Protection Threshold Limit Commands (Registers 0xD1 - 0xD5)
{
  const ovpFrame = IPS3608Protocol.setOvpLimit(32.5);
  assert.strictEqual(ovpFrame[0], 0xF1);
  assert.strictEqual(ovpFrame[1], CmdType.WRITE_BYTE);
  assert.strictEqual(ovpFrame[2], Register.OVP_LIMIT); // 0xD1
  assert.strictEqual(ovpFrame[3], 4);
  const decodedOvp = IPS3608Protocol.bytesToFloat(ovpFrame, 4);
  assert.strictEqual(Math.round(decodedOvp * 10) / 10, 32.5, 'OVP limit float mismatch');

  const ocpFrame = IPS3608Protocol.setOcpLimit(5.2);
  assert.strictEqual(ocpFrame[2], Register.OCP_LIMIT); // 0xD2

  const oppFrame = IPS3608Protocol.setOppLimit(150.0);
  assert.strictEqual(oppFrame[2], Register.OPP_LIMIT); // 0xD3

  const otpFrame = IPS3608Protocol.setOtpLimit(75.0);
  assert.strictEqual(otpFrame[2], Register.OTP_LIMIT); // 0xD4

  const lvpFrame = IPS3608Protocol.setLvpLimit(4.0);
  assert.strictEqual(lvpFrame[2], Register.LVP_LIMIT); // 0xD5
  console.log('✓ Hardware protection threshold command frames (0xD1-0xD5) verified');
}

// 8. Test Capacity Metering Reset & Start (Register 0xD8, CMD_10 & CMD_11)
{
  const resetFrame = IPS3608Protocol.resetCapacity();
  assert.strictEqual(resetFrame[0], 0xF1);
  assert.strictEqual(resetFrame[1], CmdType.WRITE_BYTE);
  assert.strictEqual(resetFrame[2], Register.METERING); // 0xD8
  assert.strictEqual(resetFrame[3], 1);
  assert.strictEqual(resetFrame[4], 0x00);
  assert.strictEqual(resetFrame[5], (0xD8 + 1 + 0) & 0xFF); // 0xD9 (CMD_11: F1 B1 D8 01 00 D9)

  const startFrame = IPS3608Protocol.startCapacity();
  assert.strictEqual(startFrame[4], 0x01);
  assert.strictEqual(startFrame[5], (0xD8 + 1 + 1) & 0xFF); // 0xDA (CMD_10: F1 B1 D8 01 01 DA)
  console.log('✓ Hardware Capacity/Energy reset (CMD_11) and start (CMD_10) verified');
}

// 9. Test Bootloader Trigger Frame (CMD_15: F1 C0 00 01 01 02)
{
  const bootFrame = IPS3608Protocol.enterBootloader();
  assert.strictEqual(bootFrame[0], 0xF1);
  assert.strictEqual(bootFrame[1], CmdType.CONFIG); // 0xC0
  assert.strictEqual(bootFrame[2], 0x00);
  assert.strictEqual(bootFrame[3], 1);
  assert.strictEqual(bootFrame[4], 0x01);
  assert.strictEqual(bootFrame[5], 0x02);
  console.log('✓ Official Bootloader Mode trigger frame (CMD_15) verified');
}

// 10. Test Device Info Frame Decoding (Firmware, Serial, Model)
{
  const fwData = new TextEncoder().encode('V1.9\0');
  const fwFrame = { register: Register.FIRMWARE, data: fwData };
  const decodedFw = IPS3608Protocol.decodeTelemetry(fwFrame);
  assert.strictEqual(decodedFw.firmware, 'V1.9');

  const snData = new TextEncoder().encode('SN80AC1234\0');
  const snFrame = { register: Register.SERIAL, data: snData };
  const decodedSn = IPS3608Protocol.decodeTelemetry(snFrame);
  assert.strictEqual(decodedSn.serial, 'SN80AC1234');
  console.log('✓ Device Info decoding (Firmware, Serial, Model) verified');
}

// 11. Test Display Brightness (0xD6) & Hardware Preset Slots M1..M6 (0xC5..0xD0)
{
  const brFrame = IPS3608Protocol.setBrightness(15);
  assert.strictEqual(brFrame[0], 0xF1);
  assert.strictEqual(brFrame[1], CmdType.WRITE_BYTE);
  assert.strictEqual(brFrame[2], Register.BRIGHTNESS); // 0xD6
  assert.strictEqual(brFrame[3], 1);
  assert.strictEqual(brFrame[4], 15);
  assert.strictEqual(brFrame[5], (0xD6 + 1 + 15) & 0xFF);

  const p2 = IPS3608Protocol.setDevicePreset(2, 12.0, 3.0);
  assert.strictEqual(p2.vFrame[1], CmdType.WRITE_BYTE);
  assert.strictEqual(p2.aFrame[1], CmdType.WRITE_BYTE);
  assert.strictEqual(p2.vFrame[2], 0xC7); // M2 V
  assert.strictEqual(p2.aFrame[2], 0xC8); // M2 A
  console.log('✓ Display Brightness (0xD6) & Hardware Preset (M1-M6) frames verified');
}

// 12. Test SerialManager COM Port Allowlist Validation
{
  assert.strictEqual(SerialManager.isValidComPort('COM5'), true);
  assert.strictEqual(SerialManager.isValidComPort('com12'), true);
  assert.strictEqual(SerialManager.isValidComPort('COM5; calc'), false);
  assert.strictEqual(SerialManager.isValidComPort('COM'), false);
  assert.strictEqual(SerialManager.isValidComPort('../COM1'), false);
  assert.strictEqual(SerialManager.isValidComPort(''), false);
  console.log('✓ SerialManager COM port allowlist validation verified');
}

// 13. Test Updater Semver Comparison & Download URL Allowlist
{
  assert.strictEqual(updater.compareSemver('v1.6.0', '1.5.1'), 1);
  assert.strictEqual(updater.compareSemver('1.5.1', '1.5.1'), 0);
  assert.strictEqual(
    updater.isAllowedDownloadUrl('https://github.com/Daddelgreis74/OpenIPS3608-Studio/releases/download/v1.9.6/app.exe'),
    true
  );
  assert.strictEqual(
    updater.isAllowedDownloadUrl('https://objects.githubusercontent.com/release/app.exe'),
    true
  );
  assert.strictEqual(updater.isAllowedDownloadUrl('http://github.com/file.exe'), false);
  assert.strictEqual(updater.isAllowedDownloadUrl('https://evil.com/file.exe'), false);
  console.log('✓ Updater semver & HTTPS GitHub allowlist verified');
}

// 14. Test Full 139-Byte 0xFF Frame (Presets M1..M6, Limits 76..95, Brightness/Buzzer/Metering, MaxLimits 119..138) & setBuzzer
{
  const payload = new Uint8Array(139);
  payload.set(IPS3608Protocol.floatToBytes(24.5), 0); // Vin
  // M1..M6 presets at offsets 28..75
  payload.set(IPS3608Protocol.floatToBytes(3.3), 28);
  payload.set(IPS3608Protocol.floatToBytes(1.2), 32);
  payload.set(IPS3608Protocol.floatToBytes(20.0), 68); // M6 V
  payload.set(IPS3608Protocol.floatToBytes(5.0), 72);  // M6 A

  // Active Protection Limits (offsets 76..95: OVP, OCP, OPP, OTP, LVP)
  payload.set(IPS3608Protocol.floatToBytes(33.0), 76);
  payload.set(IPS3608Protocol.floatToBytes(6.5), 80);
  payload.set(IPS3608Protocol.floatToBytes(210.0), 84);
  payload.set(IPS3608Protocol.floatToBytes(75.0), 88);
  payload.set(IPS3608Protocol.floatToBytes(4.5), 92);

  // Brightness (96), Buzzer (97), Metering (98)
  payload[96] = 18;
  payload[97] = 4;
  payload[98] = 1;

  // Status
  payload[107] = 1;
  payload[108] = 0;
  payload[109] = 1;

  // Max V / Max A
  payload.set(IPS3608Protocol.floatToBytes(36.0), 111);
  payload.set(IPS3608Protocol.floatToBytes(8.2), 115);

  // Max Protection Bounds (offsets 119..138) - MUST NOT overwrite 76..95 limits
  payload.set(IPS3608Protocol.floatToBytes(38.0), 119);
  payload.set(IPS3608Protocol.floatToBytes(8.5), 123);
  payload.set(IPS3608Protocol.floatToBytes(320.0), 127);
  payload.set(IPS3608Protocol.floatToBytes(95.0), 131);
  payload.set(IPS3608Protocol.floatToBytes(36.0), 135);

  const decoded = IPS3608Protocol.decodeTelemetry({ register: Register.ALL, data: payload });
  assert.strictEqual(Math.round(decoded.inputVoltage * 10), 245);
  assert.strictEqual(decoded.presets.length, 6);
  assert.strictEqual(Math.round(decoded.presets[0].voltage * 10), 33);
  assert.strictEqual(Math.round(decoded.presets[5].voltage * 10), 200);
  assert.strictEqual(Math.round(decoded.ovpLimit * 10), 330, 'OVP limit must not be overwritten by maxLimits');
  assert.strictEqual(Math.round(decoded.ocpLimit * 10), 65, 'OCP limit must not be overwritten by maxLimits');
  assert.strictEqual(Math.round(decoded.oppLimit), 210, 'OPP limit must not be overwritten by maxLimits');
  assert.strictEqual(Math.round(decoded.otpLimit), 75, 'OTP limit must not be overwritten by maxLimits');
  assert.strictEqual(Math.round(decoded.lvpLimit * 10), 45, 'LVP limit must not be overwritten by maxLimits');
  assert.strictEqual(decoded.brightness, 18);
  assert.strictEqual(decoded.buzzer, 4);
  assert.strictEqual(decoded.meteringOn, true);
  assert.strictEqual(Math.round(decoded.maxLimits.ovp), 38);
  assert.strictEqual(Math.round(decoded.maxLimits.opp), 320);

  const buz = IPS3608Protocol.setBuzzer(3);
  assert.strictEqual(buz[0], 0xF1);
  assert.strictEqual(buz[1], CmdType.WRITE_BYTE);
  assert.strictEqual(buz[2], Register.BUZZER);
  assert.strictEqual(buz[3], 1);
  assert.strictEqual(buz[4], 3);
  assert.strictEqual(buz[5], (Register.BUZZER + 1 + 3) & 0xFF);
  console.log('✓ Full 139-byte 0xFF layout (presets, limits vs maxLimits, buzzer/metering) verified');
}

// 15. Test SW3518S USB-A / USB-C Charger Protocol (OpenFW Registers 0xE4 / 0xE5)
{
  const q = IPS3608Protocol.queryUsbStatus();
  assert.strictEqual(q[0], 0xF1);
  assert.strictEqual(q[1], CmdType.READ);
  assert.strictEqual(q[2], Register.USB_STATUS);
  assert.strictEqual(q[3], 1);
  assert.strictEqual(q[4], 0x00);

  const cfg = IPS3608Protocol.setUsbConfig(2, 2000);
  assert.strictEqual(cfg[1], CmdType.WRITE_BYTE);
  assert.strictEqual(cfg[2], Register.USB_CTRL);
  assert.strictEqual(cfg[3], 4);
  assert.strictEqual(cfg[4], 0x00);
  assert.strictEqual(cfg[5], 2);
  assert.strictEqual(cfg[6] | (cfg[7] << 8), 2000);

  const rst = IPS3608Protocol.resetUsbPd();
  assert.strictEqual(rst[2], Register.USB_CTRL);
  assert.strictEqual(rst[4], 0x01);

  const data = new Uint8Array([
    1,       // detected
    0x03,    // portC + portA active
    5,       // PD Fixed
    3,       // PD v3
    0x30, 0x2A, // 10800 mV
    0xB8, 0x0B, // 3000 mA -> wait 1000 mA = 0x03E8 -> let's use 0xE8, 0x03 = 1000 mA
    0xF4, 0x01, // 500 mA
    3,       // mode PD12
    0xD0, 0x07, // 2000 mA max
    0x18     // icVersion
  ]);
  // Adjust USB-C current bytes to 1000 mA cleanly
  data[6] = 0xE8;
  data[7] = 0x03;
  const decoded = IPS3608Protocol.decodeTelemetry({ register: Register.USB_STATUS, data });
  assert.strictEqual(decoded.usbCharger.detected, true);
  assert.strictEqual(decoded.usbCharger.portC, true);
  assert.strictEqual(decoded.usbCharger.portA, true);
  assert.strictEqual(decoded.usbCharger.protocolName, 'PD Fixed');
  assert.strictEqual(decoded.usbCharger.pdVersion, 3);
  assert.strictEqual(Math.round(decoded.usbCharger.voltage * 10), 108);
  assert.strictEqual(Math.round(decoded.usbCharger.currentC * 10), 10);
  assert.strictEqual(Math.round(decoded.usbCharger.currentA * 10), 5);
  assert.strictEqual(Math.round(decoded.usbCharger.power * 10), 162);
  assert.strictEqual(decoded.usbCharger.mode, 3);
  assert.strictEqual(decoded.usbCharger.maxCurrentMa, 2000);
  assert.strictEqual(decoded.usbCharger.icVersion, 0x18);
  console.log('✓ SW3518S USB-A/C charger frames & telemetry decoding verified');
}

// 16. Test Synchronized Hardware Pulser Protocol (OpenFW Register 0xE6)
{
  const q = IPS3608Protocol.queryPulserStatus();
  assert.strictEqual(q[0], 0xF1);
  assert.strictEqual(q[1], CmdType.READ);
  assert.strictEqual(q[2], Register.PULSER_CTRL);
  assert.strictEqual(q[3], 1);
  assert.strictEqual(q[4], 0x00);

  const cmdStart = IPS3608Protocol.setPulserControl({
    cmd: 1,
    waveform: 'square',
    voltage: 3.3,
    current: 1.5,
    riseSec: 1.2,
    fallSec: 2.0,
    cycles: 5,
    autoOff: true,
    beep: true
  });
  assert.strictEqual(cmdStart[1], CmdType.WRITE_BYTE);
  assert.strictEqual(cmdStart[2], Register.PULSER_CTRL);
  assert.strictEqual(cmdStart[3], 16);
  assert.strictEqual(cmdStart[4], 1); // cmd start
  assert.strictEqual(cmdStart[5], 1); // square
  assert.strictEqual(cmdStart[6], 3); // autoOff | beep
  assert.strictEqual(cmdStart[8] | (cmdStart[9] << 8), 3300);
  assert.strictEqual(cmdStart[10] | (cmdStart[11] << 8), 1500);
  assert.strictEqual(cmdStart[12] | (cmdStart[13] << 8), 1200);
  assert.strictEqual(cmdStart[14] | (cmdStart[15] << 8), 2000);
  assert.strictEqual(cmdStart[16] | (cmdStart[17] << 8), 5);

  const statusPayload = new Uint8Array([
    1,          // running
    1,          // square
    3,          // autoOff | beep
    1,          // phaseOn
    0xE4, 0x0C, // 3300 mV
    0xDC, 0x05, // 1500 mA
    0xB0, 0x04, // 1200 ms
    0xD0, 0x07, // 2000 ms
    5, 0,       // cycles
    2, 0        // currentCycle
  ]);
  const decoded = IPS3608Protocol.decodeTelemetry({ register: Register.PULSER_CTRL, data: statusPayload });
  assert.strictEqual(decoded.pulser.running, true);
  assert.strictEqual(decoded.pulser.waveform, 'square');
  assert.strictEqual(decoded.pulser.autoOff, true);
  assert.strictEqual(decoded.pulser.beep, true);
  assert.strictEqual(decoded.pulser.phaseOn, true);
  assert.strictEqual(decoded.pulser.voltage, 3.3);
  assert.strictEqual(decoded.pulser.current, 1.5);
  assert.strictEqual(decoded.pulser.riseSec, 1.2);
  assert.strictEqual(decoded.pulser.fallSec, 2.0);
  assert.strictEqual(decoded.pulser.cycles, 5);
  assert.strictEqual(decoded.pulser.currentCycle, 2);
  console.log('✓ Hardware Pulser USB sync (REG 0xE6) frames & decoding verified');
}

console.log('\nAll protocol tests passed cleanly!');
