#!/usr/bin/env node
// Multi-download driver: starts the origin, performs N concurrent downloads
// with M ranged connections each, verifies content and coverage, and writes a
// machine-readable result JSON.

import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { expectedChunk, makeBlock } from '../lib/content.mjs';
import { consume, openFollowing } from '../lib/client.mjs';
import { HARNESS, startOrigin, stopOrigin } from '../lib/origin-process.mjs';
import { parseArgs, parseSize, timestampSlug } from '../lib/util.mjs';

function splitRanges(size, parts) {
    const ranges = [];
    const base = Math.floor(size / parts);
    let lo = 0;
    for (let i = 0; i < parts; i++) {
        const hi = i === parts - 1 ? size : lo + base;
        ranges.push([lo, hi]);
        lo = hi;
    }
    return ranges;
}

async function downloadPart({ port, lo, hi, size, block, verify }) {
    const startedAt = performance.now();
    const { res } = await openFollowing(port, '/file', { Range: `bytes=${lo}-${hi - 1}` });
    const status = res.statusCode;
    if (status !== 206 && status !== 200) {
        res.resume();
        throw new Error(`unexpected status ${status} for range ${lo}-${hi - 1}`);
    }
    if (status === 206) {
        const expected = `bytes ${lo}-${hi - 1}/${size}`;
        const observed = res.headers['content-range'];
        if (observed !== expected) {
            res.resume();
            throw new Error(`content-range mismatch: expected "${expected}", got "${observed}"`);
        }
    }
    let received = 0;
    await consume(res, (chunk) => {
        if (verify) {
            const wanted = expectedChunk(lo + received, chunk.length, block);
            if (!wanted.equals(chunk)) {
                throw new Error(`content mismatch at offset ${lo + received}`);
            }
        }
        received += chunk.length;
    });
    const finishedAt = performance.now();
    return { lo, hi, status, bytes: received, startedAt, finishedAt };
}

function checkCoverage(parts, size) {
    const intervals = parts.map((p) => [p.lo, p.lo + p.bytes]).sort((a, b) => a[0] - b[0]);
    let cursor = 0;
    for (const [lo, hi] of intervals) {
        if (lo !== cursor) return { ok: false, reason: `expected offset ${cursor}, got interval ${lo}-${hi}` };
        cursor = hi;
    }
    return cursor === size ? { ok: true } : { ok: false, reason: `covered ${cursor} of ${size}` };
}

async function runDownload({ index, port, size, connections, block, verify }) {
    const ranges = splitRanges(size, connections);
    const parts = await Promise.all(
        ranges.map(([lo, hi]) => downloadPart({ port, lo, hi, size, block, verify })),
    );
    const wallMs = Math.max(...parts.map((p) => p.finishedAt)) - Math.min(...parts.map((p) => p.startedAt));
    const bytes = parts.reduce((sum, p) => sum + p.bytes, 0);
    const coverage = checkCoverage(parts, size);
    return {
        index,
        wallMs: Math.round(wallMs),
        throughputBps: Math.round(bytes / (wallMs / 1000)),
        bytes,
        wasteRatio: bytes / size,
        requests: parts.length,
        statuses: [...new Set(parts.map((p) => p.status))],
        coverageOk: coverage.ok,
        coverageReason: coverage.ok ? null : coverage.reason,
        verified: verify,
    };
}

async function main() {
    const opts = parseArgs(process.argv.slice(2));
    const scenario = typeof opts.scenario === 'string' ? opts.scenario : 'S01';
    const size = parseSize(opts.size ?? '8MiB');
    const connections = Number(opts.connections ?? 1);
    const downloads = Number(opts.downloads ?? 1);
    const throttle = opts.throttle != null ? Number(opts.throttle) : 0;
    const verify = !opts['no-verify'];
    const label = opts.calibration ? 'harness calibration' : 'harness run';
    const requestLog = path.join(HARNESS, 'logs', `requests-${timestampSlug()}.jsonl`);
    const block = makeBlock();

    const origin = await startOrigin({ scenario, size, throttle, requestLog });
    let result;
    try {
        const perDownload = await Promise.all(
            Array.from({ length: downloads }, (_, index) =>
                runDownload({ index, port: origin.port, size, connections, block, verify }),
            ),
        );
        const totalBytes = perDownload.reduce((sum, d) => sum + d.bytes, 0);
        result = {
            schema: 1,
            label,
            generatedAt: new Date().toISOString(),
            host: {
                platform: process.platform,
                release: os.release(),
                arch: process.arch,
                cpu: os.cpus()[0]?.model ?? 'unknown',
                node: process.version,
            },
            scenario,
            size,
            throttleBytesPerSec: throttle,
            connectionsPerDownload: connections,
            downloads,
            perDownload,
            aggregate: {
                totalBytes,
                expectedBytes: size * downloads,
                wasteRatio: totalBytes / (size * downloads),
                minWallMs: Math.min(...perDownload.map((d) => d.wallMs)),
                maxWallMs: Math.max(...perDownload.map((d) => d.wallMs)),
                coverageOk: perDownload.every((d) => d.coverageOk),
            },
        };
    } finally {
        await stopOrigin(origin.child);
    }

    const out =
        typeof opts.out === 'string'
            ? path.resolve(opts.out)
            : path.join(HARNESS, 'results', `${timestampSlug()}-${scenario}-${connections}c.json`);
    fs.mkdirSync(path.dirname(out), { recursive: true });
    fs.writeFileSync(out, JSON.stringify(result, null, 2) + '\n');

    const single = result.perDownload[0];
    console.log(`${label}: scenario=${scenario} size=${size} connections=${connections} downloads=${downloads}`);
    console.log(`wall=${single.wallMs} ms throughput=${single.throughputBps} B/s waste=${single.wasteRatio.toFixed(4)} coverage=${single.coverageOk ? 'ok' : 'FAIL'}`);
    console.log(`result: ${out}`);
    if (!result.aggregate.coverageOk) process.exitCode = 1;
}

main().catch((error) => {
    console.error(error.stack ?? error);
    process.exit(1);
});
