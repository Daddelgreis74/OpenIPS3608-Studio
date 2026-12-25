/**
 * FNIRSI IPS3608 Binary Protocol Driver
 * Implements low-level 0xF1/0xF0 framing, checksum calculation, and float conversion.
 */

const CmdType = {
  READ: 0xA1,
  WRITE_FLOAT: 0xB0,
  WRITE_BYTE: 0xB1,
  CONFIG: 0xC0,
  CONNECT: 0xC1
};

const Register = {
  INPUT_VOLTAGE: 0xC0,
  SET_VOLTAGE: 0xC1,
  SET_CURRENT: 0xC2,
  LIVE_VALUES: 0xC3,
  TEMPERATURE: 0xC4,
  PRESET_1_V: 0xC5,
  PRESET_1_A: 0xC6,
  OVP_LIMIT: 0xD1,
  OCP_LIMIT: 0xD2,
  OPP_LIMIT: 0xD3,
  OTP_LIMIT: 0xD4,
  LVP_LIMIT: 0xD5,
  BRIGHTNESS: 0xD6,
  BUZZER: 0xD7,
  METERING: 0xD8,
  CAPACITY_AH: 0xD9,
  CAPACITY_WH: 0xDA,
  OUTPUT_STATE: 0xDB,
  PROTECTION: 0xDC,
  MODE: 0xDD,
  MODEL: 0xDE,
  SERIAL: 0xDF,
  FIRMWARE: 0xE0,
  BAUDRATE: 0xE1,
  DEVICE_ID: 0xE1,
  MAX_VOLTAGE: 0xE2,
  MAX_CURRENT: 0xE3,
  USB_STATUS: 0xE4,
  USB_CTRL: 0xE5,
  PULSER_CTRL: 0xE6,
  ALL: 0xFF
};

const UsbProtocolNames = [
  '5V / Standard',
  'QC 2.0',
  'QC 3.0',
  'FCP',
  'SCP',
  'PD Fixed',
  'PD PPS',
  'PE 1.1',
  'PE 2.0',
  'LVDC',
  'SFCP',
  'AFC'
];

const ProtectionCode = {
  OK: 0,
  OVP: 1, // Over Voltage Protection
  OCP: 2, // Over Current Protection
  OPP: 3, // Over Power Protection
  OTP: 4, // Over Temperature Protection
  LVP: 5, // Low Voltage Protection (欠压保护 - tripped on short-circuit voltage collapse)
  SCP: 5  // Short Circuit Protection alias
};

class IPS3608Protocol {
  /**
   * Helper: Convert float to 4 bytes Little-Endian
   */
  static floatToBytes(value) {
    const buffer = new ArrayBuffer(4);
    const view = new DataView(buffer);
    view.setFloat32(0, value, true); // Little endian
    return new Uint8Array(buffer);
  }

  /**
   * Helper: Convert 4 bytes Little-Endian to float
   */
  static bytesToFloat(bytes, offset = 0) {
    const buffer = new ArrayBuffer(4);
    const view = new DataView(buffer);
    for (let i = 0; i < 4; i++) {
      view.setUint8(i, bytes[offset + i]);
    }
    return view.getFloat32(0, true);
  }

  /**
   * Calculates frame checksum: (register + length + sum(data)) & 0xFF
   */
  static calculateChecksum(register, length, data) {
    let sum = register + length;
    for (let i = 0; i < data.length; i++) {
      sum += data[i];
    }
    return sum & 0xFF;
  }

  /**
   * Builds an outgoing 0xF1 command frame
   */
  static buildFrame(cmdType, register, data = new Uint8Array(0)) {
    const length = data.length;
    const checksum = this.calculateChecksum(register, length, data);
    const frame = new Uint8Array(5 + length);

    frame[0] = 0xF1;      // Header sync byte
    frame[1] = cmdType;   // Command type
    frame[2] = register;  // Target register
    frame[3] = length;    // Payload length
    frame.set(data, 4);   // Payload bytes
    frame[4 + length] = checksum; // Trailing checksum

    return frame;
  }

