const { describe, it } = require('node:test');
const assert = require('node:assert/strict');

const { generateSweepSteps, normalizeSequenceSteps, generatePulseSteps } = require('../src/renderer/automation');

describe('IPS3608Automation Sweep & Sequencer', () => {
  it('generates ascending voltage sweep steps and includes final stop step', () => {
    const steps = generateSweepSteps({
      mode: 'voltage',
      fixedValue: 2.0,
      start: 1.0,
      stop: 5.5,
      step: 2.0,
      dwellSec: 1.5
    });

    assert.deepEqual(
      steps.map((s) => ({ v: s.voltage, a: s.current, ms: s.dwellMs })),
      [
        { v: 1.0, a: 2.0, ms: 1500 },
        { v: 3.0, a: 2.0, ms: 1500 },
        { v: 5.0, a: 2.0, ms: 1500 },
        { v: 5.5, a: 2.0, ms: 1500 }
      ]
    );
  });

  it('generates descending current sweep steps clamped to hardware limits', () => {
    const steps = generateSweepSteps({
      mode: 'current',
      fixedValue: 50.0,
      start: 10.0,
      stop: 2.0,
      step: 2.0,
      dwellSec: 0.1,
      maxV: 36.0,
      maxA: 8.2
    });

    assert.equal(steps[0].voltage, 36.0);
    assert.equal(steps[0].current, 8.2);
    assert.equal(steps[0].dwellMs, 200);
    assert.equal(steps[steps.length - 1].current, 2.0);
  });

  it('returns empty array for invalid sweep step or non-finite inputs', () => {
    assert.deepEqual(generateSweepSteps({ step: 0 }), []);
    assert.deepEqual(generateSweepSteps({ step: -1 }), []);
    assert.deepEqual(generateSweepSteps({ start: 'abc' }), []);
  });

  it('normalizes sequence rows and cycle counts', () => {
    const res = normalizeSequenceSteps(
      [
        { voltage: 5.0, current: 1.5, dwellSec: 0.05 },
        { voltage: 40.0, current: 12.0, dwellSec: 3.0 },
        { voltage: 'bad', current: 1.0, dwellSec: 1.0 }
      ],
      { maxV: 36.0, maxA: 8.2, cycles: 0 }
    );

    assert.equal(res.cycles, 0);
    assert.equal(res.steps.length, 2);
    assert.deepEqual(res.steps[0], { index: 0, voltage: 5.0, current: 1.5, dwellMs: 200 });
    assert.deepEqual(res.steps[1], { index: 1, voltage: 36.0, current: 8.2, dwellMs: 3000 });
  });

  it('generates ramp pulse steps with proportional rise/fall and trough off-step', () => {
    const res = generatePulseSteps({
      waveform: 'ramp',
      voltage: 2.0,
      current: 1.0,
      riseSec: 0.6,
      fallSec: 0.6,
      cycles: 5,
      tickMs: 200
    });

    assert.equal(res.cycles, 5);
    assert.equal(res.steps.length, 6);
    assert.deepEqual(res.steps[0], { index: 0, voltage: 0.667, current: 0.333, dwellMs: 200, outputOn: true });
    assert.deepEqual(res.steps[2], { index: 2, voltage: 2.0, current: 1.0, dwellMs: 200, outputOn: true });
    assert.deepEqual(res.steps[4], { index: 4, voltage: 0.667, current: 0.333, dwellMs: 200, outputOn: true });
    assert.deepEqual(res.steps[5], { index: 5, voltage: 0, current: 0, dwellMs: 200, outputOn: false });
  });

  it('generates square pulse ON/OFF steps and clamps to hardware limits', () => {
    const res = generatePulseSteps({
      waveform: 'square',
      voltage: 50.0,
      current: 12.0,
      riseSec: 0.1,
      fallSec: 2.0,
      cycles: 0,
      maxV: 36.0,
      maxA: 8.2
    });

    assert.equal(res.cycles, 0);
    assert.deepEqual(res.steps, [
      { index: 0, voltage: 36.0, current: 8.2, dwellMs: 200, outputOn: true },
      { index: 1, voltage: 36.0, current: 8.2, dwellMs: 2000, outputOn: false }
    ]);
  });

  it('returns empty pulse steps for invalid parameters', () => {
    assert.deepEqual(generatePulseSteps({ voltage: 0, current: 0 }), { steps: [], cycles: 0 });
    assert.deepEqual(generatePulseSteps({ riseSec: 0 }), { steps: [], cycles: 0 });
    assert.deepEqual(generatePulseSteps({ fallSec: -1 }), { steps: [], cycles: 0 });
    assert.deepEqual(generatePulseSteps({ voltage: 'bad' }), { steps: [], cycles: 0 });
  });
});
