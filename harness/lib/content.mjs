// Deterministic test content shared by the origin server and the driver.
// The file body is a repeating 64 KiB pseudo-random block, so any byte can be
// recomputed from its absolute offset without storing the whole file.

export const BLOCK_SIZE = 65536;

export function makeBlock(seed = 0x5eed) {
    const block = Buffer.allocUnsafe(BLOCK_SIZE);
    let x = seed >>> 0;
    if (x === 0) x = 0x9e3779b9;
    for (let i = 0; i < BLOCK_SIZE; i++) {
        x = (x ^ (x << 13)) >>> 0;
        x = (x ^ (x >>> 17)) >>> 0;
        x = (x ^ (x << 5)) >>> 0;
        block[i] = x & 0xff;
    }
    return block;
}

export function expectedChunk(offset, length, block) {
    const out = Buffer.allocUnsafe(length);
    let written = 0;
    let index = offset % BLOCK_SIZE;
    while (written < length) {
        const n = Math.min(length - written, BLOCK_SIZE - index);
        block.copy(out, written, index, index + n);
        written += n;
        index = 0;
    }
    return out;
}
