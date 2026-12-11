import http from 'node:http';

// One connection per request: keeps per-connection throttling and connection
// caps observable and deterministic.
const agent = new http.Agent({ keepAlive: false });

export function openRequest(port, pathname, headers = {}) {
    return new Promise((resolve, reject) => {
        const req = http.get({ host: '127.0.0.1', port, path: pathname, headers, agent }, (res) =>
            resolve(res),
        );
        req.on('error', reject);
    });
}

const REDIRECT_CODES = new Set([301, 302, 303, 307, 308]);

export async function openFollowing(port, pathname, headers = {}, maxHops = 5) {
    const hops = [];
    let current = pathname;
    for (let hop = 0; hop <= maxHops; hop++) {
        const res = await openRequest(port, current, headers);
        hops.push({ url: current, status: res.statusCode, location: res.headers.location ?? null });
        if (!REDIRECT_CODES.has(res.statusCode)) return { res, hops };
        const location = res.headers.location;
        res.resume();
        if (!location) return { res, hops };
        const next = new URL(location, `http://127.0.0.1:${port}`);
        current = next.pathname + next.search;
    }
    throw new Error('too many redirects');
}

export function consume(res, onChunk) {
    return new Promise((resolve, reject) => {
        let failure = null;
        res.on('data', (chunk) => {
            if (failure) return;
            try {
                onChunk(chunk);
            } catch (error) {
                failure = error;
                res.destroy();
            }
        });
        res.on('end', () => (failure ? reject(failure) : resolve()));
        res.on('error', (error) => reject(failure ?? error));
        res.on('close', () => {
            if (failure) reject(failure);
        });
    });
}
