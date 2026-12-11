#!/usr/bin/env node
// Deterministic local HTTP origin for ZEYQEN integration and performance tests.
// No runtime dependencies. Behaviour is selected by scenario ID from scenarios.json.

import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { once } from 'node:events';
import { expectedChunk, makeBlock } from './lib/content.mjs';
import { parseArgs, parseSize, sleep } from './lib/util.mjs';

const SCENARIOS = JSON.parse(fs.readFileSync(new URL('./scenarios.json', import.meta.url), 'utf8'));
const FIXED_LAST_MODIFIED = new Date('2026-01-01T00:00:00Z');

class Pacer {
    constructor(bytesPerSecond) {
        this.rate = bytesPerSecond > 0 ? bytesPerSecond : 0;
        this.start = 0;
        this.sent = 0;
    }

    async take(n) {
        if (!this.rate) return;
        if (!this.start) this.start = performance.now();
        this.sent += n;
        const target = this.start + (this.sent / this.rate) * 1000;
        const wait = target - performance.now();
        if (wait > 0) await sleep(wait);
    }
}

function parseRangeHeader(value, size) {
    if (!value) return null;
    const match = /^bytes=(\d*)-(\d*)$/.exec(value.trim());
    if (!match) return 'invalid';
    const [, first, last] = match;
    if (first === '' && last === '') return 'invalid';
    let lo;
    let hi;
    if (first === '') {
        const suffix = Number(last);
        if (!Number.isSafeInteger(suffix) || suffix <= 0) return 'invalid';
        lo = Math.max(0, size - suffix);
        hi = size;
    } else {
        lo = Number(first);
        hi = last === '' ? size : Math.min(Number(last) + 1, size);
    }
    if (!Number.isSafeInteger(lo) || !Number.isSafeInteger(hi)) return 'invalid';
    if (lo > hi || lo >= size) return 'invalid';
    return { lo, hi };
}

