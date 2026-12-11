#!/usr/bin/env node
// TLS echo origin for the Schannel tests. Presents a certificate chosen by SNI:
//   expired.test   -> expired certificate
//   untrusted.test -> self-signed certificate
//   anything else  -> CA-signed certificate for localhost
// Prints ZEYQEN_TLS_LISTENING <port> once bound.

import fs from 'node:fs';
import path from 'node:path';
import tls from 'node:tls';
import { fileURLToPath } from 'node:url';
import { parseArgs } from './lib/util.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const opts = parseArgs(process.argv.slice(2));
const dataDir = typeof opts['data-dir'] === 'string' ? opts['data-dir'] : path.join(HERE, '..', 'tests', 'data', 'tls');

function context(name) {
    return tls.createSecureContext({
        key: fs.readFileSync(path.join(dataDir, `${name}.key`)),
        cert: fs.readFileSync(path.join(dataDir, `${name}.pem`)),
    });
}

const contexts = {
    server: context('server'),
    expired: context('expired'),
    untrusted: context('untrusted'),
};

const server = tls.createServer(
    {
        key: fs.readFileSync(path.join(dataDir, 'server.key')),
        cert: fs.readFileSync(path.join(dataDir, 'server.pem')),
        SNICallback: (servername, callback) => {
            if (servername === 'expired.test') return callback(null, contexts.expired);
            if (servername === 'untrusted.test') return callback(null, contexts.untrusted);
            return callback(null, contexts.server);
        },
    },
    (socket) => {
        socket.on('error', () => {});
        socket.pipe(socket);
    },
);

server.on('tlsClientError', () => {});
server.on('error', (error) => {
    console.error(`tls origin failed: ${error.message}`);
    process.exit(1);
});

server.listen(Number(opts.port ?? 0), '127.0.0.1', () => {
    console.log(`ZEYQEN_TLS_LISTENING ${server.address().port}`);
});

const shutdown = () => server.close(() => process.exit(0));
process.on('SIGINT', shutdown);
process.on('SIGTERM', shutdown);
