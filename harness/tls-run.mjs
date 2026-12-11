#!/usr/bin/env node
// Runs a test executable with a TLS origin available on ZEYQEN_TLS_PORT.
//   node harness/tls-run.mjs <test-executable> [args...]

import { spawn } from 'node:child_process';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const [executable, ...args] = process.argv.slice(2);
if (!executable) {
    console.error('usage: node harness/tls-run.mjs <test-executable> [args...]');
    process.exit(2);
}

const origin = spawn(process.execPath, [path.join(HERE, 'tls-origin.mjs')], {
    stdio: ['ignore', 'pipe', 'inherit'],
});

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
    const match = /ZEYQEN_TLS_LISTENING (\d+)/.exec(buffer);
    if (!match) return;
    origin.stdout.destroy();

    const child = spawn(executable, args, {
        stdio: 'inherit',
        env: { ...process.env, ZEYQEN_TLS_PORT: match[1] },
    });
    child.on('exit', (code) => stop(code ?? 1));
});

origin.on('exit', (code) => {
    if (!finished) {
        console.error(`tls origin exited early (${code})`);
        stop(1);
    }
});