  /**
   * Command: Set Target Voltage (Float32)
   */
  static setVoltage(voltage) {
    const data = this.floatToBytes(voltage);
    return this.buildFrame(CmdType.WRITE_BYTE, Register.SET_VOLTAGE, data);
  }

  /**
   * Command: Set Target Current Limit (Float32)
   */
  static setCurrent(current) {
    const data = this.floatToBytes(current);
    return this.buildFrame(CmdType.WRITE_BYTE, Register.SET_CURRENT, data);
  }

  /**
   * Command: Set Output State (1 = ON, 0 = OFF)
   */
  static setOutput(enabled) {
    const data = new Uint8Array([enabled ? 1 : 0]);
    return this.buildFrame(CmdType.WRITE_BYTE, Register.OUTPUT_STATE, data);
  }

  /**
   * Command: Connect / Handshake packet (CMD_1: F1 C1 00 01 01 02)
   */
  static connectPacket() {
    return this.buildFrame(CmdType.CONNECT, 0x00, new Uint8Array([0x01]));
  }

  /**
   * Command: Disconnect / Unlock Front Panel (CMD_2: F1 C1 00 01 00 01)
   */
  static disconnectPacket() {
    return this.buildFrame(CmdType.CONNECT, 0x00, new Uint8Array([0x00]));
  }

  /**
   * Command: Device initialization sync (CMD_13: F1 B0 00 01 00 01)
   * Essential handshake required before querying Model, Firmware and Serial strings.
   */
  static initHandshake() {
    return new Uint8Array([0xF1, 0xB0, 0x00, 0x01, 0x00, 0x01]);
  }

  /**
   * Command: Poll Live Telemetry (12 Bytes: Voltage, Current, Power)
   */
  static queryLiveValues() {
    return this.buildFrame(CmdType.READ, Register.LIVE_VALUES, new Uint8Array([0x00]));
  }

  /**
   * Command: Poll Protection Status (Register 0xDC)
   */
  static queryProtection() {
    return this.buildFrame(CmdType.READ, Register.PROTECTION, new Uint8Array([0x00]));
  }

  /**
   * Command: Poll Full Device Status (Register 0xFF, ~140 Bytes all telemetry)
   */
  static queryAll() {
    return this.buildFrame(CmdType.READ, Register.ALL, new Uint8Array([0x00]));
  }

  /**
   * Command: Set OVP Threshold Limit (Float32, Register 0xD1)
   */
  static setOvpLimit(voltage) {
    return this.buildFrame(CmdType.WRITE_BYTE, Register.OVP_LIMIT, this.floatToBytes(voltage));
  }

  /**
   * Command: Set OCP Threshold Limit (Float32, Register 0xD2)
   */
  static setOcpLimit(current) {
    return this.buildFrame(CmdType.WRITE_BYTE, Register.OCP_LIMIT, this.floatToBytes(current));
  }

  /**
   * Command: Set OPP Threshold Limit (Float32, Register 0xD3)
   */
  static setOppLimit(power) {
    return this.buildFrame(CmdType.WRITE_BYTE, Register.OPP_LIMIT, this.floatToBytes(power));
  }

  /**
   * Command: Set OTP Threshold Limit (Float32, Register 0xD4)
   */
  static setOtpLimit(temperature) {
    return this.buildFrame(CmdType.WRITE_BYTE, Register.OTP_LIMIT, this.floatToBytes(temperature));
  }

  /**
   * Command: Set LVP Threshold Limit (Float32, Register 0xD5)
   */
  static setLvpLimit(voltage) {
    return this.buildFrame(CmdType.WRITE_BYTE, Register.LVP_LIMIT, this.floatToBytes(voltage));
  }

  /**
   * Command: Set Display Brightness (0..20, Register 0xD6)
   */
  static setBrightness(level) {
    const val = Math.max(0, Math.min(20, Math.round(Number(level) || 0)));
    return this.buildFrame(CmdType.WRITE_BYTE, Register.BRIGHTNESS, new Uint8Array([val]));
  }

