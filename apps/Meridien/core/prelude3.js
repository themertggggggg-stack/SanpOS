// ===================== prelude3: URL, anchors, crypto.subtle, streams, fetch/XHR, performance =====================
(function(){
'use strict';
var D = __dom, P = __P, g = globalThis;
function def(o, k, v){ Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false }); }
function later(f){ setTimeout(f, 0); }
var utf8enc = g.__utf8enc, utf8dec = g.__utf8dec, b64enc = g.__b64enc, b64dec = g.__b64dec, DOMException = g.DOMException;
g.__blobUrls = {};

// ---------- URLSearchParams ----------
function pctSp(s){ return encodeURIComponent(s).replace(/%20/g, '+').replace(/[!'()~]/g, function(c){ return '%' + c.charCodeAt(0).toString(16).toUpperCase(); }); }
function unSp(s){ s = s.replace(/\+/g, ' '); try { return decodeURIComponent(s); } catch(e){ return s.replace(/%([0-9a-fA-F]{2})/g, function(m, h){ return String.fromCharCode(parseInt(h, 16)); }); } }
function USP(init){
  if (!(this instanceof USP)) throw new TypeError("Constructor URLSearchParams requires 'new'");
  def(this, '_l', []); def(this, '_o', null);
  if (init === undefined || init === null) return;
  if (typeof init === 'object' || typeof init === 'function') {
    if (init instanceof USP) { this._l = init._l.map(function(p){ return [p[0], p[1]]; }); }
    else if (typeof init[Symbol.iterator] === 'function') { for (var e of init) { var pr = Array.from(e); if (pr.length !== 2) throw new TypeError("Failed to construct 'URLSearchParams': Sequence initializer must only contain pair elements"); this._l.push([String(pr[0]), String(pr[1])]); } }
    else Object.keys(init).forEach(function(k){ this._l.push([k, String(init[k])]); }, this);
  } else this._parse(String(init));
}
USP.prototype._parse = function(q){ var l = this._l = []; q = q.replace(/^\?/, ''); if (!q) return; q.split('&').forEach(function(p){ if (!p) return; var i = p.indexOf('='); l.push([unSp(i < 0 ? p : p.slice(0, i)), i < 0 ? '' : unSp(p.slice(i + 1))]); }); };
USP.prototype._u = function(){ if (this._o) this._o(this.toString()); };
Object.defineProperty(USP.prototype, 'size', { get: function(){ return this._l.length; }, configurable: true });
USP.prototype.append = function(k, v){ this._l.push([String(k), String(v)]); this._u(); };
USP.prototype.delete = function(k, v){ k = String(k); this._l = this._l.filter(function(p){ return !(p[0] === k && (v === undefined || p[1] === String(v))); }); this._u(); };
USP.prototype.get = function(k){ k = String(k); for (var i = 0; i < this._l.length; i++) if (this._l[i][0] === k) return this._l[i][1]; return null; };
USP.prototype.getAll = function(k){ k = String(k); return this._l.filter(function(p){ return p[0] === k; }).map(function(p){ return p[1]; }); };
USP.prototype.has = function(k, v){ k = String(k); return this._l.some(function(p){ return p[0] === k && (v === undefined || p[1] === String(v)); }); };
USP.prototype.set = function(k, v){ k = String(k); v = String(v); var f = false, out = []; this._l.forEach(function(p){ if (p[0] === k) { if (!f) { f = true; out.push([k, v]); } } else out.push(p); }); if (!f) out.push([k, v]); this._l = out; this._u(); };
USP.prototype.sort = function(){ this._l = this._l.map(function(p, i){ return [p, i]; }).sort(function(a, b){ return a[0][0] < b[0][0] ? -1 : a[0][0] > b[0][0] ? 1 : a[1] - b[1]; }).map(function(x){ return x[0]; }); this._u(); };
USP.prototype.forEach = function(f, t){ var l = this._l; for (var i = 0; i < l.length; i++) f.call(t, l[i][1], l[i][0], this); };
USP.prototype.keys = function(){ return this._l.map(function(p){ return p[0]; })[Symbol.iterator](); };
USP.prototype.values = function(){ return this._l.map(function(p){ return p[1]; })[Symbol.iterator](); };
USP.prototype.entries = USP.prototype[Symbol.iterator] = function(){ return this._l.map(function(p){ return [p[0], p[1]]; })[Symbol.iterator](); };
USP.prototype.toString = function(){ return this._l.map(function(p){ return pctSp(p[0]) + '=' + pctSp(p[1]); }).join('&'); };
Object.defineProperty(USP.prototype, Symbol.toStringTag, { value: 'URLSearchParams', configurable: true });
g.URLSearchParams = USP;

// ---------- URL ----------
var SPECIAL = { 'http:': '80', 'https:': '443', 'ws:': '80', 'wss:': '443', 'ftp:': '21', 'file:': '' };
function encPath(s){ return s.replace(/[^\x21-\x7e]|["<>`{}^|\\]/g, function(c){ if (c === '\\') return '/'; return encodeURIComponent(c).replace(/[!'()*]/g, function(x){ return '%' + x.charCodeAt(0).toString(16).toUpperCase(); }); }).replace(/%(?![0-9a-fA-F]{2})/g, '%25'); }
function encQuery(s, sp){ return s.replace(/[^\x21-\x7e]|["<>`{}|\\^]|'/g, function(c){ if (c === "'" ) return sp ? '%27' : c; return encodeURIComponent(c).replace(/[!'()*]/g, function(x){ return '%' + x.charCodeAt(0).toString(16).toUpperCase(); }); }); }
function normPath(p, special){
  if (!special && p.indexOf('/') !== 0) return p;
  var segs = p.split('/'), out = [];
  for (var i = 0; i < segs.length; i++) { var s = segs[i], l = s.toLowerCase(); if (l === '..' || l === '.%2e' || l === '%2e.' || l === '%2e%2e') { if (out.length > 1) out.pop(); if (i === segs.length - 1) out.push(''); } else if (l === '.' || l === '%2e') { if (i === segs.length - 1) out.push(''); } else out.push(s); }
  var r = out.join('/'); return r.charAt(0) === '/' ? r : '/' + r;
}
function parseAbs(s){
  var m = /^([a-zA-Z][a-zA-Z0-9+.\-]*):(.*)$/s.exec(s); if (!m) return null;
  var o = { protocol: m[1].toLowerCase() + ':', username: '', password: '', hostname: '', port: '', pathname: '', search: '', hash: '', opaque: false }, rest = m[2], h = rest.indexOf('#');
  if (h >= 0) { o.hash = rest.slice(h); rest = rest.slice(0, h); if (o.hash === '#') o.hash = ''; }
  var special = o.protocol in SPECIAL;
  if (special) rest = rest.replace(/\\/g, '/');
  var q = rest.indexOf('?'); if (q >= 0) { o.search = rest.slice(q); rest = rest.slice(0, q); if (o.search === '?') o.search = ''; }
  var hasAuth = rest.slice(0, 2) === '//';
  if (special && o.protocol !== 'file:') { rest = rest.replace(/^\/*/, ''); hasAuth = true; } else if (hasAuth) rest = rest.slice(2);
  if (hasAuth) {
    var sl = rest.indexOf('/'), auth = sl < 0 ? rest : rest.slice(0, sl); o.pathname = sl < 0 ? '' : rest.slice(sl);
    var at = auth.lastIndexOf('@'); if (at >= 0) { var ui = auth.slice(0, at), c = ui.indexOf(':'); o.username = c < 0 ? ui : ui.slice(0, c); o.password = c < 0 ? '' : ui.slice(c + 1); auth = auth.slice(at + 1); }
    var pm = /^(\[[^\]]*\]|[^:]*)(?::(\d*))?$/.exec(auth); if (!pm) return null;
    o.hostname = pm[1].toLowerCase(); o.port = pm[2] || '';
    if (special && !o.hostname && o.protocol !== 'file:') return null;
    if (o.port !== '' && +o.port > 65535) return null;
    if (o.port === SPECIAL[o.protocol] && o.port !== '') o.port = ''; else if (o.port) o.port = String(+o.port);
    o.pathname = normPath(encPath(o.pathname || (special ? '/' : '')), special);
  } else if (o.protocol === 'file:') { o.pathname = normPath(encPath(rest.charAt(0) === '/' ? rest : '/' + rest), true); }
  else if (rest.charAt(0) === '/') { o.pathname = normPath(encPath(rest), false); }
  else { o.opaque = true; o.pathname = rest.replace(/[\u0000-\u001f\u007f-￿]/g, function(c){ return encodeURIComponent(c); }); }
  o.search = encQuery(o.search, special); o.hash = o.hash.replace(/[ "<>`]|[^\x00-\x7f]/g, function(c){ return encodeURIComponent(c); });
  return o;
}
function mkhref(o){ var s = o.protocol; if (o.opaque) return s + o.pathname + o.search + o.hash; if (o.hostname !== '' || o.protocol in SPECIAL) { s += '//'; if (o.username || o.password) s += o.username + (o.password ? ':' + o.password : '') + '@'; s += o.hostname + (o.port ? ':' + o.port : ''); } return s + o.pathname + o.search + o.hash; }
function URL_(u, b){
  if (!(this instanceof URL_)) throw new TypeError("Constructor URL requires 'new'");
  if (arguments.length === 0) throw new TypeError("Failed to construct 'URL': 1 argument required, but only 0 present.");
  u = String(u).replace(/^[\u0000- ]+|[\u0000- ]+$/g, '').replace(/[\t\n\r]/g, '');
  var p = parseAbs(u);
  if (!p) {
    if (b === undefined) throw new TypeError("Failed to construct 'URL': Invalid URL");
    var bs = b instanceof URL_ ? b.href : String(b), bp = parseAbs(bs); if (!bp) throw new TypeError("Failed to construct 'URL': Invalid base URL");
    if (bp.opaque) { if (u.charAt(0) === '#') { bp.hash = u === '#' ? '' : u; p = bp; } else throw new TypeError("Failed to construct 'URL': Invalid URL"); }
    else {
      var special = bp.protocol in SPECIAL, x = special ? u.replace(/\\/g, '/') : u;
      p = { protocol: bp.protocol, username: bp.username, password: bp.password, hostname: bp.hostname, port: bp.port, pathname: bp.pathname, search: bp.search, hash: '', opaque: false };
      if (x.slice(0, 2) === '//') { var np = parseAbs(bp.protocol + x); if (!np) throw new TypeError("Failed to construct 'URL': Invalid URL"); p = np; }
      else if (x === '') { p.search = bp.search; }
      else {
        var hh = x.indexOf('#'), hash = '', rest = x; if (hh >= 0) { hash = x.slice(hh); rest = x.slice(0, hh); if (hash === '#') hash = ''; }
        var qq = rest.indexOf('?'), search = '', path = rest; if (qq >= 0) { search = rest.slice(qq); path = rest.slice(0, qq); if (search === '?') search = ''; }
        if (path === '') { p.search = qq >= 0 ? encQuery(search, special) : bp.search; }
        else { if (path.charAt(0) === '/') p.pathname = normPath(encPath(path), special); else { var dir = bp.pathname.slice(0, bp.pathname.lastIndexOf('/') + 1); p.pathname = normPath(encPath(dir + path), special); } p.search = encQuery(search, special); }
        p.hash = hash.replace(/[ "<>`]|[^\x00-\x7f]/g, function(c){ return encodeURIComponent(c); });
      }
    }
  }
  def(this, '_p', p);
  var self = this, sp = new USP(p.search); sp._o = function(q){ self._p.search = q ? '?' + q : ''; }; def(this, '_sp', sp);
}
function ugs(k){ return { get: function(){ return this._p[k]; }, enumerable: true, configurable: true }; }
Object.defineProperties(URL_.prototype, {
  href: { get: function(){ return mkhref(this._p); }, set: function(v){ var n = new URL_(v); this._p = n._p; this._sp._parse(this._p.search); }, enumerable: true, configurable: true },
  origin: { get: function(){ var p = this._p; if (p.protocol === 'blob:') { try { return new URL_(p.pathname).origin; } catch(e){ return 'null'; } } return (p.protocol in SPECIAL && p.protocol !== 'file:') ? p.protocol + '//' + p.hostname + (p.port ? ':' + p.port : '') : 'null'; }, enumerable: true, configurable: true },
  protocol: { get: function(){ return this._p.protocol; }, set: function(v){ v = String(v).replace(/:.*$/, '').toLowerCase(); if (/^[a-z][a-z0-9+.\-]*$/.test(v) && ((v + ':') in SPECIAL) === (this._p.protocol in SPECIAL)) { this._p.protocol = v + ':'; if (this._p.port === SPECIAL[this._p.protocol]) this._p.port = ''; } }, enumerable: true, configurable: true },
  username: { get: function(){ return this._p.username; }, set: function(v){ if (this._p.hostname) this._p.username = encodeURIComponent(String(v)); }, enumerable: true, configurable: true },
  password: { get: function(){ return this._p.password; }, set: function(v){ if (this._p.hostname) this._p.password = encodeURIComponent(String(v)); }, enumerable: true, configurable: true },
  host: { get: function(){ var p = this._p; return p.hostname + (p.port ? ':' + p.port : ''); }, set: function(v){ if (this._p.opaque) return; var m = /^([^:\/?#]*|\[[^\]]*\])(?::(\d*))?/.exec(String(v)); if (m && m[1]) { this._p.hostname = m[1].toLowerCase(); if (m[2] !== undefined && m[2] !== '') this._p.port = (m[2] === SPECIAL[this._p.protocol]) ? '' : String(+m[2]); } }, enumerable: true, configurable: true },
  hostname: { get: function(){ return this._p.hostname; }, set: function(v){ if (!this._p.opaque) { v = String(v).replace(/[:\/?#].*$/, '').toLowerCase(); if (v || !(this._p.protocol in SPECIAL)) this._p.hostname = v; } }, enumerable: true, configurable: true },
  port: { get: function(){ return this._p.port; }, set: function(v){ v = String(v); if (v === '') { this._p.port = ''; return; } var m = /^\d+/.exec(v); if (m && +m[0] <= 65535) this._p.port = (m[0] === SPECIAL[this._p.protocol]) ? '' : String(+m[0]); }, enumerable: true, configurable: true },
  pathname: { get: function(){ return this._p.pathname; }, set: function(v){ if (this._p.opaque) return; v = String(v).replace(/[?#]/g, function(c){ return encodeURIComponent(c); }); var sp = this._p.protocol in SPECIAL; if (sp) v = v.replace(/\\/g, '/'); this._p.pathname = normPath(encPath(v.charAt(0) === '/' ? v : '/' + v), sp); }, enumerable: true, configurable: true },
  search: { get: function(){ return this._p.search; }, set: function(v){ v = String(v); if (v === '') { this._p.search = ''; this._sp._parse(''); return; } if (v.charAt(0) === '?') v = v.slice(1); this._p.search = '?' + encQuery(v, this._p.protocol in SPECIAL); this._sp._parse(this._p.search); }, enumerable: true, configurable: true },
  searchParams: { get: function(){ return this._sp; }, enumerable: true, configurable: true },
  hash: { get: function(){ return this._p.hash; }, set: function(v){ v = String(v); if (v === '') { this._p.hash = ''; return; } if (v.charAt(0) === '#') v = v.slice(1); this._p.hash = '#' + v.replace(/[ "<>`]|[^\x00-\x7f]/g, function(c){ return encodeURIComponent(c); }); }, enumerable: true, configurable: true }
});
URL_.prototype.toString = URL_.prototype.toJSON = function(){ return this.href; };
Object.defineProperty(URL_.prototype, Symbol.toStringTag, { value: 'URL', configurable: true });
URL_.canParse = function(u, b){ try { new URL_(u, b); return true; } catch(e){ return false; } };
URL_.parse = function(u, b){ try { return new URL_(u, b); } catch(e){ return null; } };
URL_.createObjectURL = function(b){ var id = 'blob:' + (g.location && /^https?:/.test(g.location.origin) ? g.location.origin : 'null') + '/' + (g.crypto && g.crypto.randomUUID ? g.crypto.randomUUID() : Math.random().toString(36).slice(2)); g.__blobUrls[id] = b; return id; };
URL_.revokeObjectURL = function(u){ delete g.__blobUrls[String(u)]; };
g.URL = URL_;

// ---------- <a>/<area> URL parts ----------
(function(){
  var tgs = { A: 1, AREA: 1 };
  function isA(e){ return !!tgs[e.tagName]; }
  function parsed(e){ var h = e.href; try { return new URL_(h === undefined || h === '' ? '' : h, D.base()); } catch(x){ return null; } }
  function part(name, get, set){
    var old = Object.getOwnPropertyDescriptor(P, name);
    Object.defineProperty(P, name, { configurable: true, enumerable: true,
      get: function(){ if (!isA(this)) return old && old.get ? old.get.call(this) : undefined; if (!this.hasAttribute('href')) return ''; var u = parsed(this); return u ? get(u) : (name === 'protocol' ? ':' : ''); },
      set: function(v){ if (!isA(this)) { if (old && old.set) { old.set.call(this, v); return; } Object.defineProperty(this, name, { value: v, writable: true, configurable: true, enumerable: true }); return; } var u = parsed(this); if (!u) return; set(u, v); this.setAttribute('href', u.href); } });
  }
  ['protocol', 'username', 'password', 'host', 'hostname', 'port', 'pathname', 'search', 'hash'].forEach(function(n){ part(n, function(u){ return u[n]; }, function(u, v){ u[n] = v; }); });
  part('origin', function(u){ return u.origin; }, function(){});
  Object.defineProperty(P, 'relList', { configurable: true, get: function(){ return this.classList ? (this.__rl || (def(this, '__rl', { _e: this, contains: function(t){ return (' ' + (this._e.getAttribute('rel') || '') + ' ').indexOf(' ' + t + ' ') >= 0; }, add: function(t){ if (!this.contains(t)) this._e.setAttribute('rel', ((this._e.getAttribute('rel') || '') + ' ' + t).trim()); }, remove: function(t){ this._e.setAttribute('rel', (this._e.getAttribute('rel') || '').split(/\s+/).filter(function(x){ return x && x !== t; }).join(' ')); }, supports: function(){ return true; }, toString: function(){ return this._e.getAttribute('rel') || ''; } }), this.__rl)) : undefined; } });
})();

// ---------- SHA / HMAC ----------
function rotr(x, n){ return (x >>> n) | (x << (32 - n)); }
var K256 = new Uint32Array([0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2]);
function padMsg(u, blk, lenBytes){ var n = u.length, total = Math.ceil((n + 1 + lenBytes) / blk) * blk, m = new Uint8Array(total); m.set(u); m[n] = 0x80; var bits = n * 8; for (var i = 0; i < 8; i++) m[total - 1 - i] = Math.floor(bits / Math.pow(2, 8 * i)) & 255; return m; }
function sha256(u){
  var m = padMsg(u, 64, 8), h = new Uint32Array([0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]), w = new Uint32Array(64);
  for (var o = 0; o < m.length; o += 64) {
    for (var i = 0; i < 16; i++) w[i] = (m[o + 4 * i] << 24) | (m[o + 4 * i + 1] << 16) | (m[o + 4 * i + 2] << 8) | m[o + 4 * i + 3];
    for (i = 16; i < 64; i++) { var s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >>> 3), s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >>> 10); w[i] = (w[i - 16] + s0 + w[i - 7] + s1) | 0; }
    var a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], gg = h[6], hh = h[7];
    for (i = 0; i < 64; i++) { var S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25), ch = (e & f) ^ (~e & gg), t1 = (hh + S1 + ch + K256[i] + w[i]) | 0, S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22), mj = (a & b) ^ (a & c) ^ (b & c), t2 = (S0 + mj) | 0; hh = gg; gg = f; f = e; e = (d + t1) | 0; d = c; c = b; b = a; a = (t1 + t2) | 0; }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += gg; h[7] += hh;
  }
  var out = new Uint8Array(32); for (var j = 0; j < 8; j++) { out[4 * j] = h[j] >>> 24; out[4 * j + 1] = h[j] >>> 16; out[4 * j + 2] = h[j] >>> 8; out[4 * j + 3] = h[j]; } return out;
}
function sha1(u){
  var m = padMsg(u, 64, 8), h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE, h3 = 0x10325476, h4 = 0xC3D2E1F0, w = new Uint32Array(80);
  function rol(x, n){ return (x << n) | (x >>> (32 - n)); }
  for (var o = 0; o < m.length; o += 64) {
    for (var i = 0; i < 16; i++) w[i] = (m[o + 4 * i] << 24) | (m[o + 4 * i + 1] << 16) | (m[o + 4 * i + 2] << 8) | m[o + 4 * i + 3];
    for (i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    var a = h0, b = h1, c = h2, d = h3, e = h4;
    for (i = 0; i < 80; i++) { var f, k; if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; } else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; } else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; } else { f = b ^ c ^ d; k = 0xCA62C1D6; } var t = (rol(a, 5) + f + e + k + w[i]) | 0; e = d; d = c; c = rol(b, 30); b = a; a = t; }
    h0 = (h0 + a) | 0; h1 = (h1 + b) | 0; h2 = (h2 + c) | 0; h3 = (h3 + d) | 0; h4 = (h4 + e) | 0;
  }
  var hs = [h0, h1, h2, h3, h4], out = new Uint8Array(20); for (var j = 0; j < 5; j++) { out[4 * j] = hs[j] >>> 24; out[4 * j + 1] = hs[j] >>> 16; out[4 * j + 2] = hs[j] >>> 8; out[4 * j + 3] = hs[j]; } return out;
}
var K512 = null;
function sha512(u, is384){
  if (!K512) K512 = ['428a2f98d728ae22', '7137449123ef65cd', 'b5c0fbcfec4d3b2f', 'e9b5dba58189dbbc', '3956c25bf348b538', '59f111f1b605d019', '923f82a4af194f9b', 'ab1c5ed5da6d8118', 'd807aa98a3030242', '12835b0145706fbe', '243185be4ee4b28c', '550c7dc3d5ffb4e2', '72be5d74f27b896f', '80deb1fe3b1696b1', '9bdc06a725c71235', 'c19bf174cf692694', 'e49b69c19ef14ad2', 'efbe4786384f25e3', '0fc19dc68b8cd5b5', '240ca1cc77ac9c65', '2de92c6f592b0275', '4a7484aa6ea6e483', '5cb0a9dcbd41fbd4', '76f988da831153b5', '983e5152ee66dfab', 'a831c66d2db43210', 'b00327c898fb213f', 'bf597fc7beef0ee4', 'c6e00bf33da88fc2', 'd5a79147930aa725', '06ca6351e003826f', '142929670a0e6e70', '27b70a8546d22ffc', '2e1b21385c26c926', '4d2c6dfc5ac42aed', '53380d139d95b3df', '650a73548baf63de', '766a0abb3c77b2a8', '81c2c92e47edaee6', '92722c851482353b', 'a2bfe8a14cf10364', 'a81a664bbc423001', 'c24b8b70d0f89791', 'c76c51a30654be30', 'd192e819d6ef5218', 'd69906245565a910', 'f40e35855771202a', '106aa07032bbd1b8', '19a4c116b8d2d0c8', '1e376c085141ab53', '2748774cdf8eeb99', '34b0bcb5e19b48a8', '391c0cb3c5c95a63', '4ed8aa4ae3418acb', '5b9cca4f7763e373', '682e6ff3d6b2b8a3', '748f82ee5defb2fc', '78a5636f43172f60', '84c87814a1f0ab72', '8cc702081a6439ec', '90befffa23631e28', 'a4506cebde82bde9', 'bef9a3f7b2c67915', 'c67178f2e372532b', 'ca273eceea26619c', 'd186b8c721c0c207', 'eada7dd6cde0eb1e', 'f57d4f7fee6ed178', '06f067aa72176fba', '0a637dc5a2c898a6', '113f9804bef90dae', '1b710b35131c471b', '28db77f523047d84', '32caab7b40c72493', '3c9ebe0a15c9bebc', '431d67c49c100d4c', '4cc5d4becb3e42b6', '597f299cfc657e2a', '5fcb6fab3ad6faec', '6c44198c4a475817'].map(function(x){ return BigInt('0x' + x); });
  var M = 0xFFFFFFFFFFFFFFFFn, m = padMsg(u, 128, 16), h = is384 ? ['cbbb9d5dc1059ed8', '629a292a367cd507', '9159015a3070dd17', '152fecd8f70e5939', '67332667ffc00b31', '8eb44a8768581511', 'db0c2e0d64f98fa7', '47b5481dbefa4fa4'] : ['6a09e667f3bcc908', 'bb67ae8584caa73b', '3c6ef372fe94f82b', 'a54ff53a5f1d36f1', '510e527fade682d1', '9b05688c2b3e6c1f', '1f83d9abfb41bd6b', '5be0cd19137e2179'];
  h = h.map(function(x){ return BigInt('0x' + x); });
  function rr(x, n){ return ((x >> BigInt(n)) | (x << BigInt(64 - n))) & M; }
  var w = new Array(80);
  for (var o = 0; o < m.length; o += 128) {
    for (var i = 0; i < 16; i++) { var v = 0n; for (var k = 0; k < 8; k++) v = (v << 8n) | BigInt(m[o + 8 * i + k]); w[i] = v; }
    for (i = 16; i < 80; i++) { var s0 = rr(w[i - 15], 1) ^ rr(w[i - 15], 8) ^ (w[i - 15] >> 7n), s1 = rr(w[i - 2], 19) ^ rr(w[i - 2], 61) ^ (w[i - 2] >> 6n); w[i] = (w[i - 16] + s0 + w[i - 7] + s1) & M; }
    var a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], gg = h[6], hh = h[7];
    for (i = 0; i < 80; i++) { var S1 = rr(e, 14) ^ rr(e, 18) ^ rr(e, 41), ch = (e & f) ^ (~e & M & gg), t1 = (hh + S1 + ch + K512[i] + w[i]) & M, S0 = rr(a, 28) ^ rr(a, 34) ^ rr(a, 39), mj = (a & b) ^ (a & c) ^ (b & c), t2 = (S0 + mj) & M; hh = gg; gg = f; f = e; e = (d + t1) & M; d = c; c = b; b = a; a = (t1 + t2) & M; }
    h[0] = (h[0] + a) & M; h[1] = (h[1] + b) & M; h[2] = (h[2] + c) & M; h[3] = (h[3] + d) & M; h[4] = (h[4] + e) & M; h[5] = (h[5] + f) & M; h[6] = (h[6] + gg) & M; h[7] = (h[7] + hh) & M;
  }
  var n = is384 ? 6 : 8, out = new Uint8Array(n * 8); for (var j = 0; j < n; j++) for (var q = 0; q < 8; q++) out[8 * j + q] = Number((h[j] >> BigInt(56 - 8 * q)) & 255n); return out;
}
var HASH = { 'SHA-1': { f: sha1, b: 64 }, 'SHA-256': { f: sha256, b: 64 }, 'SHA-384': { f: function(u){ return sha512(u, true); }, b: 128 }, 'SHA-512': { f: function(u){ return sha512(u, false); }, b: 128 } };
function hashName(a){ var n = typeof a === 'string' ? a : (a && a.name); n = String(n || '').toUpperCase().replace(/^SHA(\d)/, 'SHA-$1'); if (!HASH[n]) throw new DOMException('Unrecognized name.', 'NotSupportedError'); return n; }
function hmac(hn, key, msg){ var H = HASH[hn], k = key.length > H.b ? H.f(key) : key, ip = new Uint8Array(H.b + msg.length), op = new Uint8Array(H.b + (hn === 'SHA-1' ? 20 : hn === 'SHA-256' ? 32 : hn === 'SHA-384' ? 48 : 64)); for (var i = 0; i < H.b; i++) { var kb = i < k.length ? k[i] : 0; ip[i] = kb ^ 0x36; op[i] = kb ^ 0x5c; } ip.set(msg, H.b); op.set(H.f(ip), H.b); return H.f(op); }
function bytesOf(d){ if (d instanceof ArrayBuffer) return new Uint8Array(d); if (ArrayBuffer.isView(d)) return new Uint8Array(d.buffer, d.byteOffset, d.byteLength); throw new TypeError('The provided value is not of type (ArrayBuffer or ArrayBufferView)'); }
function CryptoKey(){ throw new TypeError('Illegal constructor'); }
function mkKey(algo, raw, usages, ext, type){ var k = Object.create(CryptoKey.prototype); def(k, '_raw', raw); Object.defineProperties(k, { type: { value: type || 'secret', enumerable: true }, extractable: { value: !!ext, enumerable: true }, algorithm: { value: algo, enumerable: true }, usages: { value: usages || [], enumerable: true } }); return k; }
var subtle = {
  digest: function(a, d){ return new Promise(function(res){ var n = hashName(a); res(HASH[n].f(bytesOf(d).slice()).buffer); }); },
  importKey: function(fmt, data, algo, ext, usages){ return new Promise(function(res){ var an = typeof algo === 'string' ? algo : algo.name, raw; if (fmt === 'raw') raw = bytesOf(data).slice(); else if (fmt === 'jwk') raw = b64dec(data.k); else throw new DOMException('Unsupported import format', 'NotSupportedError'); var ao = typeof algo === 'string' ? { name: algo } : algo; if (/^hmac$/i.test(an)) { ao = { name: 'HMAC', hash: { name: hashName(algo.hash) }, length: raw.length * 8 }; } else if (/^pbkdf2$/i.test(an)) ao = { name: 'PBKDF2' }; else throw new DOMException('Unrecognized algorithm name', 'NotSupportedError'); res(mkKey(ao, raw, usages, ext)); }); },
  exportKey: function(fmt, key){ return new Promise(function(res){ if (!key.extractable) throw new DOMException('key is not extractable', 'InvalidAccessError'); if (fmt === 'raw') res(key._raw.slice().buffer); else if (fmt === 'jwk') res({ kty: 'oct', k: b64enc(key._raw).replace(/=/g, '').replace(/\+/g, '-').replace(/\//g, '_'), alg: 'HS' + key.algorithm.hash.name.slice(4), ext: true, key_ops: key.usages }); else throw new DOMException('Unsupported export format', 'NotSupportedError'); }); },
  generateKey: function(algo, ext, usages){ return new Promise(function(res){ if (!/^hmac$/i.test(algo.name)) throw new DOMException('Unrecognized algorithm name', 'NotSupportedError'); var hn = hashName(algo.hash), len = (algo.length || HASH[hn].b * 8) / 8, raw = new Uint8Array(len); g.crypto.getRandomValues(raw); res(mkKey({ name: 'HMAC', hash: { name: hn }, length: len * 8 }, raw, usages, ext)); }); },
  sign: function(algo, key, data){ return new Promise(function(res){ res(hmac(key.algorithm.hash.name, key._raw, bytesOf(data)).buffer); }); },
  verify: function(algo, key, sig, data){ return new Promise(function(res){ var m = hmac(key.algorithm.hash.name, key._raw, bytesOf(data)), s = bytesOf(sig), ok = m.length === s.length; for (var i = 0; ok && i < m.length; i++) if (m[i] !== s[i]) ok = false; res(ok); }); },
  deriveBits: function(algo, key, len){ return new Promise(function(res){ if (!/^pbkdf2$/i.test(algo.name)) throw new DOMException('Unrecognized algorithm name', 'NotSupportedError'); var hn = hashName(algo.hash), salt = bytesOf(algo.salt), it = algo.iterations, hl = HASH[hn].f(new Uint8Array(1)).length, nb = Math.ceil(len / 8 / hl), out = new Uint8Array(nb * hl); for (var b = 1; b <= nb; b++) { var s = new Uint8Array(salt.length + 4); s.set(salt); s[salt.length + 3] = b; var u = hmac(hn, key._raw, s), t = u.slice(); for (var i = 1; i < it; i++) { u = hmac(hn, key._raw, u); for (var j = 0; j < t.length; j++) t[j] ^= u[j]; } out.set(t, (b - 1) * hl); } res(out.slice(0, len / 8).buffer); }); },
  encrypt: function(){ return Promise.reject(new DOMException('Algorithm not supported', 'NotSupportedError')); }, decrypt: function(){ return Promise.reject(new DOMException('Algorithm not supported', 'NotSupportedError')); }
};
function SubtleCrypto(){ throw new TypeError('Illegal constructor'); }
Object.keys(subtle).forEach(function(k){ SubtleCrypto.prototype[k] = subtle[k]; }); var subtleObj = Object.create(SubtleCrypto.prototype);
g.SubtleCrypto = SubtleCrypto; g.CryptoKey = CryptoKey;
if (g.crypto) { Object.defineProperty(g.crypto, 'subtle', { value: subtleObj, configurable: true, enumerable: true }); var grv = g.crypto.getRandomValues; g.crypto.getRandomValues = function(a){ if (!ArrayBuffer.isView(a) || a instanceof Float32Array || a instanceof Float64Array || a instanceof DataView) throw new DOMException("Failed to execute 'getRandomValues' on 'Crypto': The provided ArrayBufferView is of type 'Float', which is not an integer array type.", 'TypeMismatchError'); if (a.byteLength > 65536) throw new DOMException("The ArrayBufferView's byte length (" + a.byteLength + ') exceeds the number of bytes of entropy available via this API (65536).', 'QuotaExceededError'); return grv.call(this, a); }; }
g.__sha256 = sha256;

// ---------- streams ----------
function Q(){ this.a = []; }
function ReadableStream(src, strat){
  if (!(this instanceof ReadableStream)) throw new TypeError("Constructor ReadableStream requires 'new'");
  src = src || {}; var self = this, hwm = strat && strat.highWaterMark !== undefined ? strat.highWaterMark : 1, size = strat && strat.size || function(){ return 1; };
  var st = { q: [], reqs: [], closed: false, closeReq: false, err: undefined, errored: false, reader: null, pulling: false, again: false, started: false, hwm: hwm, size: size, src: src, qsize: 0 };
  def(this, '_s', st);
  var ctl = { enqueue: function(c){ if (st.closeReq || st.closed) throw new TypeError('Cannot enqueue a chunk into a closed readable stream'); if (st.reqs.length) st.reqs.shift().res({ value: c, done: false }); else { st.q.push(c); st.qsize += st.size(c); } pull(); }, close: function(){ if (st.closeReq || st.closed) throw new TypeError('Cannot close a closed readable stream'); st.closeReq = true; if (!st.q.length) fin(); }, error: function(e){ rerr(e); }, get desiredSize(){ return st.errored ? null : st.closed ? 0 : st.hwm - st.qsize; } };
  function fin(){ st.closed = true; st.reqs.splice(0).forEach(function(r){ r.res({ value: undefined, done: true }); }); if (st.reader) st.reader._cres(); }
  function rerr(e){ if (st.closed || st.errored) return; st.errored = true; st.err = e; st.q = []; st.reqs.splice(0).forEach(function(r){ r.rej(e); }); if (st.reader) st.reader._crej(e); }
  function pull(){ if (!st.started || st.closeReq || st.closed || st.errored || !src.pull) return; if (!(st.reqs.length || st.hwm - st.qsize > 0)) return; if (st.pulling) { st.again = true; return; } st.pulling = true; Promise.resolve().then(function(){ return src.pull(ctl); }).then(function(){ st.pulling = false; if (st.again) { st.again = false; pull(); } }, function(e){ rerr(e); }); }
  st.pull = pull; st.ctl = ctl; st.fin = fin; st.rerr = rerr;
  try { var r = src.start ? src.start(ctl) : undefined; Promise.resolve(r).then(function(){ st.started = true; pull(); }, function(e){ rerr(e); }); } catch(e){ rerr(e); st.started = true; }
}
Object.defineProperty(ReadableStream.prototype, 'locked', { get: function(){ return !!this._s.reader; }, configurable: true });
function Reader(stream){ var st = stream._s; if (st.reader) throw new TypeError('ReadableStream is locked'); st.reader = this; def(this, '_st', st); def(this, '_stream', stream); var self = this; def(this, 'closed', new Promise(function(a, b){ self._cres = a; self._crej = b; })); this.closed.catch(function(){}); if (st.closed) this._cres(); else if (st.errored) this._crej(st.err); }
Reader.prototype.read = function(){ var st = this._st; if (st.reader !== this) return Promise.reject(new TypeError('This readable stream reader has been released and cannot be used to read from its previous owner stream')); if (st.q.length) { var c = st.q.shift(); st.qsize -= st.size(c); if (st.closeReq && !st.q.length) st.fin(); else st.pull(); return Promise.resolve({ value: c, done: false }); } if (st.closed) return Promise.resolve({ value: undefined, done: true }); if (st.errored) return Promise.reject(st.err); return new Promise(function(res, rej){ st.reqs.push({ res: res, rej: rej }); st.pull(); }); };
Reader.prototype.cancel = function(r){ var st = this._st; if (st.errored) return Promise.reject(st.err); if (st.closed) return Promise.resolve(); st.q = []; st.qsize = 0; st.fin(); var s = st.src; return Promise.resolve(s.cancel ? s.cancel(r) : undefined).then(function(){}); };
Reader.prototype.releaseLock = function(){ var st = this._st; if (st.reader !== this) return; st.reader.closed.catch(function(){}); st.reader = null; st.reqs.splice(0).forEach(function(r){ r.rej(new TypeError('Reader released')); }); };
g.ReadableStreamDefaultReader = Reader; g.ReadableStreamBYOBReader = Reader;
ReadableStream.prototype.getReader = function(o){ return new Reader(this); };
ReadableStream.prototype.cancel = function(r){ if (this._s.reader) return Promise.reject(new TypeError('Cannot cancel a locked stream')); return new Reader(this).cancel(r); };
ReadableStream.prototype.tee = function(){ var rd = this.getReader(), c1, c2, done = false; function pump(){ return rd.read().then(function(r){ if (r.done) { if (c1) { try { c1.close(); } catch(e){} } if (c2) { try { c2.close(); } catch(e){} } return; } c1.enqueue(r.value); c2.enqueue(r.value); }); } var a = new ReadableStream({ start: function(c){ c1 = c; }, pull: pump }), b = new ReadableStream({ start: function(c){ c2 = c; }, pull: pump }); return [a, b]; };
ReadableStream.prototype.pipeTo = function(dest, o){ var rd = this.getReader(), w = dest.getWriter(); function step(){ return rd.read().then(function(r){ if (r.done) { return (o && o.preventClose) ? undefined : w.close(); } return w.write(r.value).then(step); }); } return step().then(function(){ w.releaseLock(); rd.releaseLock(); }, function(e){ rd.releaseLock(); try { w.abort(e); } catch(x){} throw e; }); };
ReadableStream.prototype.pipeThrough = function(t, o){ this.pipeTo(t.writable, o).catch(function(){}); return t.readable; };
ReadableStream.prototype.values = ReadableStream.prototype[Symbol.asyncIterator] = function(){ var rd = this.getReader(); return { next: function(){ return rd.read().then(function(r){ if (r.done) rd.releaseLock(); return r; }); }, return: function(v){ rd.releaseLock(); return Promise.resolve({ value: v, done: true }); }, [Symbol.asyncIterator]: function(){ return this; } }; };
ReadableStream.from = function(it){ var iter = it[Symbol.asyncIterator] ? it[Symbol.asyncIterator]() : it[Symbol.iterator](); return new ReadableStream({ pull: function(c){ return Promise.resolve(iter.next()).then(function(r){ if (r.done) c.close(); else c.enqueue(r.value); }); }, cancel: function(r){ if (iter.return) return iter.return(r); } }); };
g.ReadableStream = ReadableStream;
function WritableStream(sink, strat){
  if (!(this instanceof WritableStream)) throw new TypeError("Constructor WritableStream requires 'new'"); sink = sink || {};
  var st = { sink: sink, chain: Promise.resolve(), closed: false, err: undefined, errored: false, writer: null, hwm: strat && strat.highWaterMark !== undefined ? strat.highWaterMark : 1, inflight: 0 }; def(this, '_s', st);
  var ctl = { error: function(e){ st.errored = true; st.err = e; }, signal: new g.AbortController().signal }; st.ctl = ctl;
  st.chain = Promise.resolve().then(function(){ return sink.start ? sink.start(ctl) : undefined; }).catch(function(e){ st.errored = true; st.err = e; });
}
Object.defineProperty(WritableStream.prototype, 'locked', { get: function(){ return !!this._s.writer; }, configurable: true });
function Writer(ws){ var st = ws._s; if (st.writer) throw new TypeError('WritableStream is locked'); st.writer = this; def(this, '_st', st); var self = this; def(this, 'closed', new Promise(function(a, b){ self._cres = a; self._crej = b; })); this.closed.catch(function(){}); def(this, 'ready', Promise.resolve()); }
Object.defineProperty(Writer.prototype, 'desiredSize', { get: function(){ return this._st.errored ? null : this._st.hwm - this._st.inflight; }, configurable: true });
Writer.prototype.write = function(c){ var st = this._st; if (st.errored) return Promise.reject(st.err); if (st.closed) return Promise.reject(new TypeError('The stream is closed')); st.inflight++; var p = st.chain.then(function(){ if (st.errored) throw st.err; return st.sink.write ? st.sink.write(c, st.ctl) : undefined; }).then(function(){ st.inflight--; }, function(e){ st.inflight--; st.errored = true; st.err = e; throw e; }); st.chain = p.catch(function(){}); return p; };
Writer.prototype.close = function(){ var st = this._st, w = this; if (st.closed) return Promise.reject(new TypeError('The stream is closed')); st.closed = true; return st.chain.then(function(){ if (st.errored) throw st.err; return st.sink.close ? st.sink.close() : undefined; }).then(function(){ w._cres(); }, function(e){ w._crej(e); throw e; }); };
Writer.prototype.abort = function(r){ var st = this._st; st.errored = true; st.err = r; return Promise.resolve(st.sink.abort ? st.sink.abort(r) : undefined).then(function(){}); };
Writer.prototype.releaseLock = function(){ if (this._st.writer === this) this._st.writer = null; };
g.WritableStreamDefaultWriter = Writer;
WritableStream.prototype.getWriter = function(){ return new Writer(this); };
WritableStream.prototype.abort = function(r){ return new Writer(this).abort(r); }; WritableStream.prototype.close = function(){ return new Writer(this).close(); };
g.WritableStream = WritableStream;
function TransformStream(tr, ws, rs){
  tr = tr || {}; var rc, self = this;
  var readable = new ReadableStream({ start: function(c){ rc = c; }, pull: function(){ }, cancel: function(){} }, rs || { highWaterMark: 0 });
  var tctl = { enqueue: function(c){ rc.enqueue(c); }, error: function(e){ rc.error(e); }, terminate: function(){ try { rc.close(); } catch(e){} }, get desiredSize(){ return rc.desiredSize; } };
  var writable = new WritableStream({ start: function(){ return tr.start ? tr.start(tctl) : undefined; }, write: function(c){ if (tr.transform) return tr.transform(c, tctl); tctl.enqueue(c); }, close: function(){ return Promise.resolve(tr.flush ? tr.flush(tctl) : undefined).then(function(){ try { rc.close(); } catch(e){} }); }, abort: function(r){ rc.error(r); } }, ws);
  readable._s.hwm = rs && rs.highWaterMark !== undefined ? rs.highWaterMark : 0;
  Object.defineProperties(this, { readable: { value: readable, enumerable: true }, writable: { value: writable, enumerable: true } });
}
g.TransformStream = TransformStream;
g.CountQueuingStrategy = function(o){ this.highWaterMark = o.highWaterMark; this.size = function(){ return 1; }; };
g.ByteLengthQueuingStrategy = function(o){ this.highWaterMark = o.highWaterMark; this.size = function(c){ return c.byteLength; }; };
g.TextDecoderStream = function(label, o){ var d = new g.TextDecoder(label, o); var t = new TransformStream({ transform: function(c, k){ var s = d.decode(c, { stream: true }); if (s) k.enqueue(s); }, flush: function(k){ var s = d.decode(); if (s) k.enqueue(s); } }); this.readable = t.readable; this.writable = t.writable; this.encoding = d.encoding; };
g.TextEncoderStream = function(){ var t = new TransformStream({ transform: function(c, k){ k.enqueue(utf8enc(c)); } }); this.readable = t.readable; this.writable = t.writable; this.encoding = 'utf-8'; };
function readAll(stream){ var rd = stream.getReader(), chunks = []; function step(){ return rd.read().then(function(r){ if (r.done) return chunks; chunks.push(r.value); return step(); }); } return step(); }
function joinChunks(chunks){ var strs = chunks.some(function(c){ return typeof c === 'string'; }); if (strs) { var u = chunks.map(function(c){ return typeof c === 'string' ? utf8enc(c) : bytesOf(c); }); chunks = u; } else chunks = chunks.map(function(c){ return bytesOf(c); }); var n = 0; chunks.forEach(function(c){ n += c.length; }); var out = new Uint8Array(n), o = 0; chunks.forEach(function(c){ out.set(c, o); o += c.length; }); return out; }

// ---------- Headers ----------
function Headers(init){
  if (!(this instanceof Headers)) throw new TypeError("Constructor Headers requires 'new'"); def(this, '_m', {}); def(this, '_o', []);
  if (init === undefined || init === null) return;
  if (init instanceof Headers) init.forEach(function(v, k){ this.append(k, v); }, this);
  else if (typeof init[Symbol.iterator] === 'function') { for (var p of init) { p = Array.from(p); if (p.length !== 2) throw new TypeError("Failed to construct 'Headers': Invalid value"); this.append(p[0], p[1]); } }
  else Object.keys(init).forEach(function(k){ this.append(k, init[k]); }, this);
}
function hname(n){ n = String(n); if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(n)) throw new TypeError("Failed to execute 'Headers': Invalid name"); return n.toLowerCase(); }
Headers.prototype.append = function(k, v){ k = hname(k); v = String(v).replace(/^[\t\n\r ]+|[\t\n\r ]+$/g, ''); if (k in this._m) this._m[k] += ', ' + v; else { this._m[k] = v; this._o.push(k); } };
Headers.prototype.set = function(k, v){ k = hname(k); v = String(v).replace(/^[\t\n\r ]+|[\t\n\r ]+$/g, ''); if (!(k in this._m)) this._o.push(k); this._m[k] = v; };
Headers.prototype.get = function(k){ k = hname(k); return k in this._m ? this._m[k] : null; };
Headers.prototype.has = function(k){ return hname(k) in this._m; };
Headers.prototype.delete = function(k){ k = hname(k); if (k in this._m) { delete this._m[k]; this._o = this._o.filter(function(x){ return x !== k; }); } };
Headers.prototype.getSetCookie = function(){ return this._m['set-cookie'] ? [this._m['set-cookie']] : []; };
Headers.prototype._sorted = function(){ var m = this._m; return this._o.slice().sort().map(function(k){ return [k, m[k]]; }); };
Headers.prototype.forEach = function(f, t){ this._sorted().forEach(function(p){ f.call(t, p[1], p[0], this); }, this); };
Headers.prototype.entries = Headers.prototype[Symbol.iterator] = function(){ return this._sorted()[Symbol.iterator](); };
Headers.prototype.keys = function(){ return this._sorted().map(function(p){ return p[0]; })[Symbol.iterator](); };
Headers.prototype.values = function(){ return this._sorted().map(function(p){ return p[1]; })[Symbol.iterator](); };
g.Headers = Headers;

// ---------- body mixin ----------
var STATUS_TEXT = { 200: 'OK', 201: 'Created', 202: 'Accepted', 204: 'No Content', 206: 'Partial Content', 301: 'Moved Permanently', 302: 'Found', 303: 'See Other', 304: 'Not Modified', 307: 'Temporary Redirect', 308: 'Permanent Redirect', 400: 'Bad Request', 401: 'Unauthorized', 403: 'Forbidden', 404: 'Not Found', 405: 'Method Not Allowed', 409: 'Conflict', 410: 'Gone', 418: "I'm a teapot", 422: 'Unprocessable Entity', 429: 'Too Many Requests', 500: 'Internal Server Error', 501: 'Not Implemented', 502: 'Bad Gateway', 503: 'Service Unavailable', 504: 'Gateway Timeout' };
// a body is kept as { s: string } (already-decoded text), { u: Uint8Array }, { st: ReadableStream } or null
function normBody(b){
  if (b === undefined || b === null) return { b: null, ct: null };
  if (typeof b === 'string') return { b: { s: b }, ct: 'text/plain;charset=UTF-8' };
  if (b instanceof USP) return { b: { s: b.toString() }, ct: 'application/x-www-form-urlencoded;charset=UTF-8' };
  if (b instanceof g.Blob) return { b: { u: b._u }, ct: b.type || null };
  if (b instanceof ArrayBuffer || ArrayBuffer.isView(b)) return { b: { u: bytesOf(b).slice() }, ct: null };
  if (b instanceof g.FormData) { var mp = multipart(b); return { b: { u: mp.u }, ct: 'multipart/form-data; boundary=' + mp.bd }; }
  if (b instanceof ReadableStream) return { b: { st: b }, ct: null };
  return { b: { s: String(b) }, ct: 'text/plain;charset=UTF-8' };
}
function multipart(fd){
  var bd = '----MeridienFormBoundary' + Math.random().toString(36).slice(2) + Math.random().toString(36).slice(2), parts = [];
  function esc(s){ return String(s).replace(/\r?\n/g, '%0D%0A').replace(/"/g, '%22'); }
  fd.forEach(function(v, k){ if (v instanceof g.Blob) { var nm = v instanceof g.File ? v.name : 'blob'; parts.push(utf8enc('--' + bd + '\r\nContent-Disposition: form-data; name="' + esc(k) + '"; filename="' + esc(nm) + '"\r\nContent-Type: ' + (v.type || 'application/octet-stream') + '\r\n\r\n'), v._u, utf8enc('\r\n')); } else parts.push(utf8enc('--' + bd + '\r\nContent-Disposition: form-data; name="' + esc(k) + '"\r\n\r\n' + String(v).replace(/\r?\n/g, '\r\n') + '\r\n')); });
  parts.push(utf8enc('--' + bd + '--\r\n')); return { bd: bd, u: joinChunks(parts) };
}
function bodyBytes(o){ var b = o._body; if (!b) return Promise.resolve(new Uint8Array(0)); if (b.u) return Promise.resolve(b.u); if (b.s !== undefined) return Promise.resolve(utf8enc(b.s)); return readAll(b.st).then(joinChunks); }
function bodyText(o){ var b = o._body; if (!b) return Promise.resolve(''); if (b.s !== undefined) return Promise.resolve(b.s); return bodyBytes(o).then(function(u){ return new g.TextDecoder().decode(u); }); }
function consume(o){ if (o.bodyUsed) return Promise.reject(new TypeError("Failed to execute 'text' on 'Response': body stream already read")); if (o._body && o._body.st && o._body.st.locked) return Promise.reject(new TypeError('body stream is locked')); def(o, '_used', true); return null; }
function parseForm(text, ct){
  var fd = new g.FormData(); ct = ct || '';
  if (/multipart\/form-data/i.test(ct)) { var bm = /boundary=("?)([^";]+)\1/i.exec(ct); if (bm) text.split('--' + bm[2]).slice(1, -1).forEach(function(part){ var i = part.indexOf('\r\n\r\n'); if (i < 0) return; var head = part.slice(0, i), body = part.slice(i + 4).replace(/\r\n$/, ''), nm = /name="([^"]*)"/.exec(head), fn = /filename="([^"]*)"/.exec(head); if (!nm) return; if (fn) { var tm = /Content-Type:\s*([^\r\n]+)/i.exec(head); fd.append(nm[1], new g.File([body], fn[1], { type: tm ? tm[1] : '' })); } else fd.append(nm[1], body); }); }
  else new USP(text).forEach(function(v, k){ fd.append(k, v); });
  return fd;
}
function Body(proto){
  Object.defineProperty(proto, 'body', { get: function(){ var b = this._body; if (!b) return null; if (!b.st) { var u = b.u || utf8enc(b.s), sent = false; b.st = new ReadableStream({ pull: function(c){ if (!sent && u.length) c.enqueue(u.slice()); sent = true; c.close(); } }); delete b.u; delete b.s; b.wasBuf = true; } return b.st; }, configurable: true, enumerable: true });
  Object.defineProperty(proto, 'bodyUsed', { get: function(){ return !!this._used; }, configurable: true, enumerable: true });
  proto.text = function(){ var e = consume(this); if (e) return e; return bodyText(this); };
  proto.arrayBuffer = function(){ var e = consume(this); if (e) return e; return bodyBytes(this).then(function(u){ return u.slice().buffer; }); };
  proto.bytes = function(){ var e = consume(this); if (e) return e; return bodyBytes(this).then(function(u){ return u.slice(); }); };
  proto.blob = function(){ var e = consume(this), ct = this.headers.get('content-type') || ''; if (e) return e; return bodyBytes(this).then(function(u){ return new g.Blob([u], { type: ct }); }); };
  proto.json = function(){ var e = consume(this); if (e) return e; return bodyText(this).then(function(t){ return JSON.parse(t); }); };
  proto.formData = function(){ var e = consume(this), ct = this.headers.get('content-type'); if (e) return e; return bodyText(this).then(function(t){ return parseForm(t, ct); }); };
}
// ---------- Request / Response ----------
function Request(input, init){
  if (!(this instanceof Request)) throw new TypeError("Constructor Request requires 'new'"); if (arguments.length === 0) throw new TypeError("Failed to construct 'Request': 1 argument required, but only 0 present."); init = init || {};
  var r = input instanceof Request ? input : null, url, nb;
  url = r ? r.url : (input instanceof URL_ ? input.href : String(input));
  try { url = new URL_(url, D.base()).href; } catch(e){ throw new TypeError("Failed to construct 'Request': Failed to parse URL from " + url); }
  var m = String(init.method !== undefined ? init.method : (r ? r.method : 'GET')); var um = m.toUpperCase(); if (/^(GET|HEAD|POST|PUT|DELETE|OPTIONS|PATCH)$/.test(um)) m = um;
  var hd = new Headers(init.headers !== undefined ? init.headers : (r ? r.headers : undefined));
  if ((m === 'GET' || m === 'HEAD') && (init.body != null)) throw new TypeError("Failed to construct 'Request': Request with GET/HEAD method cannot have body.");
  if (init.body !== undefined && init.body !== null) { nb = normBody(init.body); if (nb.ct && !hd.has('content-type')) hd.set('content-type', nb.ct); def(this, '_body', nb.b); } else if (r && r._body && !(m === 'GET' || m === 'HEAD')) { if (r.bodyUsed) throw new TypeError('Request body is already used'); def(this, '_body', r._body); def(r, '_used', true); } else def(this, '_body', null);
  def(this, '_used', false);
  var sig = init.signal !== undefined ? init.signal : (r ? r.signal : null); if (!sig) sig = new g.AbortController().signal;
  var props = { url: url, method: m, headers: hd, signal: sig, credentials: init.credentials || (r && r.credentials) || 'same-origin', mode: init.mode || (r && r.mode) || 'cors', cache: init.cache || (r && r.cache) || 'default', redirect: init.redirect || (r && r.redirect) || 'follow', referrer: init.referrer !== undefined ? init.referrer : (r ? r.referrer : 'about:client'), referrerPolicy: init.referrerPolicy || (r && r.referrerPolicy) || '', integrity: init.integrity || (r && r.integrity) || '', keepalive: !!init.keepalive, destination: '', duplex: 'half' };
  Object.keys(props).forEach(function(k){ Object.defineProperty(this, k, { value: props[k], enumerable: true, configurable: true }); }, this);
}
Body(Request.prototype);
Request.prototype.clone = function(){ if (this.bodyUsed) throw new TypeError('Failed to execute \'clone\' on \'Request\': Request body is already used'); var o = { method: this.method, headers: this.headers, signal: this.signal, credentials: this.credentials, mode: this.mode, cache: this.cache, redirect: this.redirect }; var c = new Request(this.url, o); if (this._body) { var b = this._body; if (b.st) { var t = b.st.tee(); b.st = t[0]; def(c, '_body', { st: t[1] }); } else def(c, '_body', b.u ? { u: b.u } : { s: b.s }); } return c; };
g.Request = Request;
function Response(body, init){
  if (!(this instanceof Response)) throw new TypeError("Constructor Response requires 'new'"); init = init || {};
  var st = init.status === undefined ? 200 : +init.status; if (!(st >= 200 && st <= 599)) throw new RangeError("Failed to construct 'Response': The status provided (" + st + ') is outside the range [200, 599].');
  if (body != null && (st === 204 || st === 205 || st === 304)) throw new TypeError("Failed to construct 'Response': Response with null body status cannot have body");
  var hd = new Headers(init.headers), nb = normBody(body); if (nb.ct && !hd.has('content-type')) hd.set('content-type', nb.ct);
  def(this, '_body', nb.b); def(this, '_used', false);
  var props = { type: init.__type || 'default', url: init.url || '', redirected: false, status: st, ok: st >= 200 && st <= 299, statusText: init.statusText !== undefined ? String(init.statusText) : (init.__net ? (STATUS_TEXT[st] || '') : ''), headers: hd };
  Object.keys(props).forEach(function(k){ Object.defineProperty(this, k, { value: props[k], enumerable: true, configurable: true }); }, this);
}
Body(Response.prototype);
Response.prototype.clone = function(){ if (this.bodyUsed) throw new TypeError("Failed to execute 'clone' on 'Response': Response body is already used"); var b = this._body, nb = null; if (b) { if (b.st) { var t = b.st.tee(); b.st = t[0]; nb = t[1]; } else nb = b.u ? new Uint8Array(b.u) : b.s; } var c = new Response(nb, { status: this.status, statusText: this.statusText, headers: this.headers, url: this.url }); return c; };
Response.error = function(){ var r = new Response(null, { status: 200 }); Object.defineProperties(r, { type: { value: 'error' }, status: { value: 0 }, ok: { value: false } }); return r; };
Response.json = function(d, init){ var h = new Headers(init && init.headers); if (!h.has('content-type')) h.set('content-type', 'application/json'); var i = Object.assign({}, init, { headers: h }); return new Response(JSON.stringify(d), i); };
Response.redirect = function(u, s){ s = s || 302; var r = new Response(null, { status: 200, headers: { location: new URL_(u, D.base()).href } }); Object.defineProperties(r, { status: { value: s }, ok: { value: false } }); return r; };
g.Response = Response;
g.__Body = { bytes: bodyBytes, text: bodyText };

// ---------- fetch ----------
function abortErr(sig){ return sig && sig.aborted ? sig.reason : new DOMException('This operation was aborted', 'AbortError'); }
function dataUrl(u){
  var m = /^data:([^,]*?)(;base64)?,(.*)$/s.exec(u); if (!m) return null;
  var ct = m[1] || 'text/plain;charset=US-ASCII', raw = m[3], bytes;
  if (m[2]) bytes = b64dec(decodeURIComponent(raw)); else { var s = raw.replace(/%([0-9a-fA-F]{2})/g, function(x, h){ return String.fromCharCode(parseInt(h, 16)); }); bytes = new Uint8Array(s.length); for (var i = 0; i < s.length; i++) bytes[i] = s.charCodeAt(i) & 255; }
  return { u: bytes, ct: ct };
}
function netResponse(r, url){ var res = new Response(r.text, { status: r.status, url: r.url || url, headers: { 'content-type': r.type || '' }, __net: true, __type: 'basic' }); if (r.url && r.url !== url) Object.defineProperty(res, 'redirected', { value: true, configurable: true, enumerable: true }); return res; }
function doNet(req, bodyU8){
  var o = { method: req.method, headers: {}, body: undefined };
  req.headers.forEach(function(v, k){ o.headers[k] = v; });
  if (bodyU8 && bodyU8.length) o.body = new g.TextDecoder().decode(bodyU8);
  var p = g.__prep(req.url, o);
  if (p.direct) return Promise.resolve(new Response('', { status: 200, url: req.url }));
  return g.__netp(p).then(function(r){ if (!r || !r.status) throw new TypeError('Failed to fetch'); return netResponse(r, req.url); });
}
g.fetch = function(input, init){
  var req; try { req = new Request(input, init); } catch(e){ return Promise.reject(e); }
  var sig = req.signal; if (sig.aborted) return Promise.reject(abortErr(sig));
  var run;
  if (/^data:/i.test(req.url)) { var d = dataUrl(req.url); run = d ? Promise.resolve(new Response(d.u, { status: 200, url: req.url, headers: { 'content-type': d.ct }, __net: true, __type: 'basic' })) : Promise.reject(new TypeError('Failed to fetch')); }
  else if (/^blob:/i.test(req.url)) { var bl = g.__blobUrls[req.url]; run = bl ? Promise.resolve(new Response(bl._u, { status: 200, url: req.url, headers: { 'content-type': bl.type }, __net: true, __type: 'basic' })) : Promise.reject(new TypeError('Failed to fetch')); }
  else run = (req._body ? bodyBytes(req) : Promise.resolve(null)).then(function(u){ return doNet(req, u); });
  if (!sig.addEventListener) return run;
  return new Promise(function(res, rej){ var done = false; function onab(){ if (done) return; done = true; rej(abortErr(sig)); } sig.addEventListener('abort', onab); run.then(function(r){ if (!done) { done = true; sig.removeEventListener('abort', onab); res(r); } }, function(e){ if (!done) { done = true; sig.removeEventListener('abort', onab); rej(e); } }); });
};

// ---------- XMLHttpRequest ----------
function XHR(){
  g.EventTarget.call(this); this.readyState = 0; this.status = 0; this.statusText = ''; this.responseURL = ''; this.responseType = ''; this.timeout = 0; this.withCredentials = false;
  this.onreadystatechange = this.onload = this.onerror = this.onabort = this.ontimeout = this.onloadstart = this.onloadend = this.onprogress = null;
  def(this, '_h', {}); def(this, '_r', null); def(this, '_seq', 0); this.upload = new g.EventTarget();
}
XHR.prototype = Object.create(g.EventTarget.prototype, { constructor: { value: XHR, writable: true, configurable: true } });
XHR.UNSENT = 0; XHR.OPENED = 1; XHR.HEADERS_RECEIVED = 2; XHR.LOADING = 3; XHR.DONE = 4; ['UNSENT', 'OPENED', 'HEADERS_RECEIVED', 'LOADING', 'DONE'].forEach(function(n, i){ XHR.prototype[n] = i; });
function xfire(x, t, o){ var e = new g.ProgressEvent(t, o || {}); o = o || {}; e.lengthComputable = !!o.lengthComputable; e.loaded = o.loaded || 0; e.total = o.total || 0; x.dispatchEvent(e); }
function xstate(x, s){ x.readyState = s; xfire(x, 'readystatechange'); }
XHR.prototype.open = function(m, u, async){ if (async === false) def(this, '_sync', true); else def(this, '_sync', false); def(this, '_m', String(m).toUpperCase()); def(this, '_u', new URL_(String(u), D.base()).href); this._h = {}; this._r = null; this.status = 0; this.statusText = ''; this.response = this.responseText === undefined ? '' : ''; this.responseText = ''; this._seq++; xstate(this, 1); };
XHR.prototype.setRequestHeader = function(k, v){ if (this.readyState !== 1) throw new DOMException("Failed to execute 'setRequestHeader' on 'XMLHttpRequest': The object's state must be OPENED.", 'InvalidStateError'); k = String(k).toLowerCase(); this._h[k] = k in this._h ? this._h[k] + ', ' + v : String(v); };
XHR.prototype.getResponseHeader = function(k){ return this._r ? this._r.headers.get(k) : null; };
XHR.prototype.getAllResponseHeaders = function(){ if (!this._r) return ''; var s = ''; this._r.headers.forEach(function(v, k){ s += k + ': ' + v + '\r\n'; }); return s; };
XHR.prototype.overrideMimeType = function(m){ def(this, '_mime', m); };
Object.defineProperty(XHR.prototype, 'responseXML', { get: function(){ if (this.readyState !== 4 || (this.responseType !== '' && this.responseType !== 'document')) return null; var ct = (this._r && this._r.headers.get('content-type')) || ''; if (!/xml|html/.test(ct) && this.responseType !== 'document') return null; try { return new g.DOMParser().parseFromString(this._text, /html/.test(ct) ? 'text/html' : 'text/xml'); } catch(e){ return null; } }, configurable: true });
XHR.prototype.abort = function(){ if (this.readyState === 0 || (this.readyState === 1 && !this._sent) || this.readyState === 4) { this.readyState = 0; return; } this._seq++; this._sent = false; this.status = 0; this.statusText = ''; this._r = null; xstate(this, 4); xfire(this, 'abort'); xfire(this, 'loadend'); this.readyState = 0; };
XHR.prototype.send = function(body){
  var x = this; if (x.readyState !== 1) throw new DOMException("Failed to execute 'send' on 'XMLHttpRequest': The object's state must be OPENED.", 'InvalidStateError');
  var seq = ++x._seq, nb = (x._m === 'GET' || x._m === 'HEAD') ? { b: null, ct: null } : normBody(body && body.documentElement ? new g.XMLSerializer().serializeToString(body) : body);
  var req = { url: x._u, method: x._m, headers: new Headers(x._h), _body: nb.b };
  if (nb.ct && !req.headers.has('content-type')) req.headers.set('content-type', nb.ct);
  x._sent = true; xfire(x, 'loadstart');
  function finish(res){
    if (seq !== x._seq || !x._sent) return;
    return bodyBytes(res).then(function(u){
      if (seq !== x._seq || !x._sent) return;
      x._r = res; x.status = res.status; x.statusText = res.statusText; x.responseURL = res.url; var text = res._body && res._body.s !== undefined ? res._body.s : new g.TextDecoder().decode(u); def(x, '_text', text);
      xstate(x, 2); xstate(x, 3);
      var rt = x.responseType;
      if (rt === '' || rt === 'text') { x.responseText = text; x.response = text; }
      else if (rt === 'json') { try { x.response = JSON.parse(text); } catch(e){ x.response = null; } }
      else if (rt === 'arraybuffer') x.response = u.slice().buffer;
      else if (rt === 'blob') x.response = new g.Blob([u], { type: res.headers.get('content-type') || '' });
      else if (rt === 'document') x.response = x.responseXML;
      x._sent = false; xstate(x, 4); xfire(x, 'load', { lengthComputable: true, loaded: u.length, total: u.length }); xfire(x, 'loadend', { lengthComputable: true, loaded: u.length, total: u.length });
    });
  }
  function fail(e){ if (seq !== x._seq || !x._sent) return; x._sent = false; x.status = 0; xstate(x, 4); xfire(x, e && e.name === 'TimeoutError' ? 'timeout' : 'error'); xfire(x, 'loadend'); }
  if (x._sync) {
    if (/^(data|blob):/i.test(req.url)) { g.fetch(new Request(req.url)).then(finish, fail); return; }
    var o = { method: req.method, headers: {}, body: nb.b ? (nb.b.s !== undefined ? nb.b.s : new g.TextDecoder().decode(nb.b.u || new Uint8Array(0))) : undefined }; req.headers.forEach(function(v, k){ o.headers[k] = v; });
    var p = g.__prep(req.url, o), r; try { r = (p.m === 'GET' && !p.x) ? D.get(p.abs) : D.netreq(p.m, p.abs, p.body, p.ct, p.x); } catch(e){ r = null; }
    if (!r || !r.status) { x._sent = false; x.status = 0; x.readyState = 4; return; }
    var res = netResponse(r, req.url), text = r.text; x._r = res; x.status = r.status; x.statusText = res.statusText; x.responseURL = res.url; def(x, '_text', text); x.responseText = text; x.response = x.responseType === 'json' ? (function(){ try { return JSON.parse(text); } catch(e){ return null; } })() : x.responseType === 'arraybuffer' ? utf8enc(text).buffer : text; x._sent = false; x.readyState = 4; return;
  }
  var tm = x.timeout > 0 ? setTimeout(function(){ fail(new DOMException('timeout', 'TimeoutError')); }, x.timeout) : 0;
  g.fetch(new Request(req.url, { method: req.method, headers: req.headers, body: nb.b ? nb.b.u || nb.b.s : undefined })).then(function(res){ if (tm) clearTimeout(tm); return finish(res); }, function(e){ if (tm) clearTimeout(tm); fail(e); });
};
g.XMLHttpRequest = XHR;
g.XMLHttpRequestEventTarget = g.EventTarget; g.XMLHttpRequestUpload = g.EventTarget;

// ---------- FormData ----------
(function(){
  function FD(form, sub){
    if (!(this instanceof FD)) throw new TypeError("Constructor FormData requires 'new'"); def(this, '_l', []);
    if (form !== undefined) {
      if (!form || form.tagName !== 'FORM') throw new TypeError("Failed to construct 'FormData': parameter 1 is not of type 'HTMLFormElement'.");
      var els = form.elements; for (var i = 0; i < els.length; i++) { var e = els[i], n = e.getAttribute && e.getAttribute('name'); if (!n || e.disabled) continue; var tg = e.tagName, ty = (e.type || '').toLowerCase();
        if (tg === 'INPUT') { if (ty === 'submit' || ty === 'button' || ty === 'reset' || ty === 'image') { if (sub && e === sub && ty !== 'image') this._l.push([n, e.value]); continue; } if ((ty === 'checkbox' || ty === 'radio') && !e.checked) continue; if (ty === 'file') { var fl = e.files; if (fl && fl.length) for (var k = 0; k < fl.length; k++) this._l.push([n, fl[k]]); else this._l.push([n, new File([], '', { type: 'application/octet-stream' })]); continue; } this._l.push([n, (ty === 'checkbox' || ty === 'radio') && e.value === '' ? 'on' : e.value]); }
        else if (tg === 'SELECT') { var os = e.options; for (var j = 0; j < os.length; j++) if (os[j].selected && !os[j].disabled) this._l.push([n, os[j].value]); }
        else if (tg === 'TEXTAREA') this._l.push([n, String(e.value).replace(/\r?\n/g, '\r\n')]);
        else if (tg === 'BUTTON') { if (sub && e === sub) this._l.push([n, e.value]); }
        else if (e.value !== undefined && e.getAttribute('name')) this._l.push([n, e.value]); }
      if (sub && sub.getAttribute && sub.getAttribute('name') && !this._l.some(function(p){ return p[0] === sub.getAttribute('name') && p[1] === sub.value; }) && sub.form === form) this._l.push([sub.getAttribute('name'), sub.value]);
    }
  }
  function val(v, fn){ if (v instanceof Blob) { if (!(v instanceof File)) v = new File([v], fn !== undefined ? String(fn) : 'blob', { type: v.type }); else if (fn !== undefined) v = new File([v], String(fn), { type: v.type, lastModified: v.lastModified }); return v; } return String(v); }
  FD.prototype.append = function(k, v, fn){ this._l.push([String(k), val(v, fn)]); };
  FD.prototype.set = function(k, v, fn){ k = String(k); var nv = val(v, fn), f = false, out = []; this._l.forEach(function(p){ if (p[0] === k) { if (!f) { f = true; out.push([k, nv]); } } else out.push(p); }); if (!f) out.push([k, nv]); this._l = out; };
  FD.prototype.get = function(k){ k = String(k); for (var i = 0; i < this._l.length; i++) if (this._l[i][0] === k) return this._l[i][1]; return null; };
  FD.prototype.getAll = function(k){ k = String(k); return this._l.filter(function(p){ return p[0] === k; }).map(function(p){ return p[1]; }); };
  FD.prototype.has = function(k){ k = String(k); return this._l.some(function(p){ return p[0] === k; }); };
  FD.prototype.delete = function(k){ k = String(k); this._l = this._l.filter(function(p){ return p[0] !== k; }); };
  FD.prototype.forEach = function(f, t){ this._l.slice().forEach(function(p){ f.call(t, p[1], p[0], this); }, this); };
  FD.prototype.keys = function(){ return this._l.map(function(p){ return p[0]; })[Symbol.iterator](); };
  FD.prototype.values = function(){ return this._l.map(function(p){ return p[1]; })[Symbol.iterator](); };
  FD.prototype.entries = FD.prototype[Symbol.iterator] = function(){ return this._l.map(function(p){ return [p[0], p[1]]; })[Symbol.iterator](); };
  Object.defineProperty(FD.prototype, Symbol.toStringTag, { value: 'FormData', configurable: true });
  g.FormData = FD;
})();
// USP init from FormData / urlencoded body must see the FormData class: nothing else needed.

// ---------- performance ----------
(function(){
  var perf = g.performance || {}, marks = [], entries = [], obs = [], t0 = Date.now();
  function Entry(n, t, st, d, x){ this.name = n; this.entryType = t; this.startTime = st; this.duration = d; if (x) for (var k in x) this[k] = x[k]; }
  Entry.prototype.toJSON = function(){ var o = {}; for (var k in this) o[k] = this[k]; return o; };
  g.PerformanceEntry = Entry; g.PerformanceMark = Entry; g.PerformanceMeasure = Entry;
  function now(){ return typeof perf.now === 'function' ? perf.now() : Date.now() - t0; }
  function push(e){ entries.push(e); obs.forEach(function(o){ if (o.types.indexOf(e.entryType) >= 0) { o.buf.push(e); if (!o.sched) { o.sched = true; later(function(){ o.sched = false; var b = o.buf.splice(0); if (b.length) o.cb({ getEntries: function(){ return b.slice(); }, getEntriesByType: function(t){ return b.filter(function(x){ return x.entryType === t; }); }, getEntriesByName: function(n){ return b.filter(function(x){ return x.name === n; }); } }, o.po); }); } } }); return e; }
  function resolveTime(t){ if (typeof t === 'number') return t; if (t === undefined) return undefined; for (var i = marks.length - 1; i >= 0; i--) if (marks[i].name === t) return marks[i].startTime; throw new DOMException("The mark '" + t + "' does not exist", 'SyntaxError'); }
  perf.mark = function(n, o){ n = String(n); var e = new Entry(n, 'mark', o && o.startTime !== undefined ? o.startTime : now(), 0, { detail: o && o.detail !== undefined ? o.detail : null }); marks.push(e); return push(e); };
  perf.measure = function(n, a, b){ var st, en; if (a && typeof a === 'object') { st = a.start !== undefined ? resolveTime(a.start) : (a.end !== undefined && a.duration !== undefined ? resolveTime(a.end) - a.duration : 0); en = a.end !== undefined ? resolveTime(a.end) : (a.duration !== undefined ? st + a.duration : now()); } else { st = a === undefined ? 0 : resolveTime(a); en = b === undefined ? now() : resolveTime(b); } var e = new Entry(String(n), 'measure', st, en - st, { detail: a && a.detail !== undefined ? a.detail : null }); return push(e); };
  perf.clearMarks = function(n){ marks = marks.filter(function(m){ return n !== undefined && m.name !== n; }); entries = entries.filter(function(e){ return e.entryType !== 'mark' || (n !== undefined && e.name !== n); }); };
  perf.clearMeasures = function(n){ entries = entries.filter(function(e){ return e.entryType !== 'measure' || (n !== undefined && e.name !== n); }); };
  perf.clearResourceTimings = function(){}; perf.setResourceTimingBufferSize = function(){};
  function nav(){ var d = now(); return new Entry(g.location.href, 'navigation', 0, d, { initiatorType: 'navigation', nextHopProtocol: 'h2', type: 'navigate', redirectCount: 0, startTime: 0, fetchStart: 1, domainLookupStart: 1, domainLookupEnd: 1, connectStart: 1, connectEnd: 1, requestStart: 2, responseStart: 5, responseEnd: 8, domInteractive: d * 0.8, domContentLoadedEventStart: d * 0.85, domContentLoadedEventEnd: d * 0.86, domComplete: d * 0.95, loadEventStart: d * 0.96, loadEventEnd: d * 0.97, transferSize: 0, encodedBodySize: 0, decodedBodySize: 0, unloadEventStart: 0, unloadEventEnd: 0, redirectStart: 0, redirectEnd: 0, workerStart: 0, secureConnectionStart: 0, responseStatus: 200 }); }
  function paints(){ return [new Entry('first-paint', 'paint', 50, 0), new Entry('first-contentful-paint', 'paint', 50, 0)]; }
  function all(){ return [nav()].concat(paints(), entries).sort(function(a, b){ return a.startTime - b.startTime; }); }
  perf.getEntries = function(){ return all(); };
  perf.getEntriesByType = function(t){ return all().filter(function(e){ return e.entryType === t; }); };
  perf.getEntriesByName = function(n, t){ return all().filter(function(e){ return e.name === n && (t === undefined || e.entryType === t); }); };
  perf.timeOrigin = t0; perf.timing = { navigationStart: t0, fetchStart: t0 + 1, domainLookupStart: t0 + 1, domainLookupEnd: t0 + 1, connectStart: t0 + 1, connectEnd: t0 + 1, requestStart: t0 + 2, responseStart: t0 + 5, responseEnd: t0 + 8, domLoading: t0 + 10, domInteractive: t0 + 30, domContentLoadedEventStart: t0 + 32, domContentLoadedEventEnd: t0 + 33, domComplete: t0 + 40, loadEventStart: t0 + 41, loadEventEnd: t0 + 42, unloadEventStart: 0, unloadEventEnd: 0, redirectStart: 0, redirectEnd: 0, secureConnectionStart: 0 };
  perf.navigation = { type: 0, redirectCount: 0 }; perf.eventCounts = new Map(); perf.interactionCount = 0;
  perf.toJSON = function(){ return { timeOrigin: perf.timeOrigin, timing: perf.timing }; };
  perf.measureUserAgentSpecificMemory = function(){ return Promise.resolve({ bytes: 0, breakdown: [] }); };
  function PO(cb){ if (typeof cb !== 'function') throw new TypeError("Failed to construct 'PerformanceObserver': The callback provided as parameter 1 is not a function."); this.cb = cb; this._o = { cb: cb, types: [], buf: [], po: this, sched: false }; }
  PO.supportedEntryTypes = ['element', 'event', 'first-input', 'largest-contentful-paint', 'layout-shift', 'longtask', 'mark', 'measure', 'navigation', 'paint', 'resource'].sort();
  PO.prototype.observe = function(o){ var ts = o.entryTypes || (o.type ? [o.type] : []); this._o.types = ts.slice(); if (obs.indexOf(this._o) < 0) obs.push(this._o); var self = this; if (o.buffered) { var b = all().filter(function(e){ return ts.indexOf(e.entryType) >= 0; }); if (b.length) later(function(){ self.cb({ getEntries: function(){ return b.slice(); }, getEntriesByType: function(t){ return b.filter(function(x){ return x.entryType === t; }); }, getEntriesByName: function(n){ return b.filter(function(x){ return x.name === n; }); } }, self); }); } };
  PO.prototype.disconnect = function(){ var i = obs.indexOf(this._o); if (i >= 0) obs.splice(i, 1); }; PO.prototype.takeRecords = function(){ return this._o.buf.splice(0); };
  g.PerformanceObserver = PO;
  if (!g.performance) g.performance = perf;
})();
})();
