// ===================== prelude4: event system (capture/bubble/passive/signal), inline handlers, event classes =====================
(function(){
'use strict';
var D = __dom, P = __P, g = globalThis, EventTarget = g.EventTarget, Event = g.Event;
function def(o, k, v){ Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false }); }

// ---------- Event: phases, composedPath, cancelBubble ----------
Event.NONE = 0; Event.CAPTURING_PHASE = 1; Event.AT_TARGET = 2; Event.BUBBLING_PHASE = 3;
['NONE', 'CAPTURING_PHASE', 'AT_TARGET', 'BUBBLING_PHASE'].forEach(function(k, i){ Object.defineProperty(Event.prototype, k, { value: i }); });
Object.defineProperties(Event.prototype, {
  eventPhase: { get: function(){ return this._ph || 0; }, configurable: true, enumerable: true },
  cancelBubble: { get: function(){ return !!this._stop; }, set: function(v){ if (v) this._stop = true; }, configurable: true },
  returnValue: { get: function(){ return !this.defaultPrevented; }, set: function(v){ if (!v) this.preventDefault(); }, configurable: true },
  srcElement: { get: function(){ return this.target; }, configurable: true },
  isTrusted: { get: function(){ return !!this._trusted; }, configurable: true, enumerable: true },
  composed: { get: function(){ return !!this._comp; }, set: function(v){ def(this, '_comp', !!v); }, configurable: true, enumerable: true }
});
Event.prototype.preventDefault = function(){ if (this._pas) return; if (this.cancelable !== false) this.defaultPrevented = true; };
Event.prototype.composedPath = function(){ return this._path && this._ph ? this._path.slice() : []; };
Event.prototype.initEvent = function(t, b, c){ if (this._ph) return; this.type = t; this.bubbles = !!b; this.cancelable = !!c; };
Event.prototype.stopPropagation = function(){ this._stop = true; };
Event.prototype.stopImmediatePropagation = function(){ this._stop = true; this._stopI = true; };
// the C side fires events the page did not create: those are trusted
var origFire = g.__fire; if (typeof origFire === 'function') g.__fire = function(n, type){ g.__trustNext = true; try { return origFire.apply(this, arguments); } finally { g.__trustNext = false; } };

// ---------- listeners ----------
var LS = new WeakMap();
function lst(t, create){ var m = LS.get(t); if (!m && create) { m = Object.create(null); LS.set(t, m); } return m; }
function optsOf(o){ if (o === undefined || o === null) return { capture: false, once: false, passive: undefined, signal: undefined }; if (typeof o === 'boolean') return { capture: o, once: false, passive: undefined, signal: undefined }; return { capture: !!o.capture, once: !!o.once, passive: o.passive, signal: o.signal }; }
EventTarget.prototype.addEventListener = function(type, fn, opt){
  if (fn === null || fn === undefined) return; if (typeof fn !== 'function' && typeof fn !== 'object') return;
  var o = optsOf(opt); if (o.signal && o.signal.aborted) return; type = String(type);
  var m = lst(this, true), a = m[type] || (m[type] = []);
  for (var i = 0; i < a.length; i++) if (a[i].fn === fn && a[i].cap === o.capture) return;
  var rec = { fn: fn, cap: o.capture, once: o.once, pas: o.passive === undefined && (type === 'touchstart' || type === 'touchmove' || type === 'wheel' || type === 'mousewheel') && (this === g || this === document || this === document.body || this === document.documentElement) ? true : !!o.passive, dead: false };
  a.push(rec);
  if (o.signal) { var self = this; o.signal.addEventListener('abort', function(){ self.removeEventListener(type, fn, o.capture); }); }
};
EventTarget.prototype.removeEventListener = function(type, fn, opt){
  var m = lst(this); if (!m || !m[type]) return; var cap = optsOf(opt).capture;
  m[type] = m[type].filter(function(x){ if (x.fn === fn && x.cap === cap) { x.dead = true; return false; } return true; });
};