  /**
   * Command: Set Buzzer / Volume Level (0..6, Register 0xD7)
   */
  static setBuzzer(level) {
    const val = Math.max(0, Math.min(6, Math.round(Number(level) || 0)));
    return this.buildFrame(CmdType.WRITE_BYTE, Register.BUZZER, new Uint8Array([val]));
  }

  /**
   * Command: Program Hardware Preset Slot M1..M6 (Registers 0xC5..0xD0)
   * Returns { vFrame, aFrame } to write both Voltage and Current for the slot.
   */
  static setDevicePreset(slot, voltage, current) {
    const s = Math.max(1, Math.min(6, Math.round(Number(slot) || 1)));
    const vReg = 0xC3 + (2 * s);
    const aReg = vReg + 1;
    return {
      vFrame: this.buildFrame(CmdType.WRITE_BYTE, vReg, this.floatToBytes(voltage)),
      aFrame: this.buildFrame(CmdType.WRITE_BYTE, aReg, this.floatToBytes(current))
    };
  }

  /**
   * Command: Reset / Clear Hardware Ah & Wh Capacity Accumulator (Register 0xD8 = 0x00, CMD_11)
   */
  static resetCapacity() {
    return this.buildFrame(CmdType.WRITE_BYTE, Register.METERING, new Uint8Array([0x00]));
  }

  /**
   * Command: Start Hardware Capacity Accumulator (Register 0xD8 = 0x01, CMD_10)
   */
  static startCapacity() {
    return this.buildFrame(CmdType.WRITE_BYTE, Register.METERING, new Uint8Array([0x01]));
  }

  /**
   * Command: Trigger Bootloader Mode for Firmware Upgrade (CMD_15: F1 C0 00 01 01 02)
   */
  static enterBootloader() {
    return this.buildFrame(CmdType.CONFIG, 0x00, new Uint8Array([0x01]));
  }

  /**
   * Command: Query Device Firmware Version String (Register 0xE0, CMD_6)
   */
  static queryFirmware() {
    return this.buildFrame(CmdType.READ, Register.FIRMWARE, new Uint8Array([0x00]));
  }

  /**
   * Command: Query Device Serial Number String (Register 0xDF, CMD_16)
   */
  static querySerial() {
    return this.buildFrame(CmdType.READ, Register.SERIAL, new Uint8Array([0x00]));
  }

  /**
   * Command: Query Device Model Name (Register 0xDE, CMD_4)
   */
  static queryModel() {
    return this.buildFrame(CmdType.READ, Register.MODEL, new Uint8Array([0x00]));
  }

  /**
   * Command: Query SW3518S USB-A / USB-C Fast-Charger Status (OpenFW Register 0xE4)
   */
  static queryUsbStatus() {
    return this.buildFrame(CmdType.READ, Register.USB_STATUS, new Uint8Array([0x00]));
  }

  /**
   * Command: Configure SW3518S USB-A / USB-C Mode & Max Current (OpenFW Register 0xE5)
   * mode: 0=AUTO 20V, 1=5V SAFE, 2=PD 9V, 3=PD 12V, 4=PD 20V
   * maxMa: 500..3000 mA
   */
  static setUsbConfig(mode, maxMa) {
    const m = Math.max(0, Math.min(4, Math.round(Number(mode) || 0)));
    const ma = Math.max(500, Math.min(3000, Math.round(Number(maxMa) || 3000)));
    return this.buildFrame(
      CmdType.WRITE_BYTE,
      Register.USB_CTRL,
      new Uint8Array([0x00, m, ma & 0xFF, (ma >> 8) & 0xFF])
    );
  }

  /**
   * Command: Trigger SW3518S USB-PD Hard Reset & PDO Renegotiation (OpenFW Register 0xE5)
   */
  static resetUsbPd() {
    return this.buildFrame(CmdType.WRITE_BYTE, Register.USB_CTRL, new Uint8Array([0x01, 0x00, 0x00, 0x00]));
  }

  /**
   * Command: Query Hardware Pulser Status (OpenFW Register 0xE6)
   */
  static queryPulserStatus() {
    return this.buildFrame(CmdType.READ, Register.PULSER_CTRL, new Uint8Array([0x00]));
  }

