// ===================== prelude7: MessageChannel/MessagePort/BroadcastChannel, Worker, SharedWorker =====================
(function(){
'use strict';
var D = __dom, g = globalThis, DE = g.DOMException;
function def(o, k, v){ Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false }); }
function later(f){ setTimeout(f, 0); }
function clone(v, transfer){ try { return g.structuredClone(v, transfer ? { transfer: transfer } : undefined); } catch(e){ if (e && e.name === 'DataCloneError') throw e; throw new DE(String(e && e.message || e), 'DataCloneError'); } }
function mkMsg(type, data, extra){ var e = new g.MessageEvent(type, { data: data, origin: extra && extra.origin || '', lastEventId: '', source: extra && extra.source || null, ports: extra && extra.ports || [] }); return e; }

// ---------- MessagePort / MessageChannel ----------
function MessagePort(){ throw new TypeError('Illegal constructor'); }
MessagePort.prototype = Object.create(EventTarget.prototype, { constructor: { value: MessagePort, configurable: true, writable: true } });
function mkPort(){ var p = Object.create(MessagePort.prototype); def(p, '_q', []); def(p, '_started', false); def(p, '_peer', null); def(p, '_closed', false); def(p, '_h', null); return p; }
function deliver(port, ev){ if (port._closed) return; if (!port._started) { port._q.push(ev); return; } later(function(){ if (!port._closed) port.dispatchEvent(ev); }); }
def(MessagePort.prototype, 'postMessage', function(data, tr){ var opt = tr; if (opt && !Array.isArray(opt) && typeof opt === 'object') opt = opt.transfer; var c = clone(data, opt); if (this._closed || !this._peer) return; var ev = mkMsg('message', c, { ports: [] }); deliver(this._peer, ev); });
def(MessagePort.prototype, 'start', function(){ if (this._started) return; this._started = true; var self = this, q = this._q.splice(0); q.forEach(function(ev){ later(function(){ if (!self._closed) self.dispatchEvent(ev); }); }); });
def(MessagePort.prototype, 'close', function(){ this._closed = true; if (this._peer) this._peer._peerClosed = true; });
Object.defineProperty(MessagePort.prototype, 'onmessage', { configurable: true, enumerable: true, get: function(){ return this._h; }, set: function(f){ this._h = typeof f === 'function' || (f && typeof f === 'object') ? f : null; if (this._h) this.start(); } });
Object.defineProperty(MessagePort.prototype, 'onmessageerror', { configurable: true, enumerable: true, get: function(){ return this._eh || null; }, set: function(f){ def(this, '_eh', f); } });
// dispatchEvent calls on<type>; route onmessage through the stored handler
var origDispatch = EventTarget.prototype.dispatchEvent;
function MessageChannel(){ if (!(this instanceof MessageChannel)) throw new TypeError("Failed to construct 'MessageChannel': Please use the 'new' operator, this DOM object constructor cannot be called as a function."); var a = mkPort(), b = mkPort(); a._peer = b; b._peer = a; this.port1 = a; this.port2 = b; }
g.MessagePort = MessagePort; g.MessageChannel = MessageChannel;
// BroadcastChannel: all channels with the same name in this page (including workers) except the sender
var bcs = {};
function BroadcastChannel(name){ if (!(this instanceof BroadcastChannel)) throw new TypeError("Failed to construct 'BroadcastChannel': Please use the 'new' operator."); if (arguments.length === 0) throw new TypeError("Failed to construct 'BroadcastChannel': 1 argument required, but only 0 present."); def(this, 'name', String(name)); def(this, '_closed', false); def(this, '_h', null); (bcs[this.name] = bcs[this.name] || []).push(this); Object.defineProperty(this, 'name', { value: String(name), enumerable: true }); }
BroadcastChannel.prototype = Object.create(EventTarget.prototype, { constructor: { value: BroadcastChannel, configurable: true, writable: true } });
def(BroadcastChannel.prototype, 'postMessage', function(d){ if (this._closed) throw new DE('Channel is closed', 'InvalidStateError'); var c = clone(d), me = this; (bcs[this.name] || []).slice().forEach(function(ch){ if (ch === me || ch._closed) return; later(function(){ if (!ch._closed) ch.dispatchEvent(mkMsg('message', clone(c), { origin: location.origin === 'null' ? '' : location.origin })); }); }); });
def(BroadcastChannel.prototype, 'close', function(){ this._closed = true; var l = bcs[this.name] || [], i = l.indexOf(this); if (i >= 0) l.splice(i, 1); });
Object.defineProperty(BroadcastChannel.prototype, 'onmessage', { configurable: true, enumerable: true, get: function(){ return this._h; }, set: function(f){ this._h = typeof f === 'function' ? f : null; } });
g.BroadcastChannel = BroadcastChannel;
// window.postMessage with proper MessageEvent semantics (origin, source, targetOrigin check, transfer)
g.postMessage = function(m, a, b){ var target = '*', tr; if (a && typeof a === 'object' && !Array.isArray(a)) { target = a.targetOrigin === undefined ? '/' : String(a.targetOrigin); tr = a.transfer; } else { target = a === undefined ? '/' : String(a); tr = b; } if (arguments.length === 0) throw new TypeError("Failed to execute 'postMessage' on 'Window': 1 argument required, but only 0 present."); var c = clone(m, tr); if (target !== '*' && target !== '/' && target !== location.origin) { try { if (new URL(target).origin !== location.origin) return; } catch(e){ throw new DE("Failed to execute 'postMessage' on 'Window': Invalid target origin '" + target + "' in a call to 'postMessage'.", 'SyntaxError'); } } later(function(){ var e = mkMsg('message', c, { origin: location.origin === 'null' ? '' : location.origin, source: g }); g.dispatchEvent(e); }); };

