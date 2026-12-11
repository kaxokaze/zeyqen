// ZEYQEN browser handoff (Chromium MV3).
//
// Order is non-negotiable:
//   1. Submit the download request to ZEYQEN.
//   2. Wait for the core to confirm that the request is accepted and durable.
//   3. Cancel the browser download only after acceptance.
//   4. On any rejection or failure, leave the browser download intact.

const HOST_NAME = 'com.zeyqen.host';

chrome.downloads.onCreated.addListener(async (item) => {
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
        response = await chrome.runtime.sendNativeMessage(HOST_NAME, request);
    } catch {
        return; // host missing: keep the browser download
    }

    if (!response || response.v !== 1 || response.ok !== true) return; // rejected

    try {
        await chrome.downloads.cancel(item.id);
    } catch {
        // The core already owns the transfer; a failed cancel must not lose it.
    }
});
