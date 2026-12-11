import { spawn } from 'node:child_process';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
export const HARNESS = path.resolve(HERE, '..');

export function startOrigin({ scenario, size, throttle, requestLog, port = 0 }) {
    const args = [
        path.join(HARNESS, 'origin.mjs'),
        '--port',
        String(port),
        '--scenario',
        scenario,
        '--size',
        String(size),
        '--log',
        requestLog,
    ];
    if (throttle) args.push('--throttle', String(throttle));
    const child = spawn(process.execPath, args, { stdio: ['ignore', 'pipe', 'inherit'] });
    return new Promise((resolve, reject) => {
        let buffer = '';
        child.stdout.setEncoding('utf8');
        child.stdout.on('data', (data) => {
            buffer += data;
            const match = /ZEYQEN_HARNESS_LISTENING (\d+)/.exec(buffer);
            if (match) resolve({ child, port: Number(match[1]) });
        });
        child.on('exit', (code) => reject(new Error(`origin exited early (${code})`)));
    });
}

export function stopOrigin(child) {
    return new Promise((resolve) => {
        if (child.exitCode !== null) return resolve();
        child.once('exit', () => resolve());
        child.kill();
    });
}
