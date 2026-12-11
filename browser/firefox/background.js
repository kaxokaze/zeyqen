// ZEYQEN browser handoff (Firefox).
// Same ordering contract as the Chromium extension: submit, wait for durable
// acceptance, cancel only then, and keep the browser download on any failure.

const HOST_NAME = 'com.zeyqen.host';
const api = typeof browser !== 'undefined' ? browser : chrome;

api.downloads.onCreated.addListener(async (item) => {
    if (!item.url) return;
    if (item.url.startsWith('data:') || item.url.startsWith('blob:')) return;

    const request = {
        v: 1,
        type: 'submit',
        url: item.url,
        filename: item.filename ?? '',
        referrer: item.referrer ?? '',
        downloadId: item.id,
    };

    let response;
    try {
        response = await api.runtime.sendNativeMessage(HOST_NAME, request);
    } catch {
        return;
    }

    if (!response || response.v !== 1 || response.ok !== true) return;

    try {
        await api.downloads.cancel(item.id);
    } catch {
        // Core owns the transfer; a failed cancel must not lose it.
    }
});