// ---------- inline handler attributes (onclick="...") and on* properties ----------
var HANDLERS = ['abort', 'animationcancel', 'animationend', 'animationiteration', 'animationstart', 'auxclick', 'beforeinput', 'beforematch', 'beforetoggle', 'blur', 'cancel', 'canplay', 'canplaythrough', 'change', 'click', 'close', 'contextmenu', 'copy', 'cuechange', 'cut', 'dblclick', 'drag', 'dragend', 'dragenter', 'dragexit', 'dragleave', 'dragover', 'dragstart', 'drop', 'durationchange', 'emptied', 'ended', 'error', 'focus', 'focusin', 'focusout', 'formdata', 'fullscreenchange', 'fullscreenerror', 'gotpointercapture', 'input', 'invalid', 'keydown', 'keypress', 'keyup', 'load', 'loadeddata', 'loadedmetadata', 'loadstart', 'lostpointercapture', 'mousedown', 'mouseenter', 'mouseleave', 'mousemove', 'mouseout', 'mouseover', 'mouseup', 'paste', 'pause', 'play', 'playing', 'pointercancel', 'pointerdown', 'pointerenter', 'pointerleave', 'pointermove', 'pointerout', 'pointerover', 'pointerrawupdate', 'pointerup', 'progress', 'ratechange', 'reset', 'resize', 'scroll', 'scrollend', 'securitypolicyviolation', 'seeked', 'seeking', 'select', 'selectionchange', 'selectstart', 'slotchange', 'stalled', 'submit', 'suspend', 'timeupdate', 'toggle', 'touchcancel', 'touchend', 'touchmove', 'touchstart', 'transitioncancel', 'transitionend', 'transitionrun', 'transitionstart', 'volumechange', 'waiting', 'webkitanimationend', 'webkittransitionend', 'wheel'];
var WINDOW_ATTRS = { load: 1, resize: 1, scroll: 1, unload: 1, beforeunload: 1, hashchange: 1, popstate: 1, message: 1, messageerror: 1, storage: 1, online: 1, offline: 1, pagehide: 1, pageshow: 1, languagechange: 1, rejectionhandled: 1, unhandledrejection: 1, afterprint: 1, beforeprint: 1, blur: 1, focus: 1, error: 1 };
var hstore = new WeakMap(), hcache = new WeakMap();
function compiled(el, type){
  if (el.nodeType !== 1) return null;
  var name = 'on' + type, src = el.getAttribute(name);
  if (src === null || src === undefined) return null;
  var c = hcache.get(el); if (!c) { c = Object.create(null); hcache.set(el, c); }
  var rec = c[name]; if (rec && rec.src === src) return rec.fn;
  var fn = null;
  try { fn = new Function('event', 'with(document){with(this.form||{}){with(this){' + src + '\n}}}'); } catch(e){ try { g.console && console.error('SyntaxError in inline handler ' + name + ': ' + (e && e.message)); } catch(x){} }
  var wrap = fn ? function(ev){ return fn.call(this, ev); } : null; if (wrap) def(wrap, '__inline', true);
  c[name] = { src: src, fn: wrap }; return wrap;
}
function getHandler(t, type){
  if (t === g || t === document) {
    var v = t['on' + type]; if (typeof v === 'function') return v;
    if (t === g && WINDOW_ATTRS[type] && document.body) return compiled(document.body, type);
    return null;
  }
  var own = hstore.get(t);
  if (own && ('on' + type) in own) { var h = own['on' + type]; return typeof h === 'function' ? h : null; }
  if (t.nodeType === 1) return compiled(t, type);
  var v2 = t['on' + type]; return typeof v2 === 'function' ? v2 : null;
}
HANDLERS.forEach(function(type){
  var name = 'on' + type; if (Object.getOwnPropertyDescriptor(P, name) && Object.getOwnPropertyDescriptor(P, name).configurable === false) return;
  Object.defineProperty(P, name, { configurable: true, enumerable: true,
    get: function(){ var s = hstore.get(this); if (s && name in s) return s[name]; if (this.nodeType === 1) return compiled(this, type); return null; },
    set: function(v){ var s = hstore.get(this); if (!s) { s = Object.create(null); hstore.set(this, s); } s[name] = (typeof v === 'function' || (v && typeof v === 'object')) ? v : null; } });
});

