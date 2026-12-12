/*
 * The browser's HTTP for port/pc's services (pc_http.cpp httpSend), as
 * port/ios/ios_http.mm is the iPhone's: the PC's friends client
 * (pc_friends.cpp) runs here unchanged, on its own worker thread.
 *
 * A pthread is a Web Worker, where a synchronous XMLHttpRequest is allowed
 * and keeps its timeout, so the worker's blocking contract (one request,
 * then its reply) holds as it does over WinHTTP and libcurl. Never call this
 * on the page's thread: a synchronous request there freezes the game.
 *
 * lobbies.goldeneyevr.com answers play.goldeneyevr.com (and a local build on
 * localhost) with CORS for every /v1 resource (goldeneyevr.com
 * services/lobbies/src/index.ts BROWSER_ORIGIN). The browser sets its own
 * User-Agent: the request's agent is not sent.
 *
 * Pointers arrive as BigInt in the wasm64 build and as Number in the
 * 32-bit-memory one, hence Number(...) on each; nothing is returned but ints.
 */
#include "../pc/pc_http.h"

#include <emscripten.h>
#include <emscripten/threading.h>

#include <string>
#include <vector>

/* The request, run at once. The reply waits in the worker's globalThis for
 * the two calls after: its length, then its bytes. Returns the HTTP status,
 * or 0 when nothing answered (the network, a CORS refusal, a timeout). */
EM_JS(int, gevr_js_http_send, (const char *method, const char *url, const char *headers, const char *body, int bodyLen,
                               int timeoutMs), {
    var g = globalThis;
    g.__gevrHttpReply = null;
    g.__gevrHttpError = '';
    g.__gevrHttpLocation = '';
    try {
        var xhr = new XMLHttpRequest();
        xhr.open(UTF8ToString(Number(method)), UTF8ToString(Number(url)), false);
        xhr.timeout = timeoutMs;
        xhr.responseType = 'arraybuffer';
        var lines = UTF8ToString(Number(headers)).split('\n');
        for (var i = 0; i < lines.length; i++) {
            var at = lines[i].indexOf(':');
            if (at > 0) xhr.setRequestHeader(lines[i].substring(0, at).trim(), lines[i].substring(at + 1).trim());
        }
        var payload = null;
        if (bodyLen >= 0) {
            payload = HEAPU8.slice(Number(body), Number(body) + bodyLen);   // a copy: send() takes no shared memory
        }
        xhr.send(payload);
        g.__gevrHttpReply = new Uint8Array(xhr.response || new ArrayBuffer(0));
        // Location (Drive's resumable upload: where its pieces go). A cross-origin reply
        // shows only the headers it lists, and Google's upload lists X-GUploader-UploadID,
        // not Location: the session's address is the request's with that id (Drive's
        // "resumable upload" docs), so it is made from that when Location is hidden.
        var loc = xhr.getResponseHeader('Location') || '';
        var up = xhr.getResponseHeader('X-GUploader-UploadID') || '';
        var asked = UTF8ToString(Number(url));
        if (!loc && up && asked.indexOf('uploadType=resumable') >= 0 && asked.indexOf('upload_id=') < 0) {
            loc = asked + '&upload_id=' + encodeURIComponent(up);
        }
        g.__gevrHttpLocation = loc;
        return xhr.status | 0;
    } catch (e) {
        g.__gevrHttpError = String((e && (e.name || e.message)) || e);
        return 0;
    }
});

EM_JS(int, gevr_js_http_reply_length, (void), {
    var r = globalThis.__gevrHttpReply;
    return r ? r.length : 0;
});

/* Copies the reply's first n bytes out, and lets it go */
EM_JS(void, gevr_js_http_reply_take, (char *out, int n), {
    var r = globalThis.__gevrHttpReply;
    if (r && n > 0) HEAPU8.set(r.subarray(0, n), Number(out));
    globalThis.__gevrHttpReply = null;
});

EM_JS(int, gevr_js_http_location_length, (void), {
    return lengthBytesUTF8(globalThis.__gevrHttpLocation || '');
});

EM_JS(void, gevr_js_http_location_take, (char *out, int size), {
    stringToUTF8(globalThis.__gevrHttpLocation || '', Number(out), size);
    globalThis.__gevrHttpLocation = '';
});

EM_JS(int, gevr_js_http_error_length, (void), {
    return lengthBytesUTF8(globalThis.__gevrHttpError || '');
});

EM_JS(void, gevr_js_http_error_take, (char *out, int size), {
    stringToUTF8(globalThis.__gevrHttpError || '', Number(out), size);
    globalThis.__gevrHttpError = '';
});

namespace pcnet {

HttpReply httpSendWeb(const HttpRequest &r)
{
    if (emscripten_is_main_runtime_thread()) throw HttpError{0, "HTTP on the page's thread"};
    std::string headers;
    for (const std::string &h : r.headers) headers += h + "\n";
    const int status = gevr_js_http_send(r.method.c_str(), r.url.c_str(), headers.c_str(),
                                         r.body ? r.body->data() : nullptr, r.body ? (int)r.body->size() : -1,
                                         r.totalMs > 0 ? r.totalMs : r.connectMs + r.readMs);
    if (status <= 0) {
        std::string why(gevr_js_http_error_length() + 1, '\0');
        gevr_js_http_error_take(&why[0], (int)why.size());
        why.resize(why.find('\0') == std::string::npos ? why.size() : why.find('\0'));
        throw HttpError{0, why.empty() ? std::string("no answer") : "no answer (" + why + ")"};
    }
    HttpReply reply;
    reply.status = status;
    if (const int n = gevr_js_http_location_length()) {
        std::string loc((size_t)n + 1, '\0');
        gevr_js_http_location_take(&loc[0], n + 1);
        loc.resize((size_t)n);
        reply.location = loc;
    }
    const int length = gevr_js_http_reply_length();
    reply.length = length;
    std::string body((size_t)length, '\0');
    gevr_js_http_reply_take(length ? &body[0] : nullptr, length);
    if (r.sink) {
        if (length && !r.sink(body.data(), body.size())) throw HttpError{-1, "cancelled"};
    } else {
        if (body.size() > r.maxReply) body.resize(r.maxReply);   // the body kept to maxReply, as WinHTTP's
        reply.body = std::move(body);
    }
    return reply;
}

}   // namespace pcnet