function main() {
    const opts = parseArgs(process.argv.slice(2));
    const scenarioId = typeof opts.scenario === 'string' ? opts.scenario : 'S01';
    const scenario = SCENARIOS[scenarioId];
    if (!scenario) {
        console.error(`unknown scenario: ${scenarioId}`);
        process.exit(2);
    }
    const size = parseSize(opts.size ?? '8MiB');
    const port = Number(opts.port ?? 0);
    const block = makeBlock(opts.seed != null ? Number(opts.seed) : 0x5eed);
    const throttle =
        opts.throttle != null ? Number(opts.throttle) : scenario.throttle != null ? scenario.throttle : 0;
    const maxConnections = scenario.maxConnections ?? 0;
    const logPath = typeof opts.log === 'string' ? opts.log : null;
    const etag = `"zeyqen-${size.toString(16)}-${scenarioId}"`;

    if (logPath) fs.mkdirSync(path.dirname(path.resolve(logPath)), { recursive: true });

    function log(record) {
        const line = JSON.stringify({ ts: new Date().toISOString(), ...record });
        try {
            if (logPath) fs.appendFileSync(logPath, line + '\n');
            else console.log(line);
        } catch {
            // A closed stdout must never take the origin down.
        }
    }

    let active = 0;
    const waiters = [];
    async function acquire() {
        if (!maxConnections || active < maxConnections) {
            active++;
            return;
        }
        await new Promise((resolve) => waiters.push(resolve));
        active++;
    }
    function release() {
        active--;
        const next = waiters.shift();
        if (next) next();
    }

    function writeChunk(res, chunk) {
        return new Promise((resolve) => {
            if (res.destroyed) return resolve(false);
            if (res.write(chunk)) return resolve(true);
            const onDrain = () => {
                res.off('close', onClose);
                resolve(true);
            };
            const onClose = () => {
                res.off('drain', onDrain);
                resolve(false);
            };
            res.once('drain', onDrain);
            res.once('close', onClose);
        });
    }

    async function sendBody(res, lo, hi, pacer, stall) {
        const total = hi - lo;
        let sent = 0;
        let stalled = false;
        const chunkSize = 64 * 1024;
        while (sent < total) {
            if (res.destroyed) return;
            const n = Math.min(chunkSize, total - sent);
            await pacer.take(n);
            if (!stalled && stall && sent >= stall.afterBytes) {
                stalled = true;
                await sleep(stall.ms);
            }
            const chunk = expectedChunk(lo + sent, n, block);
            sent += n;
            if (!(await writeChunk(res, chunk))) return;
        }
        if (!res.destroyed) res.end();
    }

    function baseHeaders(extra = {}) {
        return {
            'Accept-Ranges': 'bytes',
            ETag: etag,
            'Last-Modified': FIXED_LAST_MODIFIED.toUTCString(),
            'Cache-Control': 'no-store',
            ...extra,
        };
    }

    async function handle(req, res) {
        // Clients legitimately abort after a range; never let that crash the origin.
        req.on('error', () => {});
        res.on('error', () => {});
        const url = new URL(req.url, 'http://127.0.0.1');
        const rangeHeader = req.headers.range;
        const isHead = req.method === 'HEAD';
        log({ method: req.method, path: url.pathname, range: rangeHeader ?? null });

        if (scenario.redirect) {
            if (url.pathname === '/file') {
                res.writeHead(302, baseHeaders({ Location: '/r/1' })).end();
                return;
            }
            if (url.pathname === '/r/1') {
                res.writeHead(302, baseHeaders({ Location: '/r/2' })).end();
                return;
            }
            if (url.pathname === '/r/2') {
                res.writeHead(302, baseHeaders({ Location: `http://localhost:${server.address().port}/r/3` })).end();
                return;
            }
            if (url.pathname === '/r/3') {
                res.writeHead(302, baseHeaders({ Location: '/file-final' })).end();
                return;
            }
        }

        const isResource = url.pathname === '/file' || (scenario.redirect && url.pathname === '/file-final');
        if (!isResource) {
            res.writeHead(404, baseHeaders({ 'Content-Type': 'text/plain' })).end('not found\n');
            return;
        }

        await acquire();
        try {
            if (scenario.rangeMode === 'html') {
                const body = Buffer.from(
                    '<!doctype html><html><head><title>Sign in</title></head>' +
                        '<body><form method="post"><input name="user"><input type="password" name="pass">' +
                        '<button>Sign in</button></form></body></html>\n',
                );
                res.writeHead(200, baseHeaders({ 'Content-Type': 'text/html; charset=utf-8', 'Content-Length': body.length }));
                if (!isHead) res.end(body);
                else res.end();
                return;
            }

            if (scenario.rangeMode === 'forbidden' && rangeHeader) {
                res.writeHead(403, baseHeaders({ 'Content-Type': 'text/plain' })).end('range forbidden\n');
                return;
            }

            let range = parseRangeHeader(rangeHeader, size);
            if (scenario.rangeMode === 'rangeNotSatisfiable' && rangeHeader) range = 'invalid';
            if (range === 'invalid') {
                res.writeHead(416, baseHeaders({ 'Content-Range': `bytes */${size}` })).end();
                return;
            }

            const honor = scenario.rangeMode === 'honor' && range;
            const lo = honor ? range.lo : 0;
            const hi = honor ? range.hi : size;
            const length = hi - lo;
            const headers = baseHeaders({
                'Content-Type': 'application/octet-stream',
                'Content-Length': length,
            });
            if (honor) headers['Content-Range'] = `bytes ${lo}-${hi - 1}/${size}`;
            res.writeHead(honor ? 206 : 200, headers);
            if (isHead) {
                res.end();
                return;
            }
            await sendBody(res, lo, hi, new Pacer(throttle), {
                afterBytes: scenario.stallAfterBytes,
                ms: scenario.stallMs,
            });
        } finally {
            release();
        }
    }

    const server = http.createServer((req, res) => {
        handle(req, res).catch((error) => {
            console.error(`request failed: ${error.stack ?? error}`);
            if (!res.headersSent) res.writeHead(500, { 'Content-Type': 'text/plain' });
            res.end('harness error\n');
        });
    });
    server.keepAliveTimeout = 5000;

    server.listen(port, '127.0.0.1', () => {
        console.log(`ZEYQEN_HARNESS_LISTENING ${server.address().port}`);
    });

    const shutdown = () => server.close(() => process.exit(0));
    process.on('SIGINT', shutdown);
    process.on('SIGTERM', shutdown);
}

main();