// ---------- dispatch ----------
function parentOf(n, ev){
  if (n === g) return null;
  if (n === document) return g;
  if (n.nodeType === 11 && n.host) return ev._comp ? n.host : null;
  var p = n.parentNode; if (p) return p;
  return null;
}
function invoke(t, ev, phase){
  var type = ev.type, cb, i, m;
  ev.currentTarget = t;
  m = lst(t); var list = m && m[type] ? m[type].slice() : null;
  // the on<type> handler runs with the bubble/target listeners, in registration order relative to nothing: before them
  if (phase !== 1) {
    var h = getHandler(t, type);
    if (h) {
      try { var r = h.call(t, ev); if (r === false && ev.cancelable !== false && !(type === 'beforeunload')) ev.defaultPrevented = true; else if (type === 'beforeunload' && typeof r === 'string') ev.returnValue = r; }
      catch(e){ if (type !== 'error') D.log('event handler error: ' + e + (e && e.stack ? ' ' + e.stack : '')); try { if (t === g || type !== 'error') g.reportError(e); } catch(x){} }
    }
  }
  if (!list) return;
  for (i = 0; i < list.length; i++) {
    var l = list[i]; if (l.dead) continue;
    if (phase === 1 && !l.cap) continue; if (phase !== 1 && l.cap) continue;
    if (l.once) t.removeEventListener(type, l.fn, l.cap);
    ev._pas = l.pas;
    try { if (typeof l.fn === 'function') l.fn.call(t, ev); else if (l.fn && typeof l.fn.handleEvent === 'function') l.fn.handleEvent(ev); }
    catch(e){ D.log('event listener error: ' + e + (e && e.stack ? ' ' + e.stack : '')); try { g.reportError(e); } catch(x){} }
    ev._pas = false;
    if (ev._stopI) break;
  }
}
EventTarget.prototype.dispatchEvent = function(ev){
  if (!(ev instanceof Event)) throw new TypeError("Failed to execute 'dispatchEvent' on 'EventTarget': parameter 1 is not of type 'Event'.");
  if (ev._ph) throw new DOMException("Failed to execute 'dispatchEvent' on 'EventTarget': The event is already being dispatched.", 'InvalidStateError');
  if (g.__trustNext) { def(ev, '_trusted', true); if (!ev._comp) def(ev, '_comp', true); }
  var path = [], n = this, i;
  while (n && path.length < 2000) { path.push(n); n = parentOf(n, ev); }
  ev.target = this; ev._path = path; ev._stop = false; ev._stopI = false;
  if (ev.type === 'load' && this !== g && this !== document) { /* load does not bubble to the window: it only captures */ }
  ev._ph = 1;
  for (i = path.length - 1; i >= 1 && !ev._stop; i--) { if (i === path.length - 1 && ev.type === 'load' && path[i] === g && this !== document) { /* capture to window is still allowed */ } invoke(path[i], ev, 1); }
  if (!ev._stop) { ev._ph = 2; invoke(path[0], ev, 1); if (!ev._stopI) invoke(path[0], ev, 2); }
  if (ev.bubbles) { ev._ph = 3; for (i = 1; i < path.length && !ev._stop; i++) { if (ev.type === 'load' && path[i] === g) break; invoke(path[i], ev, 3); } }
  ev._ph = 0; ev.currentTarget = null; ev._pas = false;
  if (g.__ce_hook) g.__ce_hook();
  return !ev.defaultPrevented;
};

