(function (root) {
  'use strict';

  function clamp(val, min, max) {
    const num = Number(val);
    if (!Number.isFinite(num)) return min;
    return Math.max(min, Math.min(max, num));
  }

  function round3(val) {
    return Math.round(val * 1000) / 1000;
  }

  function generateSweepSteps({
    mode = 'voltage',
    fixedValue = 1.0,
    start = 1.0,
    stop = 10.0,
    step = 1.0,
    dwellSec = 1.0,
    maxV = 36.0,
    maxA = 8.2,
    maxSteps = 500
  } = {}) {
    const cleanMode = mode === 'current' ? 'current' : 'voltage';
    const rawStart = Number(start);
    const rawStop = Number(stop);
    const rawStep = Number(step);
    const rawFixed = Number(fixedValue);
    const rawDwell = Number(dwellSec);

    if (
      !Number.isFinite(rawStart) ||
      !Number.isFinite(rawStop) ||
      !Number.isFinite(rawStep) ||
      rawStep <= 0 ||
      !Number.isFinite(rawFixed) ||
      !Number.isFinite(rawDwell)
    ) {
      return [];
    }

    const limitSweep = cleanMode === 'voltage' ? maxV : maxA;
    const limitFixed = cleanMode === 'voltage' ? maxA : maxV;

    const clampedStart = clamp(rawStart, 0, limitSweep);
    const clampedStop = clamp(rawStop, 0, limitSweep);
    const clampedFixed = round3(clamp(rawFixed, 0, limitFixed));
    const dwellMs = Math.max(200, Math.round(rawDwell * 1000));

    const dir = clampedStart <= clampedStop ? 1 : -1;
    const steps = [];
    const eps = 1e-6;

    for (let i = 0; i < maxSteps; i++) {
      const val = clampedStart + dir * i * rawStep;
      if ((dir > 0 && val > clampedStop + eps) || (dir < 0 && val < clampedStop - eps)) {
        break;
      }
      const clampedVal = round3(clamp(val, 0, limitSweep));
      steps.push({
        index: steps.length,
        voltage: cleanMode === 'voltage' ? clampedVal : clampedFixed,
        current: cleanMode === 'current' ? clampedVal : clampedFixed,
        dwellMs
      });
    }

    if (steps.length > 0 && steps.length < maxSteps) {
      const last = steps[steps.length - 1];
      const lastVal = cleanMode === 'voltage' ? last.voltage : last.current;
      const targetStop = round3(clampedStop);
      if (Math.abs(lastVal - targetStop) > 1e-3) {
        steps.push({
          index: steps.length,
          voltage: cleanMode === 'voltage' ? targetStop : clampedFixed,
          current: cleanMode === 'current' ? targetStop : clampedFixed,
          dwellMs
        });
      }
    }

    return steps;
  }

  function normalizeSequenceSteps(rows, { maxV = 36.0, maxA = 8.2, cycles = 1 } = {}) {
    const steps = [];
    if (Array.isArray(rows)) {
      for (const row of rows) {
        if (!row) continue;
        const v = Number(row.voltage);
        const a = Number(row.current);
        if (!Number.isFinite(v) || !Number.isFinite(a)) continue;
        const dwellRaw = Number(row.dwellSec);
        const dwellMs = Math.max(200, Math.round((Number.isFinite(dwellRaw) && dwellRaw > 0 ? dwellRaw : 1) * 1000));
        steps.push({
          index: steps.length,
          voltage: round3(clamp(v, 0, maxV)),
          current: round3(clamp(a, 0, maxA)),
          dwellMs
        });
      }
    }

    const rawCycles = Number(cycles);
    const cleanCycles = Number.isFinite(rawCycles)
      ? Math.max(0, Math.min(999, Math.round(rawCycles)))
      : 1;

    return { steps, cycles: cleanCycles };
  }

  function generatePulseSteps({
    waveform = 'ramp',
    voltage = 1.0,
    current = 1.5,
    riseSec = 1.5,
    fallSec = 1.5,
    cycles = 0,
    maxV = 36.0,
    maxA = 8.2,
    tickMs = 200
  } = {}) {
    const cleanWave = waveform === 'square' ? 'square' : 'ramp';
    const rawV = Number(voltage);
    const rawA = Number(current);
    const rawRise = Number(riseSec);
    const rawFall = Number(fallSec);
    const rawCycles = Number(cycles);
    const rawTick = Number(tickMs);

    if (
      !Number.isFinite(rawV) ||
      !Number.isFinite(rawA) ||
      rawV < 0 ||
      rawA < 0 ||
      (rawV <= 0 && rawA <= 0) ||
      !Number.isFinite(rawRise) ||
      rawRise <= 0 ||
      !Number.isFinite(rawFall) ||
      rawFall <= 0
    ) {
      return { steps: [], cycles: 0 };
    }

    const clampedV = round3(clamp(rawV, 0, maxV));
    const clampedA = round3(clamp(rawA, 0, maxA));
    const cleanCycles = Number.isFinite(rawCycles)
      ? Math.max(0, Math.min(999, Math.round(rawCycles)))
      : 0;
    const riseMs = Math.max(200, Math.round(rawRise * 1000));
    const fallMs = Math.max(200, Math.round(rawFall * 1000));
    const cleanTick = Math.max(200, Number.isFinite(rawTick) ? Math.round(rawTick) : 200);

    if (cleanWave === 'square') {
      return {
        cycles: cleanCycles,
        steps: [
          { index: 0, voltage: clampedV, current: clampedA, dwellMs: riseMs, outputOn: true },
          { index: 1, voltage: clampedV, current: clampedA, dwellMs: fallMs, outputOn: false }
        ]
      };
    }

    const upCount = Math.max(1, Math.min(50, Math.round(riseMs / cleanTick)));
    const upDwell = Math.max(200, Math.round(riseMs / upCount));
    const downCount = Math.max(1, Math.min(50, Math.round(fallMs / cleanTick)));
    const downDwell = Math.max(200, Math.round(fallMs / downCount));

    const steps = [];
    for (let i = 1; i <= upCount; i++) {
      const frac = i / upCount;
      steps.push({
        index: steps.length,
        voltage: round3(clampedV * frac),
        current: round3(clampedA * frac),
        dwellMs: upDwell,
        outputOn: true
      });
    }

    for (let i = 1; i <= downCount; i++) {
      const frac = (downCount - i) / downCount;
      if (frac === 0) {
        steps.push({
          index: steps.length,
          voltage: 0,
          current: 0,
          dwellMs: downDwell,
          outputOn: false
        });
      } else {
        steps.push({
          index: steps.length,
          voltage: round3(clampedV * frac),
          current: round3(clampedA * frac),
          dwellMs: downDwell,
          outputOn: true
        });
      }
    }

    return { steps, cycles: cleanCycles };
  }

  const api = {
    clamp,
    generateSweepSteps,
    normalizeSequenceSteps,
    generatePulseSteps
  };

  if (typeof module !== 'undefined' && module.exports) {
    module.exports = api;
  }
  if (root) {
    root.IPS3608Automation = api;
  }
})(typeof window !== 'undefined' ? window : globalThis);
