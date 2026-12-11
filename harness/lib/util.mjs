export function sleep(ms) {
    return new Promise((resolve) => setTimeout(resolve, ms));
}

const SIZE_UNITS = { b: 1, kib: 1024, mib: 1024 ** 2, gib: 1024 ** 3 };

export function parseSize(text) {
    if (typeof text === 'number') return text;
    const match = /^(\d+(?:\.\d+)?)\s*(b|kib|mib|gib)?$/i.exec(String(text).trim());
    if (!match) throw new Error(`invalid size: ${text}`);
    return Math.round(Number(match[1]) * SIZE_UNITS[(match[2] || 'b').toLowerCase()]);
}

export function formatSize(bytes) {
    for (const [unit, factor] of [['GiB', 1024 ** 3], ['MiB', 1024 ** 2], ['KiB', 1024]]) {
        if (bytes >= factor) return `${(bytes / factor).toFixed(2)} ${unit}`;
    }
    return `${bytes} B`;
}

export function parseArgs(argv) {
    const out = {};
    for (let i = 0; i < argv.length; i++) {
        const token = argv[i];
        if (!token.startsWith('--')) throw new Error(`unexpected argument: ${token}`);
        const key = token.slice(2);
        const next = argv[i + 1];
        if (next === undefined || next.startsWith('--')) {
            out[key] = true;
        } else {
            out[key] = next;
            i++;
        }
    }
    return out;
}

export function timestampSlug(date = new Date()) {
    const pad = (n) => String(n).padStart(2, '0');
    return (
        `${date.getFullYear()}${pad(date.getMonth() + 1)}${pad(date.getDate())}-` +
        `${pad(date.getHours())}${pad(date.getMinutes())}${pad(date.getSeconds())}`
    );
}