// ---------- more event classes ----------
function mk(n, base, extra){ if (typeof g[n] === 'function') return; var C = function(type, init){ if (!(this instanceof C)) throw new TypeError("Constructor " + n + " requires 'new'"); base.call(this, type, init); if (extra) extra.call(this, init || {}); }; C.prototype = Object.create(base.prototype, { constructor: { value: C, writable: true, configurable: true } }); Object.defineProperty(C, 'name', { value: n }); g[n] = C; }
mk('CompositionEvent', g.UIEvent || Event, function(i){ if (this.data === undefined) this.data = ''; });
mk('ToggleEvent', Event, function(i){ if (this.oldState === undefined) this.oldState = ''; if (this.newState === undefined) this.newState = ''; });
mk('FormDataEvent', Event, function(i){ this.formData = i.formData; });
mk('BeforeUnloadEvent', Event);
mk('PageTransitionEvent', Event, function(i){ this.persisted = !!i.persisted; });
mk('SecurityPolicyViolationEvent', Event);
mk('CloseEvent', Event, function(i){ this.wasClean = !!i.wasClean; this.code = i.code || 0; this.reason = i.reason || ''; });
mk('PromiseRejectionEvent', Event);
mk('TrackEvent', Event); mk('MediaQueryListEvent', Event, function(i){ this.matches = !!i.matches; this.media = i.media || ''; });
mk('OfflineAudioCompletionEvent', Event); mk('DeviceMotionEvent', Event); mk('DeviceOrientationEvent', Event); mk('GamepadEvent', Event); mk('BlobEvent', Event); mk('SpeechSynthesisEvent', Event);
mk('InputEvent', g.UIEvent || Event, function(i){ if (this.data === undefined) this.data = null; if (this.inputType === undefined) this.inputType = ''; });
if (!g.Event.prototype.hasOwnProperty('timeStamp')) { /* assigned per instance */ }
(function(){
  var UI = g.UIEvent, ME = g.MouseEvent;
  if (UI) ['MouseEvent', 'KeyboardEvent', 'FocusEvent', 'InputEvent', 'TouchEvent', 'CompositionEvent'].forEach(function(n){ if (g[n] && g[n].prototype && !(g[n].prototype instanceof UI)) Object.setPrototypeOf(g[n].prototype, UI.prototype); });
  if (ME) ['PointerEvent', 'WheelEvent', 'DragEvent'].forEach(function(n){ if (g[n] && g[n].prototype && !(g[n].prototype instanceof ME)) Object.setPrototypeOf(g[n].prototype, ME.prototype); });
  function wrap(n, f){ var C = g[n]; if (!C) return; var W = function(type, init){ if (!(this instanceof W)) throw new TypeError("Constructor " + n + " requires 'new'"); C.call(this, type, init); f.call(this, init || {}); }; W.prototype = C.prototype; C.prototype.constructor = W; Object.defineProperty(W, 'name', { value: n }); g[n] = W; }
  function mods(i){ this.ctrlKey = !!i.ctrlKey; this.shiftKey = !!i.shiftKey; this.altKey = !!i.altKey; this.metaKey = !!i.metaKey; }
  function mouse(i){ mods.call(this, i); var self = this; ['screenX', 'screenY', 'clientX', 'clientY', 'button', 'buttons', 'movementX', 'movementY'].forEach(function(k){ if (self[k] === undefined) self[k] = 0; }); if (this.pageX === undefined) this.pageX = this.clientX; if (this.pageY === undefined) this.pageY = this.clientY; if (this.offsetX === undefined) this.offsetX = this.clientX; if (this.offsetY === undefined) this.offsetY = this.clientY; if (this.x === undefined) this.x = this.clientX; if (this.y === undefined) this.y = this.clientY; if (this.relatedTarget === undefined) this.relatedTarget = null; if (this.view === undefined) this.view = null; if (this.detail === undefined) this.detail = 0; }
  wrap('MouseEvent', mouse);
  wrap('KeyboardEvent', function(i){ mods.call(this, i); if (this.key === undefined) this.key = ''; if (this.code === undefined) this.code = ''; this.repeat = !!i.repeat; this.isComposing = !!i.isComposing; if (this.location === undefined) this.location = 0; if (this.view === undefined) this.view = null; if (this.detail === undefined) this.detail = 0; });
  wrap('PointerEvent', function(i){ mouse.call(this, i); if (this.pointerId === undefined) this.pointerId = 1; if (this.width === undefined) this.width = 1; if (this.height === undefined) this.height = 1; if (this.pressure === undefined) this.pressure = 0; if (this.pointerType === undefined) this.pointerType = 'mouse'; if (this.isPrimary === undefined) this.isPrimary = true; });
  wrap('WheelEvent', function(i){ mouse.call(this, i); if (this.deltaX === undefined) this.deltaX = 0; if (this.deltaY === undefined) this.deltaY = 0; if (this.deltaZ === undefined) this.deltaZ = 0; if (this.deltaMode === undefined) this.deltaMode = 0; });
  wrap('FocusEvent', function(i){ if (this.relatedTarget === undefined) this.relatedTarget = null; });
  if (g.KeyboardEvent) { g.KeyboardEvent.prototype.getModifierState = function(k){ return k === 'Control' ? !!this.ctrlKey : k === 'Shift' ? !!this.shiftKey : k === 'Alt' ? !!this.altKey : k === 'Meta' ? !!this.metaKey : false; }; }
  if (g.MouseEvent) { g.MouseEvent.prototype.getModifierState = g.KeyboardEvent.prototype.getModifierState; }
})();
// ErrorEvent / MessageEvent defaults
(function(){ var EE = g.ErrorEvent; if (EE) { var d = function(type, init){ EE.call(this, type, init); if (this.message === undefined) this.message = ''; if (this.filename === undefined) this.filename = ''; if (this.lineno === undefined) this.lineno = 0; if (this.colno === undefined) this.colno = 0; if (this.error === undefined) this.error = null; }; } })();
})();
