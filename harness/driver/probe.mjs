#!/usr/bin/env node
// Single ranged probe against one scenario. Records the redirect chain, final
// status, framing headers and a digest of the returned body.

import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { consume, openFollowing } from '../lib/client.mjs';
import { HARNESS, startOrigin, stopOrigin } from '../lib/origin-process.mjs';
import { parseArgs, parseSize, timestampSlug } from '../lib/util.mjs';

const SCENARIOS = JSON.parse(fs.readFileSync(path.join(HARNESS, 'scenarios.json'), 'utf8'));

async function main() {
    const opts = parseArgs(process.argv.slice(2));
    const scenario = typeof opts.scenario === 'string' ? opts.scenario : 'S01';
    const size = parseSize(opts.size ?? '8MiB');
    const meta = SCENARIOS[scenario];
    if (!meta) throw new Error(`unknown scenario: ${scenario}`);
    const requestLog = path.join(HARNESS, 'logs', `probe-${timestampSlug()}.jsonl`);

    const origin = await startOrigin({ scenario, size, requestLog });
    let record;
    try {
        const { res, hops } = await openFollowing(origin.port, '/file', { Range: 'bytes=0-1023' });
        const chunks = [];
        await consume(res, (chunk) => chunks.push(chunk));
        const body = Buffer.concat(chunks);
        record = {
            schema: 1,
            scenario,
            name: meta.name,
            generatedAt: new Date().toISOString(),
            hops,
            finalStatus: res.statusCode,
            contentType: res.headers['content-type'] ?? null,
            contentRange: res.headers['content-range'] ?? null,
            acceptRanges: res.headers['accept-ranges'] ?? null,
            bytes: body.length,
            sha256: crypto.createHash('sha256').update(body).digest('hex'),
            firstBytesHex: body.subarray(0, 32).toString('hex'),
            firstBytesText: body.subarray(0, 96).toString('utf8').replace(/[^\x20-\x7e\n]/g, '.'),
        };
    } finally {
        await stopOrigin(origin.child);
    }

    const out =
        typeof opts.out === 'string'
            ? path.resolve(opts.out)
            : path.join(HARNESS, 'results', `probe-${scenario}.json`);
    fs.mkdirSync(path.dirname(out), { recursive: true });
    fs.writeFileSync(out, JSON.stringify(record, null, 2) + '\n');
    console.log(JSON.stringify(record, null, 2));
    console.log(`result: ${out}`);
}

main().catch((error) => {
    console.error(error.stack ?? error);
    process.exit(1);
});