  /**
   * Command: Start (cmd=1), Stop (cmd=0), or Configure (cmd=2) Hardware Pulser (OpenFW Register 0xE6)
   */
  static setPulserControl({
    cmd = 0,
    waveform = 'ramp',
    voltage = 1.0,
    current = 1.5,
    riseSec = 1.5,
    fallSec = 1.5,
    cycles = 0,
    autoOff = true,
    beep = true
  } = {}) {
    const c = Math.max(0, Math.min(2, Math.round(Number(cmd) || 0)));
    const wf = waveform === 'square' ? 1 : 0;
    const flags = (autoOff ? 1 : 0) | (beep ? 2 : 0);
    const vMv = Math.max(0, Math.min(36000, Math.round((Number(voltage) || 0) * 1000)));
    const aMa = Math.max(0, Math.min(8200, Math.round((Number(current) || 0) * 1000)));
    const riseMs = Math.max(200, Math.min(60000, Math.round((Number(riseSec) || 1.5) * 1000)));
    const fallMs = Math.max(200, Math.min(60000, Math.round((Number(fallSec) || 1.5) * 1000)));
    const cyc = Math.max(0, Math.min(999, Math.round(Number(cycles) || 0)));
    return this.buildFrame(
      CmdType.WRITE_BYTE,
      Register.PULSER_CTRL,
      new Uint8Array([
        c, wf, flags, 0x00,
        vMv & 0xFF, (vMv >> 8) & 0xFF,
        aMa & 0xFF, (aMa >> 8) & 0xFF,
        riseMs & 0xFF, (riseMs >> 8) & 0xFF,
        fallMs & 0xFF, (fallMs >> 8) & 0xFF,
        cyc & 0xFF, (cyc >> 8) & 0xFF,
        0x00, 0x00
      ])
    );
  }

  /**
   * Parses an incoming response buffer (looks for 0xF0 sync byte)
   */
  static parseStream(buffer) {
    const results = [];
    let i = 0;

    while (i < buffer.length) {
      if (buffer[i] === 0xF0 || buffer[i] === 0xF1) {
        // Need at least 5 bytes for header + length + checksum
        if (i + 4 >= buffer.length) break;

        const cmdType = buffer[i + 1];
        const register = buffer[i + 2];
        const length = buffer[i + 3];

        const totalPacketLen = 5 + length;
        if (i + totalPacketLen > buffer.length) break; // Incomplete packet, wait for next chunk

        const data = buffer.slice(i + 4, i + 4 + length);
        const expectedChecksum = buffer[i + 4 + length];
        const actualChecksum = this.calculateChecksum(register, length, data);

        if (actualChecksum === expectedChecksum) {
          results.push({
            cmdType,
            register,
            length,
            data
          });
          i += totalPacketLen;
          continue;
        }
      }
      i++;
    }

    return {
      frames: results,
      remainingBuffer: buffer.slice(i)
    };
  }

