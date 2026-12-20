// ===================== prelude2: web platform layer (v54) =====================
// Real implementations replacing the early stubs: bytes/text, Blob/File/FileReader, abort, DOMException, structuredClone, URL,
// anchor URL parts, crypto.subtle, streams, Headers/Request/Response/fetch/XHR, performance, DOMParser, IndexedDB.
(function(){
'use strict';
var D = __dom, P = __P, g = globalThis;
function def(o, k, v){ Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false }); }
function tick(f){ Promise.resolve().then(f); }
function later(f){ setTimeout(f, 0); }

// ---------- DOMException ----------
var DE_CODES = { IndexSizeError: 1, HierarchyRequestError: 3, WrongDocumentError: 4, InvalidCharacterError: 5, NoModificationAllowedError: 7, NotFoundError: 8, NotSupportedError: 9, InUseAttributeError: 10, InvalidStateError: 11, SyntaxError: 12, InvalidModificationError: 13, NamespaceError: 14, InvalidAccessError: 15, TypeMismatchError: 17, SecurityError: 18, NetworkError: 19, AbortError: 20, URLMismatchError: 21, QuotaExceededError: 22, TimeoutError: 23, InvalidNodeTypeError: 24, DataCloneError: 25 };
function DOMException(message, name){ if (!(this instanceof DOMException)) throw new TypeError("Constructor DOMException requires 'new'"); var e = Error.call(this, message === undefined ? '' : String(message)); def(this, 'message', message === undefined ? '' : String(message)); def(this, 'name', name === undefined ? 'Error' : String(name)); def(this, 'code', DE_CODES[this.name] || 0); def(this, 'stack', e.stack || ''); }
DOMException.prototype = Object.create(Error.prototype, { constructor: { value: DOMException, writable: true, configurable: true } });
Object.keys(DE_CODES).forEach(function(n){ var c = n.replace(/([a-z])([A-Z])/g, '$1_$2').toUpperCase().replace(/_ERROR$/, '_ERR'); if (c === 'INDEX_SIZE_ERR' || c) { DOMException[c] = DE_CODES[n]; Object.defineProperty(DOMException.prototype, c, { value: DE_CODES[n] }); } });
g.DOMException = DOMException;

