#!/usr/bin/env node
// Harness control: start | stop | status | reset | inspect.
// Keeps a background origin running between commands for manual testing.

import { spawn } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { HARNESS } from './lib/origin-process.mjs';
import { parseArgs, sleep } from './lib/util.mjs';

const RUN_DIR = path.join(HARNESS, '.run');
const STATE_PATH = path.join(RUN_DIR, 'state.json');
const LOG_DIR = path.join(HARNESS, 'logs');
const RESULTS_DIR = path.join(HARNESS, 'results');

function readState() {
    if (!fs.existsSync(STATE_PATH)) return null;
    return JSON.parse(fs.readFileSync(STATE_PATH, 'utf8'));
}

function alive(pid) {
    try {
        process.kill(pid, 0);
        return true;
    } catch {
        return false;
    }
}

async function start(opts) {
    const existing = readState();
    if (existing) {
        if (alive(existing.pid)) throw new Error('harness already running; run stop first');
        fs.rmSync(STATE_PATH, { force: true });
    }
    const scenario = opts.scenario ?? 'S01';
    const log = path.join(LOG_DIR, 'requests.jsonl');
    fs.mkdirSync(RUN_DIR, { recursive: true });
    fs.mkdirSync(LOG_DIR, { recursive: true });
    const child = spawn(
        process.execPath,
        [path.join(HARNESS, 'origin.mjs'), '--port', '0', '--scenario', scenario, '--log', log],
        { detached: true, stdio: ['ignore', 'pipe', 'ignore'] },
    );
    const port = await new Promise((resolve, reject) => {
        const timer = setTimeout(() => reject(new Error('origin did not start in 5 s')), 5000);
        let buffer = '';
        child.stdout.setEncoding('utf8');
        child.stdout.on('data', (data) => {
            buffer += data;
            const match = /ZEYQEN_HARNESS_LISTENING (\d+)/.exec(buffer);
            if (match) {
                clearTimeout(timer);
                resolve(Number(match[1]));
            }
        });
        child.on('exit', (code) => {
            clearTimeout(timer);
            reject(new Error(`origin exited early (${code})`));
        });
    });
    // The child writes nothing else to stdout once it is listening (request
    // logs go to its log file), so close the pipe and detach it.
    child.stdout.destroy();
    child.unref();
    fs.writeFileSync(
        STATE_PATH,
        JSON.stringify(
            { pid: child.pid, port, scenario, log, startedAt: new Date().toISOString() },
            null,
            2,
        ) + '\n',
    );
    console.log(`started origin pid=${child.pid} port=${port} scenario=${scenario}`);
}

async function stop() {
    const state = readState();
    if (!state) {
        console.log('harness not running');
        return;
    }
    if (alive(state.pid)) {
        process.kill(state.pid);
        for (let i = 0; i < 50 && alive(state.pid); i++) await sleep(100);
    }
    fs.rmSync(STATE_PATH, { force: true });
    console.log(`stopped origin pid=${state.pid}`);
}

function status() {
    const state = readState();
    if (!state) {
        console.log('harness not running');
        return;
    }
    console.log(
        `pid=${state.pid} alive=${alive(state.pid)} port=${state.port} scenario=${state.scenario} started=${state.startedAt}`,
    );
}

function reset() {
    for (const dir of [RESULTS_DIR, LOG_DIR]) {
        if (!fs.existsSync(dir)) continue;
        for (const entry of fs.readdirSync(dir)) {
            if (entry === '.gitkeep') continue;
            fs.rmSync(path.join(dir, entry), { recursive: true, force: true });
        }
    }
    console.log('cleared harness results and logs');
}

function inspect(opts) {
    const state = readState();
    const log = state?.log ?? path.join(LOG_DIR, 'requests.jsonl');
    if (!fs.existsSync(log)) {
        console.log(`no request log at ${log}`);
        return;
    }
    const limit = Number(opts.lines ?? 20);
    const lines = fs.readFileSync(log, 'utf8').trimEnd().split('\n');
    console.log(lines.slice(-limit).join('\n'));
}

async function main() {
    const [command, ...rest] = process.argv.slice(2);
    const opts = parseArgs(rest);
    switch (command) {
        case 'start':
            await start(opts);
            break;
        case 'stop':
            await stop();
            break;
        case 'status':
            status();
            break;
        case 'reset':
            reset();
            break;
        case 'inspect':
            inspect(opts);
            break;
        default:
            console.error('usage: node harness/ctl.mjs start|stop|status|reset|inspect [options]');
            process.exit(2);
    }
}

main().catch((error) => {
    console.error(error.stack ?? error);
    process.exit(1);
});