  /**
   * Decodes a live telemetry frame (Register.LIVE_VALUES or general status)
   */
  static decodeTelemetry(frame) {
    const telemetry = {};

    if (frame.register === Register.INPUT_VOLTAGE && frame.data.length >= 4) {
      telemetry.inputVoltage = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.LIVE_VALUES && frame.data.length >= 12) {
      telemetry.voltage = this.bytesToFloat(frame.data, 0);
      telemetry.current = this.bytesToFloat(frame.data, 4);
      telemetry.power = this.bytesToFloat(frame.data, 8);
    } else if (frame.register === Register.TEMPERATURE && frame.data.length >= 4) {
      telemetry.temperature = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.BRIGHTNESS && frame.data.length >= 1) {
      telemetry.brightness = frame.data[0];
    } else if (frame.register === Register.BUZZER && frame.data.length >= 1) {
      telemetry.buzzer = frame.data[0];
    } else if (frame.register === Register.METERING && frame.data.length >= 1) {
      telemetry.meteringOn = frame.data[0] === 1;
    } else if (frame.register === Register.MAX_VOLTAGE && frame.data.length >= 4) {
      telemetry.maxVoltage = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.MAX_CURRENT && frame.data.length >= 4) {
      telemetry.maxCurrent = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.OUTPUT_STATE && frame.data.length >= 1) {
      telemetry.outputOn = frame.data[0] === 1;
    } else if (frame.register === Register.MODE && frame.data.length >= 1) {
      telemetry.mode = frame.data[0] === 1 ? 'CV' : 'CC';
    } else if (frame.register === Register.MODEL && frame.data.length >= 1) {
      telemetry.model = String.fromCharCode.apply(null, frame.data).replace(/\0/g, '').trim();
    } else if (frame.register === Register.FIRMWARE && frame.data.length >= 1) {
      telemetry.firmware = String.fromCharCode.apply(null, frame.data).replace(/\0/g, '').trim();
    } else if (frame.register === Register.SERIAL && frame.data.length >= 1) {
      telemetry.serial = String.fromCharCode.apply(null, frame.data).replace(/\0/g, '').trim();
    } else if (frame.register === Register.USB_STATUS && frame.data.length >= 14) {
      const d = frame.data;
      const detected = d[0] !== 0;
      const portMask = d[1];
      const protocolCode = d[2];
      const pdVersion = d[3];
      const voutMv = d[4] | (d[5] << 8);
      const icMa = d[6] | (d[7] << 8);
      const iaMa = d[8] | (d[9] << 8);
      const mode = d[10];
      const maxCurrentMa = d[11] | (d[12] << 8);
      const icVersion = d[13];
      telemetry.usbCharger = {
        detected,
        portC: (portMask & 0x01) !== 0,
        portA: (portMask & 0x02) !== 0,
        protocolCode,
        protocolName: UsbProtocolNames[protocolCode] || '5V / Standard',
        pdVersion,
        voltage: voutMv / 1000,
        currentC: icMa / 1000,
        currentA: iaMa / 1000,
        power: (voutMv * (icMa + iaMa)) / 1000000,
        mode,
        maxCurrentMa,
        icVersion
      };
    } else if (frame.register === Register.PULSER_CTRL && frame.data.length >= 16) {
      const running = frame.data[0] !== 0;
      const waveform = frame.data[1] !== 0 ? 'square' : 'ramp';
      const flags = frame.data[2];
      const phaseOn = frame.data[3] !== 0;
      const vMv = frame.data[4] | (frame.data[5] << 8);
      const aMa = frame.data[6] | (frame.data[7] << 8);
      const riseMs = frame.data[8] | (frame.data[9] << 8);
      const fallMs = frame.data[10] | (frame.data[11] << 8);
      const cycles = frame.data[12] | (frame.data[13] << 8);
      const currentCycle = frame.data[14] | (frame.data[15] << 8);
      telemetry.pulser = {
        running,
        waveform,
        autoOff: (flags & 0x01) !== 0,
        beep: (flags & 0x02) !== 0,
        phaseOn,
        voltage: vMv / 1000,
        current: aMa / 1000,
        riseSec: riseMs / 1000,
        fallSec: fallMs / 1000,
        cycles,
        currentCycle
      };
    } else if (frame.register === Register.OVP_LIMIT && frame.data.length >= 4) {
      telemetry.ovpLimit = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.OCP_LIMIT && frame.data.length >= 4) {
      telemetry.ocpLimit = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.OPP_LIMIT && frame.data.length >= 4) {
      telemetry.oppLimit = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.OTP_LIMIT && frame.data.length >= 4) {
      telemetry.otpLimit = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.LVP_LIMIT && frame.data.length >= 4) {
      telemetry.lvpLimit = this.bytesToFloat(frame.data, 0);
    } else if (frame.register === Register.PROTECTION && frame.data.length >= 1) {
      const p = frame.data[0];
      const isLvpScp = p === ProtectionCode.LVP || p === 5 || (p & 0x10) !== 0;
      telemetry.protection = {
        code: p,
        ovp: p === ProtectionCode.OVP || ((p & 0x01) !== 0 && p !== 5 && p !== 3),
        ocp: p === ProtectionCode.OCP || (p & 0x02) !== 0,
        opp: p === ProtectionCode.OPP || (p & 0x04) !== 0,
        otp: p === ProtectionCode.OTP || (p & 0x08) !== 0,
        lvp: isLvpScp,
        scp: isLvpScp
      };
    } else if (frame.register === Register.ALL && frame.data.length >= 28) {
      // Register 0xFF full status frame
      telemetry.inputVoltage = this.bytesToFloat(frame.data, 0);
      telemetry.targetVoltage = this.bytesToFloat(frame.data, 4);
      telemetry.targetCurrent = this.bytesToFloat(frame.data, 8);
      telemetry.voltage = this.bytesToFloat(frame.data, 12);
      telemetry.current = this.bytesToFloat(frame.data, 16);
      telemetry.power = this.bytesToFloat(frame.data, 20);
      telemetry.temperature = this.bytesToFloat(frame.data, 24);

      // Hardware Preset Slots M1..M6 (offsets 28..75)
      if (frame.data.length >= 76) {
        const presets = [];
        for (let s = 1; s <= 6; s++) {
          const vOffset = 28 + (s - 1) * 8;
          presets.push({
            slot: s,
            voltage: this.bytesToFloat(frame.data, vOffset),
            current: this.bytesToFloat(frame.data, vOffset + 4)
          });
        }
        telemetry.presets = presets;
      }

      // Hardware protection limits (offsets 76..95: OVP, OCP, OPP, OTP, LVP)
      if (frame.data.length >= 96) {
        telemetry.ovpLimit = this.bytesToFloat(frame.data, 76);
        telemetry.ocpLimit = this.bytesToFloat(frame.data, 80);
        telemetry.oppLimit = this.bytesToFloat(frame.data, 84);
        telemetry.otpLimit = this.bytesToFloat(frame.data, 88);
        telemetry.lvpLimit = this.bytesToFloat(frame.data, 92);
      }

      // Display Brightness (96), Buzzer Volume (97), Metering Active (98)
      if (frame.data.length >= 99) {
        telemetry.brightness = frame.data[96];
        telemetry.buzzer = frame.data[97];
        telemetry.meteringOn = frame.data[98] === 1;
      }

      if (frame.data.length >= 107) {
        telemetry.capacityAh = this.bytesToFloat(frame.data, 99);
        telemetry.energyWh = this.bytesToFloat(frame.data, 103);
      }

      if (frame.data.length >= 110) {
        telemetry.outputOn = frame.data[107] === 1;
        const p = frame.data[108]; // Offset 108: Protection status (0=OK, 1=OVP, 2=OCP, 3=OPP, 4=OTP, 5=LVP/SCP)
        telemetry.mode = frame.data[109] === 1 ? 'CV' : 'CC'; // Offset 109: Mode (1=CV, 0=CC)
        const isLvpScp = p === ProtectionCode.LVP || p === 5 || (p & 0x10) !== 0;
        telemetry.protection = {
          code: p,
          ovp: p === ProtectionCode.OVP || ((p & 0x01) !== 0 && p !== 5 && p !== 3),
          ocp: p === ProtectionCode.OCP || (p & 0x02) !== 0,
          opp: p === ProtectionCode.OPP || (p & 0x04) !== 0,
          otp: p === ProtectionCode.OTP || (p & 0x08) !== 0,
          lvp: isLvpScp,
          scp: isLvpScp
        };
      }

      if (frame.data.length >= 119) {
        telemetry.maxVoltage = this.bytesToFloat(frame.data, 111);
        telemetry.maxCurrent = this.bytesToFloat(frame.data, 115);
      }

      // Hardware maximum bounds for protection limits (offsets 119..138)
      if (frame.data.length >= 139) {
        telemetry.maxLimits = {
          ovp: this.bytesToFloat(frame.data, 119),
          ocp: this.bytesToFloat(frame.data, 123),
          opp: this.bytesToFloat(frame.data, 127),
          otp: this.bytesToFloat(frame.data, 131),
          lvp: this.bytesToFloat(frame.data, 135)
        };
      }
    }

    return telemetry;
  }
}

if (typeof module !== 'undefined' && module.exports) {
  module.exports = { CmdType, Register, ProtectionCode, UsbProtocolNames, IPS3608Protocol };
}