// ---------- UTF-8 / text ----------
function utf8enc(s){
  s = String(s); var out = [], i = 0, n = s.length;
  for (; i < n; i++) {
    var c = s.charCodeAt(i);
    if (c >= 0xD800 && c < 0xDC00 && i + 1 < n) { var d = s.charCodeAt(i + 1); if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i++; } else c = 0xFFFD; }
    else if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;
    if (c < 0x80) out.push(c);
    else if (c < 0x800) out.push(0xC0 | (c >> 6), 0x80 | (c & 63));
    else if (c < 0x10000) out.push(0xE0 | (c >> 12), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
    else out.push(0xF0 | (c >> 18), 0x80 | ((c >> 12) & 63), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
  }
  return new Uint8Array(out);
}
function utf8dec(u8, fatal){
  var s = '', i = 0, n = u8.length, parts = [];
  while (i < n) {
    var c = u8[i++], cp, need = 0, lo = 0x80, hi = 0xBF;
    if (c < 0x80) { s += String.fromCharCode(c); if (s.length > 8000) { parts.push(s); s = ''; } continue; }
    if (c >= 0xC2 && c <= 0xDF) { need = 1; cp = c & 31; }
    else if (c >= 0xE0 && c <= 0xEF) { need = 2; cp = c & 15; if (c === 0xE0) lo = 0xA0; if (c === 0xED) hi = 0x9F; }
    else if (c >= 0xF0 && c <= 0xF4) { need = 3; cp = c & 7; if (c === 0xF0) lo = 0x90; if (c === 0xF4) hi = 0x8F; }
    else { if (fatal) throw new TypeError('The encoded data was not valid'); s += '�'; continue; }
    var ok = true;
    for (var k = 0; k < need; k++) {
      var b = u8[i];
      if (b === undefined || b < lo || b > hi) { ok = false; break; }
      lo = 0x80; hi = 0xBF; cp = (cp << 6) | (b & 63); i++;
    }
    if (!ok) { if (fatal) throw new TypeError('The encoded data was not valid'); s += '�'; continue; }
    if (cp >= 0x10000) { cp -= 0x10000; s += String.fromCharCode(0xD800 + (cp >> 10), 0xDC00 + (cp & 1023)); } else s += String.fromCharCode(cp);
    if (s.length > 8000) { parts.push(s); s = ''; }
  }
  parts.push(s); return parts.join('');
}
function toU8(b){
  if (b instanceof ArrayBuffer) return new Uint8Array(b);
  if (ArrayBuffer.isView(b)) return new Uint8Array(b.buffer, b.byteOffset, b.byteLength);
  if (typeof SharedArrayBuffer !== 'undefined' && b instanceof SharedArrayBuffer) return new Uint8Array(b);
  throw new TypeError('The provided value is not of type (ArrayBuffer or ArrayBufferView)');
}
var LATIN = { 'latin1': 1, 'iso-8859-1': 1, 'windows-1252': 1, 'ascii': 1, 'us-ascii': 1, 'iso8859-1': 1, 'l1': 1 };
function TextEncoder(){ if (!(this instanceof TextEncoder)) throw new TypeError("Constructor TextEncoder requires 'new'"); }
Object.defineProperty(TextEncoder.prototype, 'encoding', { get: function(){ return 'utf-8'; }, configurable: true });
TextEncoder.prototype.encode = function(s){ return utf8enc(s === undefined ? '' : s); };
TextEncoder.prototype.encodeInto = function(s, dest){ var b = utf8enc(s), n = Math.min(b.length, dest.length); while (n > 0 && n < b.length && (b[n] & 0xC0) === 0x80) n--; dest.set(b.subarray(0, n)); return { read: utf8dec(b.subarray(0, n)).length, written: n }; };
g.TextEncoder = TextEncoder;
function TextDecoder(label, opts){
  if (!(this instanceof TextDecoder)) throw new TypeError("Constructor TextDecoder requires 'new'");
  var l = (label === undefined ? 'utf-8' : String(label)).trim().toLowerCase(); if (l === 'utf8' || l === 'unicode-1-1-utf-8') l = 'utf-8';
  if (l !== 'utf-8' && l !== 'utf-16le' && l !== 'utf-16' && !LATIN[l]) throw new RangeError("The encoding label provided ('" + label + "') is invalid.");
  this._l = LATIN[l] ? 'windows-1252' : (l === 'utf-16' ? 'utf-16le' : l); this._f = !!(opts && opts.fatal); this._bom = !!(opts && opts.ignoreBOM); this._pend = null;
}
Object.defineProperties(TextDecoder.prototype, { encoding: { get: function(){ return this._l; }, configurable: true }, fatal: { get: function(){ return this._f; }, configurable: true }, ignoreBOM: { get: function(){ return this._bom; }, configurable: true } });
TextDecoder.prototype.decode = function(b, o){
  var u = b === undefined ? new Uint8Array(0) : toU8(b), stream = !!(o && o.stream);
  if (this._pend) { var m = new Uint8Array(this._pend.length + u.length); m.set(this._pend); m.set(u, this._pend.length); u = m; this._pend = null; }
  if (this._l === 'utf-8') {
    if (stream) { var k = u.length, back = 0; while (back < 3 && k - 1 - back >= 0 && (u[k - 1 - back] & 0xC0) === 0x80) back++; var lead = k - 1 - back; if (lead >= 0) { var c = u[lead], need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; if (need > back + 1) { this._pend = u.slice(lead); u = u.subarray(0, lead); } } }
    var s = utf8dec(u, this._f); if (!this._bom && s.charCodeAt(0) === 0xFEFF) s = s.slice(1); return s;
  }
  if (this._l === 'utf-16le') { var r = ''; for (var i = 0; i + 1 < u.length; i += 2) r += String.fromCharCode(u[i] | (u[i + 1] << 8)); return r; }
  var o2 = ''; for (var j = 0; j < u.length; j++) o2 += String.fromCharCode(u[j]); return o2;
};
g.TextDecoder = TextDecoder;
g.__utf8enc = utf8enc; g.__utf8dec = utf8dec;

// ---------- Blob / File / FileReader ----------
var blobUrls = {};
function blobBytes(parts){
  var chunks = [], n = 0;
  (parts || []).forEach(function(p){
    var u;
    if (p instanceof Blob) u = p._u; else if (p instanceof ArrayBuffer || ArrayBuffer.isView(p)) u = toU8(p); else u = utf8enc(p);
    chunks.push(u); n += u.length;
  });
  var out = new Uint8Array(n), o = 0; chunks.forEach(function(c){ out.set(c, o); o += c.length; }); return out;
}
function Blob(parts, opts){
  if (!(this instanceof Blob)) throw new TypeError("Constructor Blob requires 'new'");
  if (parts !== undefined && (parts === null || typeof parts[Symbol.iterator] !== 'function' || typeof parts === 'string')) throw new TypeError("Failed to construct 'Blob': The provided value cannot be converted to a sequence.");
  def(this, '_u', blobBytes(parts && Array.from(parts))); var t = opts && opts.type !== undefined ? String(opts.type) : ''; def(this, '_t', /[^\x20-\x7e]/.test(t) ? '' : t.toLowerCase());
}
Object.defineProperties(Blob.prototype, { size: { get: function(){ return this._u.length; }, configurable: true }, type: { get: function(){ return this._t; }, configurable: true }, _s: { get: function(){ return utf8dec(this._u); }, configurable: true } });
Blob.prototype.slice = function(a, b, t){ var n = this._u.length; a = a === undefined ? 0 : a < 0 ? Math.max(n + a, 0) : Math.min(a, n); b = b === undefined ? n : b < 0 ? Math.max(n + b, 0) : Math.min(b, n); var r = new Blob([], { type: t }); def(r, '_u', this._u.slice(a, Math.max(a, b))); return r; };
Blob.prototype.text = function(){ var s = this; return Promise.resolve().then(function(){ return utf8dec(s._u); }); };
Blob.prototype.arrayBuffer = function(){ var s = this; return Promise.resolve().then(function(){ return s._u.slice().buffer; }); };
Blob.prototype.bytes = function(){ var s = this; return Promise.resolve().then(function(){ return s._u.slice(); }); };
Blob.prototype.stream = function(){ var u = this._u, sent = false; return new g.ReadableStream({ pull: function(c){ if (!sent && u.length) c.enqueue(u.slice()); sent = true; c.close(); } }); };
Object.defineProperty(Blob.prototype, Symbol.toStringTag, { value: 'Blob', configurable: true });
g.Blob = Blob;
function File(parts, name, opts){ if (arguments.length < 2) throw new TypeError("Failed to construct 'File': 2 arguments required, but only " + arguments.length + ' present.'); Blob.call(this, parts, opts); def(this, '_n', String(name)); def(this, '_m', opts && opts.lastModified !== undefined ? +opts.lastModified : Date.now()); }
File.prototype = Object.create(Blob.prototype, { constructor: { value: File, writable: true, configurable: true } });
Object.defineProperties(File.prototype, { name: { get: function(){ return this._n; }, configurable: true }, lastModified: { get: function(){ return this._m; }, configurable: true }, webkitRelativePath: { get: function(){ return ''; }, configurable: true } });
Object.defineProperty(File.prototype, Symbol.toStringTag, { value: 'File', configurable: true });
g.File = File;
function FileList(a){ for (var i = 0; i < a.length; i++) this[i] = a[i]; def(this, 'length', a.length); }
FileList.prototype.item = function(i){ return this[i] || null; }; FileList.prototype[Symbol.iterator] = Array.prototype[Symbol.iterator]; g.FileList = FileList;
function ET_init(o){ g.EventTarget.call(o); }
function FileReader(){ g.EventTarget.call(this); this.readyState = 0; this.result = null; this.error = null; this.onload = this.onerror = this.onloadend = this.onloadstart = this.onprogress = this.onabort = null; }
FileReader.prototype = Object.create(g.EventTarget.prototype, { constructor: { value: FileReader, writable: true, configurable: true } });
FileReader.EMPTY = 0; FileReader.LOADING = 1; FileReader.DONE = 2;
function frFire(fr, t, extra){ var e = new g.ProgressEvent(t, { lengthComputable: true, loaded: extra || 0, total: extra || 0 }); e.lengthComputable = true; e.loaded = e.total = extra || 0; fr.dispatchEvent(e); }
function frRead(fr, blob, kind, enc){
  if (!(blob instanceof Blob)) throw new TypeError("Failed to execute 'read' on 'FileReader': parameter 1 is not of type 'Blob'.");
  if (fr.readyState === 1) throw new DOMException('The object is in an invalid state.', 'InvalidStateError');
  fr.readyState = 1; fr._abort = false; fr.result = null;
  later(function(){
    if (fr._abort) return; frFire(fr, 'loadstart');
    later(function(){
      if (fr._abort) return;
      var u = blob._u;
      if (kind === 'text') fr.result = new TextDecoder(enc || 'utf-8').decode(u);
      else if (kind === 'buffer') fr.result = u.slice().buffer;
      else if (kind === 'binary') { var s = ''; for (var i = 0; i < u.length; i++) s += String.fromCharCode(u[i]); fr.result = s; }
      else fr.result = 'data:' + (blob.type || 'application/octet-stream') + ';base64,' + b64enc(u);
      fr.readyState = 2; frFire(fr, 'progress', u.length); frFire(fr, 'load', u.length); frFire(fr, 'loadend', u.length);
    });
  });
}
FileReader.prototype.readAsText = function(b, e){ frRead(this, b, 'text', e); };
FileReader.prototype.readAsArrayBuffer = function(b){ frRead(this, b, 'buffer'); };
FileReader.prototype.readAsBinaryString = function(b){ frRead(this, b, 'binary'); };
FileReader.prototype.readAsDataURL = function(b){ frRead(this, b, 'url'); };
FileReader.prototype.abort = function(){ if (this.readyState !== 1) return; this._abort = true; this.readyState = 2; this.result = null; frFire(this, 'abort'); frFire(this, 'loadend'); };
g.FileReader = FileReader;
var B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
function b64enc(u){ var o = [], i = 0, n = u.length; for (; i + 2 < n; i += 3) { var t = (u[i] << 16) | (u[i + 1] << 8) | u[i + 2]; o.push(B64[t >> 18] + B64[(t >> 12) & 63] + B64[(t >> 6) & 63] + B64[t & 63]); } if (n - i === 1) { var a = u[i]; o.push(B64[a >> 2] + B64[(a & 3) << 4] + '=='); } else if (n - i === 2) { var b = (u[i] << 8) | u[i + 1]; o.push(B64[b >> 10] + B64[(b >> 4) & 63] + B64[(b & 15) << 2] + '='); } return o.join(''); }
function b64dec(s){ s = String(s).replace(/[\s=]+/g, '').replace(/-/g, '+').replace(/_/g, '/'); var o = [], b = 0, n = 0; for (var i = 0; i < s.length; i++) { var v = B64.indexOf(s[i]); if (v < 0) throw new DOMException('The string to be decoded is not correctly encoded.', 'InvalidCharacterError'); b = ((b << 6) | v) & 0xFFFFFF; n += 6; if (n >= 8) { n -= 8; o.push((b >> n) & 255); } } return new Uint8Array(o); }
g.__b64enc = b64enc; g.__b64dec = b64dec;
g.btoa = function(s){ s = String(s); var u = new Uint8Array(s.length); for (var i = 0; i < s.length; i++) { var c = s.charCodeAt(i); if (c > 255) throw new DOMException("Failed to execute 'btoa' on 'Window': The string to be encoded contains characters outside of the Latin1 range.", 'InvalidCharacterError'); u[i] = c; } return b64enc(u); };
g.atob = function(s){ var u = b64dec(String(s).replace(/[\t\n\f\r ]/g, '').replace(/[-_]/g, '#')), o = ''; for (var i = 0; i < u.length; i++) o += String.fromCharCode(u[i]); return o; };

// ---------- AbortController / AbortSignal ----------
function AbortSignal(key){ if (key !== AbortSignal) throw new TypeError('Illegal constructor'); g.EventTarget.call(this); def(this, '_a', false); def(this, '_r', undefined); this.onabort = null; }
AbortSignal.prototype = Object.create(g.EventTarget.prototype, { constructor: { value: AbortSignal, writable: true, configurable: true } });
Object.defineProperties(AbortSignal.prototype, { aborted: { get: function(){ return this._a; }, configurable: true, enumerable: true }, reason: { get: function(){ return this._r; }, configurable: true, enumerable: true } });
AbortSignal.prototype.throwIfAborted = function(){ if (this._a) throw this._r; };
function sigAbort(s, r){ if (s._a) return; s._a = true; s._r = r === undefined ? new DOMException('This operation was aborted', 'AbortError') : r; s.dispatchEvent(new g.Event('abort')); }
AbortSignal.abort = function(r){ var s = new AbortSignal(AbortSignal); sigAbort(s, r); return s; };
AbortSignal.timeout = function(ms){ var s = new AbortSignal(AbortSignal); setTimeout(function(){ sigAbort(s, new DOMException('The operation timed out.', 'TimeoutError')); }, ms); return s; };
AbortSignal.any = function(list){ var s = new AbortSignal(AbortSignal); Array.from(list).forEach(function(x){ if (x._a) sigAbort(s, x._r); else x.addEventListener('abort', function(){ sigAbort(s, x._r); }); }); return s; };
g.AbortSignal = AbortSignal;
function AbortController(){ if (!(this instanceof AbortController)) throw new TypeError("Constructor AbortController requires 'new'"); def(this, '_s', new AbortSignal(AbortSignal)); }
Object.defineProperty(AbortController.prototype, 'signal', { get: function(){ return this._s; }, configurable: true, enumerable: true });
AbortController.prototype.abort = function(r){ sigAbort(this._s, r); };
g.AbortController = AbortController;

// ---------- structuredClone ----------
function sclone(v, seen){
  if (typeof v === 'function' || typeof v === 'symbol') throw new DOMException((typeof v === 'function' ? String(v).slice(0, 40) : String(v)) + ' could not be cloned.', 'DataCloneError');
  if (v === null || typeof v !== 'object') return v;
  if (seen.has(v)) return seen.get(v);
  var r, i;
  if (v instanceof Date) { r = new Date(v.getTime()); seen.set(v, r); return r; }
  if (v instanceof RegExp) { r = new RegExp(v.source, v.flags); seen.set(v, r); return r; }
  if (v instanceof ArrayBuffer) { r = v.slice(0); seen.set(v, r); return r; }
  if (ArrayBuffer.isView(v)) { var buf = sclone(v.buffer, seen); r = v instanceof DataView ? new DataView(buf, v.byteOffset, v.byteLength) : new v.constructor(buf, v.byteOffset, v.length); seen.set(v, r); return r; }
  if (v instanceof Map) { r = new Map(); seen.set(v, r); v.forEach(function(x, k){ r.set(sclone(k, seen), sclone(x, seen)); }); return r; }
  if (v instanceof Set) { r = new Set(); seen.set(v, r); v.forEach(function(x){ r.add(sclone(x, seen)); }); return r; }
  if (v instanceof Blob) { r = v instanceof File ? new File([v], v.name, { type: v.type, lastModified: v.lastModified }) : new Blob([v], { type: v.type }); seen.set(v, r); return r; }
  if (v instanceof Error) { var C = { EvalError: EvalError, RangeError: RangeError, ReferenceError: ReferenceError, SyntaxError: SyntaxError, TypeError: TypeError, URIError: URIError }[v.name] || Error; r = new C(v.message); if (v.stack) def(r, 'stack', v.stack); seen.set(v, r); return r; }
  if (v instanceof Boolean || v instanceof Number || v instanceof String) { r = Object(v.valueOf()); seen.set(v, r); return r; }
  if (typeof v.nodeType === 'number' && typeof v.nodeName === 'string') throw new DOMException('#<' + (v.constructor && v.constructor.name || 'Node') + '> could not be cloned.', 'DataCloneError');
  if (typeof Promise !== 'undefined' && v instanceof Promise || v instanceof WeakMap || v instanceof WeakSet) throw new DOMException('#<' + v.constructor.name + '> could not be cloned.', 'DataCloneError');
  if (Array.isArray(v)) { r = new Array(v.length); seen.set(v, r); for (i = 0; i < v.length; i++) if (i in v) r[i] = sclone(v[i], seen); return r; }
  r = {}; seen.set(v, r); Object.keys(v).forEach(function(k){ r[k] = sclone(v[k], seen); }); return r;
}
g.structuredClone = function(v, opts){ if (arguments.length === 0) throw new TypeError("Failed to execute 'structuredClone' on 'Window': 1 argument required, but only 0 present."); return sclone(v, new Map()); };
g.__sclone = g.structuredClone;
})();
