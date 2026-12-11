#!/usr/bin/env node
// Runs a test executable with a plain-HTTP origin available.
//   node harness/http-run.mjs <scenario> <test-executable> [args...]
// The executable receives ZEYQEN_PROBE_PORT and ZEYQEN_PROBE_SCENARIO.

import { spawn } from 'node:child_process';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { expectedChunk, makeBlock } from './lib/content.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));

// Expected content for the default harness file size, computed by the same
// generator the origin serves.
const SIZE = 8 * 1024 * 1024;
const EXPECTED = expectedChunk(0, SIZE, makeBlock());
const EXPECTED_SHA256 = crypto.createHash('sha256').update(EXPECTED).digest('hex');
const EXPECTED_FILE = path.join(process.env.TEMP ?? '.', `zeyqen-expected-${process.pid}.bin`);
fs.writeFileSync(EXPECTED_FILE, EXPECTED);
const [scenario, executable, ...args] = process.argv.slice(2);
if (!scenario || !executable) {
    console.error('usage: node harness/http-run.mjs <scenario> <test-executable> [args...]');
    process.exit(2);
}

const requestLog = path.join(process.env.TEMP ?? '.', `zeyqen-http-run-${process.pid}.jsonl`);
const origin = spawn(
    process.execPath,
    [
        path.join(HERE, 'origin.mjs'),
        '--port', '0',
        '--scenario', scenario,
        '--size', '8MiB',
        '--log', requestLog,
    ],
    { stdio: ['ignore', 'pipe', 'inherit'] },
);

let finished = false;
function stop(code) {
    if (finished) return;
    finished = true;
    origin.kill();
    process.exit(code);
}

let buffer = '';
origin.stdout.setEncoding('utf8');
origin.stdout.on('data', (data) => {
    buffer += data;
    const match = /ZEYQEN_HARNESS_LISTENING (\d+)/.exec(buffer);
    if (!match) return;
    origin.stdout.destroy();

    const child = spawn(executable, args, {
        stdio: 'inherit',
        env: {
            ...process.env,
            ZEYQEN_PROBE_PORT: match[1],
            ZEYQEN_PROBE_SCENARIO: scenario,
            ZEYQEN_EXPECTED_SHA256: EXPECTED_SHA256,
            ZEYQEN_EXPECTED_FILE: EXPECTED_FILE,
        },
    });
    child.on('exit', (code) => stop(code ?? 1));
});

origin.on('exit', (code) => {
    if (!finished) {
        console.error(`origin exited early (${code})`);
        stop(1);
    }
});
