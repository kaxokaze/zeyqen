#!/usr/bin/env node
// Runs a test executable with a plain-HTTP origin available.
//   node harness/http-run.mjs <scenario> <test-executable> [args...]
// The executable receives ZEYQEN_PROBE_PORT and ZEYQEN_PROBE_SCENARIO.

import { spawn } from 'node:child_process';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const [scenario, executable, ...args] = process.argv.slice(2);
if (!scenario || !executable) {
    console.error('usage: node harness/http-run.mjs <scenario> <test-executable> [args...]');
    process.exit(2);
}

const origin = spawn(
    process.execPath,
    [path.join(HERE, 'origin.mjs'), '--port', '0', '--scenario', scenario, '--size', '8MiB'],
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
