#!/usr/bin/env node
// Re-runs the documented harness calibration and checks it against tolerance.
// This is a harness measurement, not a ZEYQEN performance result.

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { HARNESS } from './lib/origin-process.mjs';

const REFERENCE = { singleMs: 15890, fourMs: 3850, ratio: 4.12, waste: 1.0 };
const TOLERANCE = { duration: 0.15, ratio: 0.15, waste: 0.001 };

function run(connections, out) {
    const args = [
        path.join(HARNESS, 'driver', 'run.mjs'),
        '--scenario', 'S02',
        '--size', '8MiB',
        '--connections', String(connections),
        '--throttle', '524288',
        '--calibration',
        '--out', out,
    ];
    const result = spawnSync(process.execPath, args, { stdio: 'inherit' });
    if (result.status !== 0) throw new Error(`calibration run failed for ${connections} connection(s)`);
    return JSON.parse(fs.readFileSync(out, 'utf8'));
}

function within(measured, reference, tolerance) {
    return Math.abs(measured - reference) / reference <= tolerance;
}

const single = run(1, path.join(HARNESS, 'calibration', 'calibration-1c.json'));
const four = run(4, path.join(HARNESS, 'calibration', 'calibration-4c.json'));
const singleMs = single.perDownload[0].wallMs;
const fourMs = four.perDownload[0].wallMs;
const ratio = singleMs / fourMs;
const waste = Math.max(single.aggregate.wasteRatio, four.aggregate.wasteRatio);

const checks = {
    singleDuration: within(singleMs, REFERENCE.singleMs, TOLERANCE.duration),
    fourDuration: within(fourMs, REFERENCE.fourMs, TOLERANCE.duration),
    speedupRatio: within(ratio, REFERENCE.ratio, TOLERANCE.ratio),
    wasteRatio: Math.abs(waste - REFERENCE.waste) <= TOLERANCE.waste,
};
const pass = Object.values(checks).every(Boolean);

const summary = {
    schema: 1,
    label: 'harness calibration',
    note: 'Harness measurement only. Not a ZEYQEN performance result.',
    generatedAt: new Date().toISOString(),
    reference: REFERENCE,
    tolerance: TOLERANCE,
    measured: {
        singleMs,
        fourMs,
        ratio: Number(ratio.toFixed(3)),
        wasteRatio: waste,
    },
    checks,
    pass,
};
const summaryPath = path.join(HARNESS, 'calibration', 'summary.json');
fs.writeFileSync(summaryPath, JSON.stringify(summary, null, 2) + '\n');
console.log(JSON.stringify(summary, null, 2));
console.log(`summary: ${summaryPath}`);
process.exitCode = pass ? 0 : 1;