// ---------- Worker ----------
var HIDE = ['window', 'document', 'parent', 'top', 'frames', 'opener', 'localStorage', 'sessionStorage', 'alert', 'confirm', 'prompt', 'XMLHttpRequest_', 'Image', 'Audio', 'Option', 'Element', 'HTMLElement', 'Node', 'Document', 'DocumentFragment', 'MutationObserver', 'IntersectionObserver', 'ResizeObserver', 'getComputedStyle', 'matchMedia', 'requestAnimationFrame', 'cancelAnimationFrame', 'history', 'screen', 'open', 'print', 'scrollTo', 'scrollBy', 'scroll', 'innerWidth', 'innerHeight', 'outerWidth', 'outerHeight', 'devicePixelRatio', 'customElements', 'getSelection', 'focus', 'blur', 'stop', 'name_page', 'onload', 'onresize', 'onscroll', 'visualViewport', 'frameElement', 'HTMLCanvasElement', 'CanvasRenderingContext2D', 'DOMParser'], hideSet = {}; HIDE.forEach(function(k){ hideSet[k] = 1; });
function resolveUrl(u, base){ try { return new URL(String(u), base || D.base()).href; } catch(e){ return String(u); } }
function readSync(abs){ if (/^blob:/.test(abs)) { var b = g.__blobUrls[abs]; if (!b) throw new DE("Failed to execute 'importScripts' on 'WorkerGlobalScope': The script at '" + abs + "' failed to load.", 'NetworkError'); return b._s !== undefined ? b._s : ''; } if (/^data:/.test(abs)) return dataText(abs); var r = D.get(abs); if (!r || r.status < 200 || r.status >= 300) throw new DE("Failed to execute 'importScripts' on 'WorkerGlobalScope': The script at '" + abs + "' failed to load.", 'NetworkError'); return r.text; }
function dataText(u){ var m = /^data:([^,]*),([\s\S]*)$/.exec(u); if (!m) return ''; if (/;base64/i.test(m[1])) { var b = g.__b64dec(m[2]); return g.__utf8dec ? g.__utf8dec(b) : String.fromCharCode.apply(null, b); } try { return decodeURIComponent(m[2]); } catch(e){ return m[2]; } }
function loadAsync(abs){ if (/^blob:/.test(abs) || /^data:/.test(abs)) return new Promise(function(res, rej){ try { res(readSync(abs)); } catch(e){ rej(e); } }); return g.fetch(abs).then(function(r){ if (!r.ok) throw new Error('Failed to load worker script ' + abs + ' (' + r.status + ')'); return r.text(); }); }
function ErrEv(type, msg, file, line, col, err){ var e = new g.ErrorEvent(type, { message: msg, filename: file || '', lineno: line || 0, colno: col || 0, error: err, cancelable: true }); return e; }
function makeScope(abs, name, post, isShared){
  var wg = Object.create(EventTarget.prototype), own = Object.create(null), timers = { t: {}, i: {} }, closed = false, hs = {};
  var handlers = ['onmessage', 'onmessageerror', 'onerror', 'onconnect', 'onunhandledrejection', 'onrejectionhandled', 'onlanguagechange', 'onoffline', 'ononline'];
  handlers.forEach(function(h){ Object.defineProperty(wg, h, { configurable: true, enumerable: true, get: function(){ return hs[h] || null; }, set: function(f){ hs[h] = typeof f === 'function' ? f : null; } }); });
  var loc = new URL(abs); var wloc = { href: loc.href, origin: loc.origin, protocol: loc.protocol, host: loc.host, hostname: loc.hostname, port: loc.port, pathname: loc.pathname, search: loc.search, hash: loc.hash, toString: function(){ return loc.href; } };
  var nav = g.navigator, wnav = Object.create(null); ['userAgent', 'platform', 'language', 'languages', 'hardwareConcurrency', 'onLine', 'appName', 'appVersion', 'product', 'vendor'].forEach(function(k){ try { wnav[k] = nav[k]; } catch(e){} }); wnav.userAgentData = nav.userAgentData;
  var api = { self: wg, globalThis: wg, name: name, location: wloc, navigator: wnav, postMessage: post, close: function(){ closed = true; stop(); }, importScripts: function(){ for (var i = 0; i < arguments.length; i++) { var u = resolveUrl(arguments[i], abs), src = readSync(u); run(src, u); } },
    setTimeout: function(f, ms){ var a = Array.prototype.slice.call(arguments, 2), id = g.setTimeout(function(){ delete timers.t[id]; if (!closed) { if (typeof f === 'function') f.apply(wg, a); else (0, eval)(String(f)); } }, ms); timers.t[id] = 1; return id; },
    setInterval: function(f, ms){ var a = Array.prototype.slice.call(arguments, 2), id = g.setInterval(function(){ if (!closed) f.apply(wg, a); }, ms); timers.i[id] = 1; return id; },
    clearTimeout: function(id){ delete timers.t[id]; g.clearTimeout(id); }, clearInterval: function(id){ delete timers.i[id]; g.clearInterval(id); },
    isSecureContext: g.isSecureContext, crossOriginIsolated: false, origin: loc.origin, WorkerGlobalScope: undefined };
  Object.keys(api).forEach(function(k){ Object.defineProperty(wg, k, { value: api[k], writable: true, configurable: true, enumerable: true }); });
  function stop(){ Object.keys(timers.t).forEach(function(i){ g.clearTimeout(+i); }); Object.keys(timers.i).forEach(function(i){ g.clearInterval(+i); }); timers.t = {}; timers.i = {}; }
  var scope = new Proxy(own, {
    has: function(t, k){ if (typeof k !== 'string' || k === '__s') return false; return k in wg || hideSet[k] === 1 || k in t || !(k in g); },
    get: function(t, k){ if (k === Symbol.unscopables) return undefined; if (typeof k !== 'string') return undefined; if (k in wg) { var wv = wg[k]; return (k === 'addEventListener' || k === 'removeEventListener' || k === 'dispatchEvent') ? wv.bind(wg) : wv; } if (hideSet[k] === 1) return undefined; if (k in t) return t[k]; return g[k]; },
    set: function(t, k, v){ if (typeof k === 'string' && k in wg) { wg[k] = v; return true; } t[k] = v; return true; },
    deleteProperty: function(t, k){ return delete t[k]; }
  });
  function run(src, file){ var fn = new Function('__s', 'with(__s){ return (function(){\n' + src + '\n}).call(__s.self); }'); return fn(scope); }
  return { wg: wg, scope: scope, run: run, stop: stop, isClosed: function(){ return closed; }, own: own };
}
function Worker(url, opts){ if (!(this instanceof Worker)) throw new TypeError("Failed to construct 'Worker': Please use the 'new' operator, this DOM object constructor cannot be called as a function."); if (arguments.length === 0) throw new TypeError("Failed to construct 'Worker': 1 argument required, but only 0 present."); var abs = resolveUrl(url), self = this; if (!/^(https?|file|blob|data):/.test(abs)) throw new DE("Failed to construct 'Worker': Script at '" + abs + "' cannot be accessed from origin '" + (location.origin || 'null') + "'.", 'SecurityError');
  opts = opts || {}; var name = opts.name === undefined ? '' : String(opts.name), pending = [], ctx = null, dead = false, hs = {};
  ['onmessage', 'onmessageerror', 'onerror'].forEach(function(h){ Object.defineProperty(self, h, { configurable: true, enumerable: true, get: function(){ return hs[h] || null; }, set: function(f){ hs[h] = typeof f === 'function' ? f : null; } }); });
  function fail(err, line, col){ if (dead) return; var e = ErrEv('error', String(err && err.message || err), abs, line, col, err); later(function(){ if (!dead) self.dispatchEvent(e); }); }
  function toWorker(ev){ if (dead || !ctx || ctx.isClosed()) return; later(function(){ if (dead || ctx.isClosed()) return; try { ctx.wg.dispatchEvent(ev); } catch(e){ fail(e); } }); }
  var post = function(data, tr){ var opt = tr; if (opt && !Array.isArray(opt) && typeof opt === 'object') opt = opt.transfer; var c = clone(data, opt); if (dead) return; var ev = mkMsg('message', c, { origin: '' }); if (!ctx) pending.push(ev); else toWorker(ev); };
  def(this, 'postMessage', post); def(this, 'terminate', function(){ dead = true; if (ctx) ctx.stop(); pending = []; });
  loadAsync(abs).then(function(src){ if (dead) return; if (opts.type === 'module' && /^\s*(import|export)\b/m.test(src)) throw new Error("Module workers with import/export are not supported"); var s = makeScope(abs, name, function(d, tr){ var o = tr; if (o && !Array.isArray(o) && typeof o === 'object') o = o.transfer; var c = clone(d, o); if (dead) return; later(function(){ if (dead) return; var e = mkMsg('message', c, { origin: '' }); self.dispatchEvent(e); }); }, false);
    ctx = s; s.wg.addEventListener('error', function(){}); try { s.run(src, abs); } catch(e){ fail(e); }
    pending.splice(0).forEach(toWorker); }).catch(function(e){ fail(e); });
}
Worker.prototype = Object.create(EventTarget.prototype, { constructor: { value: Worker, configurable: true, writable: true } });
Object.defineProperty(Worker.prototype, Symbol.toStringTag, { value: 'Worker', configurable: true });
g.Worker = Worker;

// ---------- SharedWorker ----------
var shared = {};
function SharedWorker(url, opts){ if (!(this instanceof SharedWorker)) throw new TypeError("Failed to construct 'SharedWorker': Please use the 'new' operator."); var abs = resolveUrl(url), name = typeof opts === 'string' ? opts : (opts && opts.name !== undefined ? String(opts.name) : ''), key = abs + '|' + name, self = this, mc = new MessageChannel(); this.port = mc.port1; this.port.start();
  var rec = shared[key]; if (!rec) { rec = shared[key] = { ctx: null, q: [] }; loadAsync(abs).then(function(src){ var s = makeScope(abs, name, function(){}, true); rec.ctx = s; try { s.run(src, abs); } catch(e){ later(function(){ self.dispatchEvent(ErrEv('error', String(e && e.message || e), abs, 0, 0, e)); }); } rec.q.splice(0).forEach(function(p){ connect(rec, p); }); }).catch(function(e){ later(function(){ self.dispatchEvent(ErrEv('error', String(e && e.message || e), abs, 0, 0, e)); }); }); }
  if (rec.ctx) later(function(){ connect(rec, mc.port2); }); else rec.q.push(mc.port2);
  var hs = null; Object.defineProperty(this, 'onerror', { configurable: true, enumerable: true, get: function(){ return hs; }, set: function(f){ hs = typeof f === 'function' ? f : null; } });
}
function connect(rec, port){ var ev = mkMsg('connect', '', { ports: [port] }); ev.ports = [port]; try { Object.defineProperty(ev, 'source', { value: port }); } catch(e){} rec.ctx.wg.dispatchEvent(ev); }
SharedWorker.prototype = Object.create(EventTarget.prototype, { constructor: { value: SharedWorker, configurable: true, writable: true } });
g.SharedWorker = SharedWorker;
g.WorkerGlobalScope = undefined; try { delete g.WorkerGlobalScope; } catch(e){}
})();
