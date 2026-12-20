(function(){
'use strict';
var D = __dom, P = __P, g = globalThis;
g.window = g; g.self = g; g.top = g; g.parent = g; g.frames = g;
// ---------- events ----------
function Event(type, init){ init = init || {}; this.type = type; this.bubbles = !!init.bubbles; this.cancelable = !!init.cancelable; this.defaultPrevented = false; this.target = null; this.currentTarget = null; this.timeStamp = D.now(); this._stop = false; this.detail = init.detail; Object.assign(this, init); }
Event.prototype.preventDefault = function(){ if (this.cancelable !== false) this.defaultPrevented = true; };
Event.prototype.stopPropagation = function(){ this._stop = true; };
Event.prototype.stopImmediatePropagation = function(){ this._stop = true; this._stopI = true; };
Event.prototype.composedPath = function(){ return []; };
g.Event = Event;
function mk(n, base){ g[n] = function(type, init){ Event.call(this, type, init); }; g[n].prototype = Object.create(base.prototype); g[n].prototype.constructor = g[n]; }
['CustomEvent','UIEvent','MouseEvent','KeyboardEvent','FocusEvent','InputEvent','PointerEvent','TouchEvent','WheelEvent','ErrorEvent','MessageEvent','PopStateEvent','HashChangeEvent','ProgressEvent','SubmitEvent','StorageEvent','AnimationEvent','TransitionEvent','ClipboardEvent','DragEvent'].forEach(function(n){ mk(n, Event); });
var LS = new WeakMap();
function listeners(t, create){ var m = LS.get(t); if (!m && create){ m = {}; LS.set(t, m); } return m; }
function EventTarget(){}
EventTarget.prototype.addEventListener = function(type, fn, opt){ if (!fn) return; var m = listeners(this, true), a = m[type] || (m[type] = []); var once = opt && typeof opt === 'object' && opt.once; for (var i = 0; i < a.length; i++) if (a[i].fn === fn) return; a.push({ fn: fn, once: once }); };
EventTarget.prototype.removeEventListener = function(type, fn){ var m = listeners(this); if (!m || !m[type]) return; m[type] = m[type].filter(function(x){ return x.fn !== fn; }); };
function invoke(t, ev){ var m = listeners(t); ev.currentTarget = t; var h = t['on' + ev.type]; if (typeof h === 'function'){ try { h.call(t, ev); } catch(e){ D.log('event handler error: ' + e); } } if (!m || !m[ev.type]) return; var a = m[ev.type].slice(); for (var i = 0; i < a.length; i++){ var l = a[i]; if (l.once) t.removeEventListener(ev.type, l.fn); try { if (typeof l.fn === 'function') l.fn.call(t, ev); else if (l.fn && l.fn.handleEvent) l.fn.handleEvent(ev); } catch(e){ D.log('event listener error: ' + e + (e && e.stack ? ' ' + e.stack : '')); } if (ev._stopI) break; } }
EventTarget.prototype.dispatchEvent = function(ev){ ev.target = ev.target || this; var path = [], n = this; while (n){ path.push(n); n = n.parentNode || (n === document ? window : null); } if (this === window) path = [window]; for (var i = 0; i < path.length; i++){ if (i > 0 && !ev.bubbles) break; invoke(path[i], ev); if (ev._stop) break; } if (g.__ce_hook) g.__ce_hook(); return !ev.defaultPrevented; };
g.EventTarget = EventTarget;
Object.setPrototypeOf(P, EventTarget.prototype);
// ---------- nodes ----------
function wrapList(a){ return a; }
var nodeProps = {
  nodeType: { get: function(){ var t = D.type(this); return t === 3 ? 3 : (this === document._root ? 9 : 1); } },
  nodeName: { get: function(){ var t = D.tag(this); return t === null ? '#text' : t.toUpperCase(); } },
  tagName: { get: function(){ var t = D.tag(this); return t === null ? undefined : t.toUpperCase(); } },
  localName: { get: function(){ return D.tag(this); } },
  parentNode: { get: function(){ return D.parent(this); } },
  parentElement: { get: function(){ var p = D.parent(this); return p && p !== document._root ? p : null; } },
  firstChild: { get: function(){ return D.first(this); } }, lastChild: { get: function(){ return D.last(this); } },
  nextSibling: { get: function(){ return D.next(this); } }, previousSibling: { get: function(){ return D.prev(this); } },
  firstElementChild: { get: function(){ var c = D.first(this); while (c && D.type(c) !== 1) c = D.next(c); return c; } },
  lastElementChild: { get: function(){ var c = D.last(this); while (c && D.type(c) !== 1) c = D.prev(c); return c; } },
  nextElementSibling: { get: function(){ var c = D.next(this); while (c && D.type(c) !== 1) c = D.next(c); return c; } },
  previousElementSibling: { get: function(){ var c = D.prev(this); while (c && D.type(c) !== 1) c = D.prev(c); return c; } },
  childNodes: { get: function(){ var a = [], c = D.first(this); while (c){ a.push(c); c = D.next(c); } return a; } },
  children: { get: function(){ var a = [], c = D.first(this); while (c){ if (D.type(c) === 1) a.push(c); c = D.next(c); } return a; } },
  childElementCount: { get: function(){ return this.children.length; } },
  hasChildNodes: { value: function(){ return !!D.first(this); } },
  textContent: { get: function(){ return D.text(this); }, set: function(v){ D.setText(this, String(v == null ? '' : v)); } },
  innerText: { get: function(){ return D.text(this); }, set: function(v){ D.setText(this, String(v == null ? '' : v)); } },
  nodeValue: { get: function(){ return D.type(this) === 3 ? D.text(this) : null; }, set: function(v){ if (D.type(this) === 3) D.setText(this, String(v)); } },
  data: { get: function(){ return D.text(this); }, set: function(v){ D.setText(this, String(v)); } },
  innerHTML: { get: function(){ return D.html(this, false); }, set: function(v){ D.setHTML(this, String(v == null ? '' : v)); } },
  outerHTML: { get: function(){ return D.html(this, true); }, set: function(h){ var p = this.parentNode; if (!p || p.nodeType === 9) throw new DOMException("Failed to set the 'outerHTML' property on 'Element': This element has no parent node.", 'NoModificationAllowedError'); this.insertAdjacentHTML('beforebegin', String(h)); p.removeChild(this); }, configurable: true },
  ownerDocument: { get: function(){ return document; } },
  isConnected: { get: function(){ var n = this; while (n){ if (n === document._root) return true; n = D.parent(n); } return false; } },
  id: { get: function(){ return D.getAttr(this, 'id') || ''; }, set: function(v){ D.setAttr(this, 'id', String(v)); } },
  className: { get: function(){ return D.getAttr(this, 'class') || ''; }, set: function(v){ D.setAttr(this, 'class', String(v)); } },
  src: { get: function(){ var v = D.getAttr(this, 'src'); return v == null ? '' : D.resolve(v); }, set: function(v){ D.setAttr(this, 'src', String(v)); } },
  href: { get: function(){ var v = D.getAttr(this, 'href'); return v == null ? '' : D.resolve(v); }, set: function(v){ D.setAttr(this, 'href', String(v)); } },
  value: { configurable: true, get: function(){ var v = D.getAttr(this, 'value'); if (v == null && D.tag(this) === 'textarea') return D.text(this); return v == null ? '' : v; }, set: function(v){ D.setAttr(this, 'value', String(v)); } },
  checked: { get: function(){ return D.getAttr(this, 'checked') !== null; }, set: function(v){ if (v) D.setAttr(this, 'checked', ''); else D.delAttr(this, 'checked'); } },
  disabled: { get: function(){ return D.getAttr(this, 'disabled') !== null; }, set: function(v){ if (v) D.setAttr(this, 'disabled', ''); else D.delAttr(this, 'disabled'); } },
  hidden: { get: function(){ return D.getAttr(this, 'hidden') !== null; }, set: function(v){ if (v) D.setAttr(this, 'hidden', ''); else D.delAttr(this, 'hidden'); } },
  type: { get: function(){ return D.getAttr(this, 'type') || ''; }, set: function(v){ D.setAttr(this, 'type', String(v)); } },
  name: { get: function(){ return D.getAttr(this, 'name') || ''; }, set: function(v){ D.setAttr(this, 'name', String(v)); } },
  title: { get: function(){ return D.getAttr(this, 'title') || ''; }, set: function(v){ D.setAttr(this, 'title', String(v)); } },
  placeholder: { get: function(){ return D.getAttr(this, 'placeholder') || ''; }, set: function(v){ D.setAttr(this, 'placeholder', String(v)); } },
  htmlFor: { get: function(){ return D.getAttr(this, 'for') || ''; }, set: function(v){ D.setAttr(this, 'for', String(v)); } },
  tabIndex: { get: function(){ return +(D.getAttr(this, 'tabindex') || 0); }, set: function(v){ D.setAttr(this, 'tabindex', String(v)); } },
  offsetWidth: { get: function(){ var r = D.rect(this); return r ? r[2] : 0; } }, offsetHeight: { get: function(){ var r = D.rect(this); return r ? r[3] : 0; } },
  offsetTop: { get: function(){ var r = D.rect(this); if (!r) return 0; var p = this.offsetParent, pr = p && p !== document.body && p !== document.documentElement ? D.rect(p) : null; return r[1] - (pr ? pr[1] : 0); } },
  offsetLeft: { get: function(){ var r = D.rect(this); if (!r) return 0; var p = this.offsetParent, pr = p && p !== document.body && p !== document.documentElement ? D.rect(p) : null; return r[0] - (pr ? pr[0] : 0); } },
  clientWidth: { get: function(){ if (this === document.documentElement) return window.innerWidth; var r = D.rect(this); if (!r || D.cs(this, 'display') === 'inline') return 0; return Math.max(0, r[2] - (parseFloat(D.cs(this, 'border-left-width')) || 0) - (parseFloat(D.cs(this, 'border-right-width')) || 0)); } },
  clientHeight: { get: function(){ if (this === document.documentElement) return window.innerHeight; var r = D.rect(this); if (!r || D.cs(this, 'display') === 'inline') return 0; return Math.max(0, r[3] - (parseFloat(D.cs(this, 'border-top-width')) || 0) - (parseFloat(D.cs(this, 'border-bottom-width')) || 0)); } },
  clientTop: { get: function(){ return parseFloat(D.cs(this, 'border-top-width')) || 0; } }, clientLeft: { get: function(){ return parseFloat(D.cs(this, 'border-left-width')) || 0; } },
  scrollTop: { configurable: true, value: 0, writable: true }, scrollLeft: { value: 0, writable: true },
  scrollHeight: { get: function(){ var r = D.rect(this); return r ? Math.max(r[3], this === document.documentElement || this === document.body ? window.innerHeight : 0) : 0; } },
  scrollWidth: { get: function(){ var r = D.rect(this); return r ? r[2] : 0; } },
  offsetParent: { get: function(){ var t = String(this.tagName || '').toLowerCase(); if (t === 'body' || t === 'html' || D.cs(this, 'display') === 'none' || D.cs(this, 'position') === 'fixed') return null; var p = this.parentNode; while (p && p.nodeType === 1) { var pt = String(p.tagName).toLowerCase(); if (pt === 'body') return p; if (D.cs(p, 'position') !== 'static' || pt === 'td' || pt === 'th' || pt === 'table') return p; p = p.parentNode; } return document.body; } },
  isContentEditable: { get: function(){ return false; } },
  complete: { get: function(){ return true; } }, naturalWidth: { get: function(){ return 0; } }, naturalHeight: { get: function(){ return 0; } },
  classList: { get: function(){ var el = this; function list(){ return (D.getAttr(el, 'class') || '').split(/\s+/).filter(Boolean); } function set(a){ D.setAttr(el, 'class', a.join(' ')); }
      return { add: function(){ var a = list(); for (var i = 0; i < arguments.length; i++) if (a.indexOf(arguments[i]) < 0) a.push(arguments[i]); set(a); }, remove: function(){ var a = list(), r = Array.prototype.slice.call(arguments); set(a.filter(function(x){ return r.indexOf(x) < 0; })); }, contains: function(c){ return list().indexOf(c) >= 0; }, toggle: function(c, f){ var h = list().indexOf(c) >= 0; if (f === undefined) f = !h; if (f) this.add(c); else this.remove(c); return !!f; }, replace: function(a, b){ var l = list(), i = l.indexOf(a); if (i < 0) return false; l[i] = b; set(l); return true; }, item: function(i){ return list()[i] || null; }, get length(){ return list().length; }, toString: function(){ return list().join(' '); }, forEach: function(f){ list().forEach(f); }, [Symbol.iterator]: function(){ return list()[Symbol.iterator](); } }; } },
  dataset: { get: function(){ var el = this; return new Proxy({}, { get: function(t, k){ if (typeof k !== 'string') return undefined; var v = D.getAttr(el, 'data-' + k.replace(/[A-Z]/g, function(m){ return '-' + m.toLowerCase(); })); return v === null ? undefined : v; }, set: function(t, k, v){ D.setAttr(el, 'data-' + k.replace(/[A-Z]/g, function(m){ return '-' + m.toLowerCase(); }), String(v)); return true; }, has: function(t, k){ return D.getAttr(el, 'data-' + k.replace(/[A-Z]/g, function(m){ return '-' + m.toLowerCase(); })) !== null; } }); } },
  attributes: { get: function(){ var el = this, a = D.attrs(this).map(function(p){ return { name: p[0], localName: p[0], value: p[1], nodeName: p[0], nodeValue: p[1], nodeType: 2, ownerElement: el, specified: true }; }); a.getNamedItem = function(n){ return a.filter(function(x){ return x.name === String(n).toLowerCase(); })[0] || null; }; a.item = function(i){ return a[i] || null; }; a.removeNamedItem = function(n){ var x = a.getNamedItem(n); D.delAttr(el, String(n).toLowerCase()); return x; }; a.setNamedItem = function(x){ D.setAttr(el, x.name, x.value); return null; }; return a; } },
  style: { get: function(){ var el = this; if (el.__style) return el.__style;
      function parse(){ var o = {}, s = D.getAttr(el, 'style') || ''; s.split(';').forEach(function(d){ var i = d.indexOf(':'); if (i > 0) o[d.slice(0, i).trim()] = d.slice(i + 1).trim(); }); return o; }
      function save(o){ var s = ''; for (var k in o) if (o[k] !== '' && o[k] != null) s += k + ':' + o[k] + ';'; D.setAttr(el, 'style', s); }
      function kebab(k){ return k.replace(/[A-Z]/g, function(m){ return '-' + m.toLowerCase(); }); }
      var st = new Proxy({}, { get: function(t, k){ if (k === 'setProperty') return function(p, v){ var o = parse(); o[p] = v; save(o); }; if (k === 'removeProperty') return function(p){ var o = parse(), v = o[p] || ''; delete o[p]; save(o); return v; }; if (k === 'getPropertyValue') return function(p){ return parse()[p] || ''; }; if (k === 'cssText') return D.getAttr(el, 'style') || ''; if (k === 'length') return Object.keys(parse()).length; if (typeof k !== 'string') return undefined; return parse()[kebab(k)] || ''; },
        set: function(t, k, v){ if (k === 'cssText'){ D.setAttr(el, 'style', String(v)); return true; } var o = parse(); o[kebab(k)] = String(v); save(o); return true; } });
      el.__style = st; return st; } }
};
Object.defineProperties(P, nodeProps);
var methods = {
  getAttribute: function(n){ var v = D.getAttr(this, String(n).toLowerCase()); return v === undefined ? null : v; },
  setAttribute: function(n, v){ D.setAttr(this, String(n).toLowerCase(), String(v)); },
  removeAttribute: function(n){ D.delAttr(this, String(n).toLowerCase()); },
  hasAttribute: function(n){ return D.getAttr(this, String(n).toLowerCase()) !== null; },
  hasAttributes: function(){ return D.attrs(this).length > 0; },
  toggleAttribute: function(n, f){ var h = this.hasAttribute(n); if (f === undefined) f = !h; if (f) this.setAttribute(n, ''); else this.removeAttribute(n); return !!f; },
  getAttributeNames: function(){ return D.attrs(this).map(function(p){ return p[0]; }); },
  appendChild: function(c){ if (c && c.nodeType === 11){ var k; while ((k = D.first(c))) D.append(this, k); return c; } D.append(this, c); return c; },
  insertBefore: function(c, ref){ if (c && c.nodeType === 11){ var k; while ((k = D.first(c))) D.append(this, k, ref); return c; } D.append(this, c, ref || null); return c; },
  removeChild: function(c){ if (D.parent(c) === this) D.remove(c); return c; },
  replaceChild: function(n, o){ D.append(this, n, o); D.remove(o); return o; },
  remove: function(){ D.remove(this); },
  append: function(){ for (var i = 0; i < arguments.length; i++){ var a = arguments[i]; this.appendChild(typeof a === 'object' && a ? a : document.createTextNode(String(a))); } },
  prepend: function(){ var f = D.first(this); for (var i = 0; i < arguments.length; i++){ var a = arguments[i]; this.insertBefore(typeof a === 'object' && a ? a : document.createTextNode(String(a)), f); } },
  before: function(n){ var p = D.parent(this); if (p) p.insertBefore(typeof n === 'object' ? n : document.createTextNode(String(n)), this); },
  after: function(n){ var p = D.parent(this); if (p) p.insertBefore(typeof n === 'object' ? n : document.createTextNode(String(n)), D.next(this)); },
  replaceWith: function(n){ var p = D.parent(this); if (p){ p.insertBefore(n, this); D.remove(this); } },
  replaceChildren: function(){ D.setText(this, ''); this.append.apply(this, arguments); },
  insertAdjacentHTML: function(pos, html){ var t = document.createElement('div'); t.innerHTML = html; var k; pos = String(pos).toLowerCase(); while ((k = D.first(t))){ if (pos === 'beforeend') D.append(this, k); else if (pos === 'afterbegin') D.append(this, k, D.first(this)); else if (pos === 'beforebegin') D.append(D.parent(this), k, this); else D.append(D.parent(this), k, D.next(this)); } },
  insertAdjacentElement: function(pos, el){ pos = String(pos).toLowerCase(); if (pos === 'beforeend') D.append(this, el); else if (pos === 'afterbegin') D.append(this, el, D.first(this)); else if (pos === 'beforebegin') D.append(D.parent(this), el, this); else D.append(D.parent(this), el, D.next(this)); return el; },
  cloneNode: function(deep){ return D.clone(this, !!deep); },
  contains: function(n){ while (n){ if (n === this) return true; n = D.parent(n); } return false; },
  compareDocumentPosition: function(){ return 0; }, isSameNode: function(n){ return n === this; }, isEqualNode: function(n){ return n === this; }, normalize: function(){},
  matches: function(s){ return D.matches(this, s); }, webkitMatchesSelector: function(s){ return D.matches(this, s); },
  closest: function(s){ var n = this; while (n && D.type(n) === 1){ if (D.matches(n, s)) return n; n = D.parent(n); } return null; },
  querySelector: function(s){ var r = D.qsa(this, s, true); return r.length ? r[0] : null; },
  querySelectorAll: function(s){ return D.qsa(this, s, false); },
  getElementsByTagName: function(t){ t = String(t).toLowerCase(); return D.qsa(this, t === '*' ? '*' : t, false); },
  getElementsByClassName: function(c){ return D.qsa(this, '.' + String(c).trim().split(/\s+/).join('.'), false); },
  getElementById: function(i){ return D.qsa(this, '#' + i, true)[0] || null; },
  getBoundingClientRect: function(){ var r = D.rect(this) || [0, 0, 0, 0]; return { x: r[0], y: r[1], left: r[0], top: r[1], width: r[2], height: r[3], right: r[0] + r[2], bottom: r[1] + r[3], toJSON: function(){ return this; } }; }, getClientRects: function(){ var r = D.rect(this); return r && (r[2] || r[3]) ? [this.getBoundingClientRect()] : []; },
  focus: function(){ var prev = document.__active; if (prev === this) return; if (prev && prev !== this) prev.blur(); document.__active = this; this.dispatchEvent(new FocusEvent('focus', { relatedTarget: prev || null })); this.dispatchEvent(new FocusEvent('focusin', { bubbles: true, relatedTarget: prev || null })); }, blur: function(){ if (document.__active === this) { document.__active = null; this.dispatchEvent(new FocusEvent('blur')); this.dispatchEvent(new FocusEvent('focusout', { bubbles: true })); } }, click: function(){ var e = new MouseEvent('click', { bubbles: true, cancelable: true }); this.dispatchEvent(e); },
  scrollIntoView: function(){}, scrollTo: function(){}, scroll: function(){}, scrollBy: function(){}, select: function(){}, setSelectionRange: function(){}, play: function(){ return Promise.resolve(); }, pause: function(){}, load: function(){}, showModal: function(){ D.setAttr(this, 'open', ''); }, close: function(){ D.delAttr(this, 'open'); }, setPointerCapture: function(){}, releasePointerCapture: function(){}, attachShadow: function(){ return this; }, animate: function(){ return { finished: Promise.resolve(), cancel: function(){}, play: function(){}, pause: function(){}, onfinish: null }; }, getAnimations: function(){ return []; },
  checkValidity: function(){ return true; }, reportValidity: function(){ return true; }, requestSubmit: function(){ var ev = new Event('submit', { bubbles: true, cancelable: true }); this.dispatchEvent(ev); if (!ev.defaultPrevented) this.submit(); }, submit: function(){ var r = D.submitform(this); if (r) { g.__nav = r[0]; g.__navm = r[1]; g.__navb = r[2]; } }, reset: function(){}
};
Object.keys(methods).forEach(function(k){ Object.defineProperty(P, k, { value: methods[k], writable: true, configurable: true }); });
// ---------- document ----------
var root = D.root();
function find(tag){ var r = D.qsa(root, tag, true); return r.length ? r[0] : null; }
var document = new (function Document(){})(); Object.setPrototypeOf(document, EventTarget.prototype);
g.document = document; document._root = root;
function frag(){ var f = D.create('#fragment'); return f; }
Object.defineProperties(document, {
  documentElement: { get: function(){ return find('html') || root; } }, head: { get: function(){ var h = find('head'); if (!h) { var de = find('html') || root; h = document.createElement('head'); try { de.insertBefore(h, de.firstChild); } catch(e){} } return h; } }, body: { get: function(){ var b = find('body'); if (!b) { var de = find('html') || root; b = document.createElement('body'); try { de.appendChild(b); } catch(e){} } return b; } },
  nodeType: { value: 9 }, nodeName: { value: '#document' }, defaultView: { get: function(){ return window; } }, ownerDocument: { value: null },
  title: { get: function(){ var t = find('title'); return t ? D.text(t) : ''; }, set: function(v){ var t = find('title'); if (t) D.setText(t, String(v)); } },
  readyState: { get: function(){ return g.__ready || 'loading'; } }, URL: { get: function(){ return D.base(); } }, documentURI: { get: function(){ return D.base(); } }, baseURI: { get: function(){ return D.base(); } }, referrer: { value: '' }, domain: { get: function(){ return location.hostname; } },
  cookie: { get: function(){ return g.__cookie || ''; }, set: function(v){ g.__cookie = (g.__cookie ? g.__cookie + '; ' : '') + String(v).split(';')[0]; } },
  activeElement: { get: function(){ return this.__active || this.body; } }, hidden: { value: false }, visibilityState: { value: 'visible' }, characterSet: { value: 'UTF-8' }, contentType: { value: 'text/html' }, compatMode: { value: 'CSS1Compat' },
  scripts: { get: function(){ return D.qsa(root, 'script', false); } }, images: { get: function(){ return D.qsa(root, 'img', false); } }, forms: { configurable: true, get: function(){ return D.qsa(root, 'form', false); } }, links: { get: function(){ return D.qsa(root, 'a[href]', false); } }, styleSheets: { configurable: true, get: function(){ return []; } },
  firstChild: { get: function(){ return root; } }, childNodes: { get: function(){ return [root]; } }, children: { get: function(){ return D.qsa(root, 'html', false); } },
  fonts: { get: function(){ return { ready: Promise.resolve(), load: function(){ return Promise.resolve([]); }, check: function(){ return true; }, addEventListener: function(){}, forEach: function(){} }; } },
  hasFocus: { value: function(){ return true; } }, exitFullscreen: { value: function(){ return Promise.resolve(); }, writable: true, configurable: true }, fullscreenElement: { value: null, configurable: true }, currentScript: { get: function(){ return g.__cs || null; }, configurable: true }
});
['getElementById','querySelector','querySelectorAll','getElementsByTagName','getElementsByClassName'].forEach(function(m){ document[m] = function(){ return methods[m].apply(root, arguments); }; });
document.createElement = function(t){ return D.create(String(t)); };
document.createElementNS = function(ns, t){ return D.create(String(t)); };
document.createTextNode = function(t){ return D.createText(String(t)); };
document.createComment = function(t){ return D.createText(''); };
document.createDocumentFragment = function(){ var f = D.create('div'); Object.defineProperty(f, 'nodeType', { value: 11 }); return f; };
document.createEvent = function(t){ var e = new Event(''); e.initEvent = function(ty, b, c){ e.type = ty; e.bubbles = b; e.cancelable = c; }; e.initCustomEvent = function(ty, b, c, d){ e.type = ty; e.bubbles = b; e.cancelable = c; e.detail = d; }; return e; };
document.createRange = function(){ return { setStart: function(){}, setEnd: function(){}, selectNodeContents: function(){}, collapse: function(){}, getBoundingClientRect: function(){ return { top: 0, left: 0, width: 0, height: 0 }; }, getClientRects: function(){ return []; }, createContextualFragment: function(h){ var d = document.createElement('div'); d.innerHTML = h; return d; }, commonAncestorContainer: null }; };
document.createTreeWalker = function(){ return { nextNode: function(){ return null; } }; };
document.getSelection = function(){ return { rangeCount: 0, removeAllRanges: function(){}, addRange: function(){}, toString: function(){ return ''; } }; };
document.write = function(h){ var b = document.body || document.documentElement; var d = document.createElement('div'); d.innerHTML = String(h); var k; while ((k = D.first(d))) D.append(b, k); };
document.writeln = document.write; document.open = function(){ return document; }; document.close = function(){};
document.execCommand = function(){ return false; }; document.elementFromPoint = function(){ return null; }; document.elementsFromPoint = function(){ return []; };
document.adoptNode = function(n){ return n; }; document.importNode = function(n, d){ return D.clone(n, !!d); };
document.querySelector = document.querySelector;
// ---------- window ----------
var url = D.base(), m = /^([a-z]+:)\/\/([^\/?#:]+)(?::(\d+))?([^?#]*)(\?[^#]*)?(#.*)?/i.exec(url) || [];
g.location = { href: url, protocol: m[1] || 'about:', host: (m[2] || '') + (m[3] ? ':' + m[3] : ''), hostname: m[2] || '', port: m[3] || '', pathname: m[4] || '/', search: m[5] || '', hash: m[6] || '', origin: (m[1] || '') + '//' + (m[2] || '') + (m[3] ? ':' + m[3] : ''), assign: function(u){ g.__nav = D.resolve(String(u)); }, replace: function(u){ g.__nav = D.resolve(String(u)); }, reload: function(){}, toString: function(){ return this.href; } };
(function(){ var cur = g.location.href; Object.defineProperty(g.location, 'href', { get: function(){ return cur; }, set: function(v){ var r = D.resolve(String(v)), h = r.indexOf('#'), c = cur.indexOf('#'); if ((h < 0 ? r : r.slice(0, h)) === (c < 0 ? cur : cur.slice(0, c)) && h >= 0) { cur = r; this.hash = r.slice(h); return; } g.__nav = r; }, enumerable: true, configurable: true }); Object.defineProperty(g.location, '__set', { value: function(r){ cur = r; }, enumerable: false }); })();
g.history = { length: 1, state: null, pushState: function(s, t, u){ this.state = s; if (u) { var r = D.resolve(String(u)); location.__set(r); var q = /^([a-z]+:)\/\/([^\/?#:]+)(?::(\d+))?([^?#]*)(\?[^#]*)?(#.*)?/i.exec(r); if (q){ location.pathname = q[4] || '/'; location.search = q[5] || ''; location.hash = q[6] || ''; } } }, replaceState: function(s, t, u){ this.pushState(s, t, u); }, back: function(){}, forward: function(){}, go: function(){}, scrollRestoration: 'auto' };
g.navigator = { userAgent: 'Mozilla/5.0 (X11; Linux x86_64) Meridien/57', platform: 'Linux x86_64', language: 'en-US', languages: ['en-US', 'en'], onLine: true, cookieEnabled: true, hardwareConcurrency: 2, deviceMemory: 4, maxTouchPoints: 0, vendor: '', webdriver: false, doNotTrack: null, clipboard: { writeText: function(){ return Promise.resolve(); }, readText: function(){ return Promise.resolve(''); } }, sendBeacon: function(){ return true; }, serviceWorker: { register: function(){ return Promise.reject(new Error('no service workers')); }, ready: new Promise(function(){}), getRegistrations: function(){ return Promise.resolve([]); } }, mediaDevices: { getUserMedia: function(){ return Promise.reject(new Error('NotAllowedError')); }, enumerateDevices: function(){ return Promise.resolve([]); } }, permissions: { query: function(){ return Promise.resolve({ state: 'denied', addEventListener: function(){} }); } }, geolocation: { getCurrentPosition: function(a, e){ if (e) e({ code: 1 }); } }, connection: { effectiveType: '4g', saveData: false, addEventListener: function(){} }, plugins: [], mimeTypes: [] };
g.screen = { width: 1920, height: 1080, availWidth: 1920, availHeight: 1080, colorDepth: 24, pixelDepth: 24, orientation: { type: 'landscape-primary', addEventListener: function(){} } };
Object.defineProperties(g, { innerWidth: { get: function(){ return D.viewport()[0]; }, set: function(){}, configurable: true }, innerHeight: { get: function(){ return D.viewport()[1]; }, set: function(){}, configurable: true }, outerWidth: { get: function(){ return D.viewport()[0]; }, set: function(){}, configurable: true }, outerHeight: { get: function(){ return D.viewport()[1] + 80; }, set: function(){}, configurable: true } }); g.devicePixelRatio = 1; g.scrollX = g.pageXOffset = 0; g.scrollY = g.pageYOffset = 0;
g.scrollTo = g.scroll = g.scrollBy = g.focus = g.blur = g.print = g.stop = function(){}; g.alert = g.confirm = g.prompt = function(){ return null; };
g.open = function(){ return null; }; g.close = function(){};
g.getComputedStyle = function(el){ var st = el && el.style; function kebab(k){ return k.replace(/[A-Z]/g, function(c){ return '-' + c.toLowerCase(); }); } function get(p){ var v = el && el.nodeType === 1 ? D.cs(el, p) : undefined; if (v !== undefined) return v; return st ? st.getPropertyValue(p) || '' : ''; } return new Proxy({}, { get: function(t, k){ if (k === 'getPropertyValue') return function(p){ return get(String(p)); }; if (k === 'getPropertyPriority') return function(){ return ''; }; if (k === 'item') return function(){ return ''; }; if (k === 'length') return 0; if (k === 'cssFloat') return get('float'); if (typeof k !== 'string') return undefined; return get(k.indexOf('-') === 0 ? k : kebab(k)); }, has: function(){ return true; } }); };
g.matchMedia = function(q){ var dark = /prefers-color-scheme:\s*dark/.test(q), w = /max-width:\s*(\d+)/.exec(q), mw = /min-width:\s*(\d+)/.exec(q); var ok = dark ? false : (w ? innerWidth <= +w[1] : (mw ? innerWidth >= +mw[1] : /reduce/.test(q) ? false : false)); return { matches: ok, media: q, onchange: null, addListener: function(){}, removeListener: function(){}, addEventListener: function(){}, removeEventListener: function(){}, dispatchEvent: function(){ return true; } }; };
g.requestIdleCallback = function(f){ return setTimeout(function(){ f({ didTimeout: false, timeRemaining: function(){ return 10; } }); }, 1); }; g.cancelIdleCallback = function(i){ clearTimeout(i); };
g.getSelection = document.getSelection;
g.performance = { now: function(){ return D.now(); }, timeOrigin: Date.now(), mark: function(){}, measure: function(){}, getEntriesByType: function(){ return []; }, getEntriesByName: function(){ return []; }, getEntries: function(){ return []; }, timing: { navigationStart: Date.now() }, clearMarks: function(){}, clearMeasures: function(){}, toJSON: function(){ return {}; } };
g.crypto = { getRandomValues: function(a){ for (var i = 0; i < a.length; i++) a[i] = Math.floor(Math.random() * 4294967296); return a; }, randomUUID: function(){ return 'xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx'.replace(/[xy]/g, function(c){ var r = Math.random() * 16 | 0; return (c === 'x' ? r : (r & 3 | 8)).toString(16); }); }, subtle: {} };
g.console = (function(){ var f = function(l){ return function(){ var s = Array.prototype.map.call(arguments, function(a){ try { return typeof a === 'string' ? a : (a instanceof Error ? a.stack || String(a) : JSON.stringify(a)); } catch(e){ return String(a); } }).join(' '); D.log(l + s); }; }; return { log: f(''), info: f(''), debug: f(''), warn: f('warn: '), error: f('error: '), trace: f(''), assert: function(c){ if (!c) D.log('assert failed'); }, dir: f(''), table: f(''), group: function(){}, groupEnd: function(){}, groupCollapsed: function(){}, time: function(){}, timeEnd: function(){}, count: function(){}, clear: function(){} }; })();
function Store(){ var d = {}; return new Proxy({}, { get: function(t, k){ if (k === 'getItem') return function(x){ return x in d ? d[x] : null; }; if (k === 'setItem') return function(x, v){ d[x] = String(v); }; if (k === 'removeItem') return function(x){ delete d[x]; }; if (k === 'clear') return function(){ d = {}; }; if (k === 'key') return function(i){ return Object.keys(d)[i] || null; }; if (k === 'length') return Object.keys(d).length; return k in d ? d[k] : undefined; }, set: function(t, k, v){ d[k] = String(v); return true; }, ownKeys: function(){ return Object.keys(d); }, getOwnPropertyDescriptor: function(t, k){ return k in d ? { value: d[k], enumerable: true, configurable: true } : undefined; } }); }
g.localStorage = Store(); g.sessionStorage = Store();
g.indexedDB = { open: function(){ var r = { onerror: null, onsuccess: null }; setTimeout(function(){ if (r.onerror) r.onerror({ target: r }); }, 0); return r; } };
g.caches = { open: function(){ return Promise.resolve({ match: function(){ return Promise.resolve(undefined); }, put: function(){ return Promise.resolve(); }, add: function(){ return Promise.resolve(); } }); }, match: function(){ return Promise.resolve(undefined); }, has: function(){ return Promise.resolve(false); }, keys: function(){ return Promise.resolve([]); } };
// observers
g.MutationObserver = function(cb){ this.observe = function(){}; this.disconnect = function(){}; this.takeRecords = function(){ return []; }; };
g.ResizeObserver = function(cb){ this.observe = function(el){ setTimeout(function(){ try { cb([{ target: el, contentRect: { width: 0, height: 0 } }]); } catch(e){} }, 0); }; this.unobserve = this.disconnect = function(){}; };
g.IntersectionObserver = function(cb){ var self = this; this.observe = function(el){ setTimeout(function(){ try { cb([{ target: el, isIntersecting: true, intersectionRatio: 1, boundingClientRect: {}, time: 0 }], self); } catch(e){} }, 0); }; this.unobserve = this.disconnect = function(){}; this.takeRecords = function(){ return []; }; };
g.PerformanceObserver = function(){ this.observe = this.disconnect = function(){}; }; g.PerformanceObserver.supportedEntryTypes = [];
g.CSS = { supports: function(){ return false; }, escape: function(s){ return String(s).replace(/[^\w-]/g, '\\$&'); } };
g.CSSStyleSheet = function(){ this.replaceSync = this.replace = function(){}; this.insertRule = function(){ return 0; }; this.cssRules = []; };
g.Node = function(){}; g.Node.prototype = P; g.Node.ELEMENT_NODE = 1; g.Node.TEXT_NODE = 3; g.Node.DOCUMENT_NODE = 9; g.Node.DOCUMENT_FRAGMENT_NODE = 11;
try { Object.defineProperty(P, Symbol.toStringTag, { get: function(){ var t = this.nodeType; return t === 1 ? (/^(svg|path|g|circle|rect|line|polygon|polyline|ellipse|defs|use|symbol|text|tspan|clippath|mask|lineargradient|radialgradient|stop)$/i.test(this.localName || '') ? 'SVGElement' : 'HTMLElement') : t === 3 ? 'Text' : t === 8 ? 'Comment' : t === 9 ? 'HTMLDocument' : t === 11 ? 'DocumentFragment' : 'Node'; }, configurable: true }); } catch(e){}
g.HTMLSlotElement = function HTMLSlotElement(){}; g.Element = g.HTMLElement = g.SVGElement = g.Node; g.Text = g.Comment = g.DocumentFragment = g.Document = g.Window = g.ShadowRoot = g.Node;
['HTMLInputElement','HTMLDivElement','HTMLAnchorElement','HTMLImageElement','HTMLButtonElement','HTMLFormElement','HTMLTextAreaElement','HTMLSelectElement','HTMLCanvasElement','HTMLScriptElement','HTMLStyleElement','HTMLLinkElement','HTMLIFrameElement','HTMLVideoElement','HTMLAudioElement','HTMLMediaElement','HTMLBodyElement','HTMLSpanElement','HTMLElement'].forEach(function(n){ g[n] = g.Node; });
Object.defineProperty(g.Node, Symbol.hasInstance, { value: function(o){ return !!o && typeof o === 'object' && Object.getPrototypeOf(o) === P; } });
// ---------- form controls as scripts expect them: select/option state, form.elements, FormData(form), details/dialog ----------
(function(){
  var origV = Object.getOwnPropertyDescriptor(P, 'value');
  function tg(n){ return D.tag(n); }
  function optList(sel){ return Array.prototype.slice.call(sel.querySelectorAll('option')); }
  function selOpt(sel){ var o = optList(sel), i; for (i = 0; i < o.length; i++) if (D.getAttr(o[i], 'selected') !== null) return o[i]; if (D.getAttr(sel, 'multiple') !== null) return null; for (i = 0; i < o.length; i++) if (D.getAttr(o[i], 'disabled') === null) return o[i]; return null; }
  function optVal(o){ var v = D.getAttr(o, 'value'); return v == null ? String(o.textContent || '').replace(/\s+/g, ' ').trim() : v; }
  function selectIndex(sel, idx){ var o = optList(sel), i; for (i = 0; i < o.length; i++) { if (i === idx) D.setAttr(o[i], 'selected', ''); else D.delAttr(o[i], 'selected'); } }
  Object.defineProperty(P, 'value', { configurable: true,
    get: function(){ var t = tg(this); if (t === 'select') { var o = selOpt(this); return o ? optVal(o) : ''; } if (t === 'option') return optVal(this); if (t === 'input' && /^(checkbox|radio)$/i.test(D.getAttr(this, 'type') || '') && D.getAttr(this, 'value') == null) return 'on'; return origV.get.call(this); },
    set: function(v){ var t = tg(this); if (t === 'select') { var o = optList(this), i; v = String(v); for (i = 0; i < o.length; i++) if (optVal(o[i]) === v) { selectIndex(this, i); return; } for (i = 0; i < o.length; i++) D.delAttr(o[i], 'selected'); return; } origV.set.call(this, v); } });
  Object.defineProperty(P, 'selectedIndex', { configurable: true,
    get: function(){ if (tg(this) !== 'select') return undefined; var s = selOpt(this); return s ? optList(this).indexOf(s) : -1; },
    set: function(i){ if (tg(this) === 'select') selectIndex(this, +i); } });
  Object.defineProperty(P, 'options', { configurable: true, get: function(){ if (tg(this) !== 'select' && tg(this) !== 'datalist') return undefined; var a = optList(this), sel = this; a.item = function(i){ return a[i] || null; }; a.namedItem = function(n){ return a.filter(function(o){ return o.id === n || o.getAttribute('name') === n; })[0] || null; }; a.add = function(o, b){ sel.insertBefore(o, b || null); }; a.remove = function(i){ if (a[i]) a[i].remove(); }; Object.defineProperty(a, 'selectedIndex', { get: function(){ return sel.selectedIndex; } }); return a; } });
  Object.defineProperty(P, 'selectedOptions', { configurable: true, get: function(){ if (tg(this) !== 'select') return undefined; return optList(this).filter(function(o){ return D.getAttr(o, 'selected') !== null; }).concat(this.selectedIndex >= 0 && D.getAttr(this, 'multiple') === null && !optList(this).some(function(o){ return D.getAttr(o, 'selected') !== null; }) ? [selOpt(this)] : []); } });
  Object.defineProperty(P, 'selected', { configurable: true,
    get: function(){ if (tg(this) !== 'option') return undefined; var sel = this.parentNode; while (sel && tg(sel) !== 'select') sel = sel.parentNode; return sel ? selOpt(sel) === this : D.getAttr(this, 'selected') !== null; },
    set: function(v){ if (tg(this) !== 'option') return; if (v) { var sel = this.parentNode; while (sel && tg(sel) !== 'select') sel = sel.parentNode; if (sel && D.getAttr(sel, 'multiple') === null) selectIndex(sel, optList(sel).indexOf(this)); else D.setAttr(this, 'selected', ''); } else D.delAttr(this, 'selected'); } });
  Object.defineProperty(P, 'defaultSelected', { configurable: true, get: function(){ return D.getAttr(this, 'selected') !== null; } });
  Object.defineProperty(P, 'index', { configurable: true, get: function(){ if (tg(this) !== 'option') return undefined; var sel = this.parentNode; while (sel && tg(sel) !== 'select') sel = sel.parentNode; return sel ? optList(sel).indexOf(this) : 0; } });
  Object.defineProperty(P, 'text', { configurable: true, get: function(){ return tg(this) === 'a' || tg(this) === 'option' || tg(this) === 'title' || tg(this) === 'script' ? String(this.textContent || '') : undefined; }, set: function(v){ this.textContent = String(v); } });
  function formControls(f){ var id = f.id, all = Array.prototype.slice.call(f.querySelectorAll('input,select,textarea,button,fieldset,object,output')); if (id) Array.prototype.slice.call(document.querySelectorAll('[form="' + id + '"]')).forEach(function(c){ if (all.indexOf(c) < 0) all.push(c); }); return all.filter(function(c){ var o = c.getAttribute('form'); return !o || o === id; }); }
  Object.defineProperty(P, 'elements', { configurable: true, get: function(){ if (tg(this) !== 'form') return undefined; var a = formControls(this); a.item = function(i){ return a[i] || null; }; a.namedItem = function(n){ return a.filter(function(c){ return c.id === n || c.getAttribute('name') === n; })[0] || null; }; a.forEach(function(c){ var n = c.getAttribute('name') || c.id; if (n && !(n in a)) try { a[n] = c; } catch(e){} }); return a; } });
  Object.defineProperty(P, 'form', { configurable: true, get: function(){ var t = tg(this); if (!/^(input|select|textarea|button|fieldset|output|object|label)$/.test(t)) return undefined; var fid = this.getAttribute('form'); if (fid) return document.getElementById(fid); var p = this.parentNode; while (p && p.nodeType === 1) { if (tg(p) === 'form') return p; p = p.parentNode; } return null; } });
  Object.defineProperty(P, 'length', { configurable: true, get: function(){ var t = tg(this); if (t === 'form') return formControls(this).length; if (t === 'select') return optList(this).length; return undefined; } });
  var oldFD = g.FormData;
  g.FormData = function FormData(form){ var l = []; var self = this;
    this.append = function(k, v){ l.push([String(k), v]); }; this.set = function(k, v){ k = String(k); var i = -1, j; for (j = 0; j < l.length; j++) if (l[j][0] === k) { if (i < 0) { i = j; l[j][1] = v; } else { l.splice(j, 1); j--; } } if (i < 0) l.push([k, v]); };
    this.delete = function(k){ l = l.filter(function(p){ return p[0] !== String(k); }); }; this.get = function(k){ for (var i = 0; i < l.length; i++) if (l[i][0] === k) return l[i][1]; return null; };
    this.getAll = function(k){ return l.filter(function(p){ return p[0] === k; }).map(function(p){ return p[1]; }); }; this.has = function(k){ return this.get(k) !== null; };
    this.entries = function(){ return l.map(function(p){ return [p[0], p[1]]; })[Symbol.iterator](); }; this.keys = function(){ return l.map(function(p){ return p[0]; })[Symbol.iterator](); }; this.values = function(){ return l.map(function(p){ return p[1]; })[Symbol.iterator](); };
    this[Symbol.iterator] = this.entries; this.forEach = function(f, th){ l.forEach(function(p){ f.call(th, p[1], p[0], self); }); };
    if (form && form.nodeType === 1 && tg(form) === 'form') formControls(form).forEach(function(c){ var n = c.getAttribute('name'), t = tg(c), ty = (c.getAttribute('type') || 'text').toLowerCase(); if (!n || c.disabled || t === 'fieldset' || t === 'object') return; if (t === 'button' || (t === 'input' && /^(submit|button|reset|image|file)$/.test(ty))) return; if (t === 'input' && /^(checkbox|radio)$/.test(ty)) { if (c.checked) l.push([n, c.value]); return; } if (t === 'select') { if (c.hasAttribute('multiple')) c.selectedOptions.forEach(function(o){ l.push([n, optVal(o)]); }); else l.push([n, c.value]); return; } l.push([n, c.value]); });
  };
  Object.defineProperty(P, 'open', { configurable: true, get: function(){ var t = tg(this); if (t !== 'details' && t !== 'dialog') return undefined; return D.getAttr(this, 'open') !== null; }, set: function(v){ var t = tg(this); if (t !== 'details' && t !== 'dialog') return; if (v) D.setAttr(this, 'open', ''); else D.delAttr(this, 'open'); } });
  Object.defineProperty(P, 'returnValue', { configurable: true, value: '', writable: true });
  function dlg(name, fn){ var prev = P[name]; Object.defineProperty(P, name, { configurable: true, writable: true, value: function(){ if (tg(this) === 'dialog') return fn.apply(this, arguments); return prev ? prev.apply(this, arguments) : undefined; } }); }
  dlg('show', function(){ D.setAttr(this, 'open', ''); }); dlg('showModal', function(){ D.setAttr(this, 'open', ''); });
  dlg('close', function(rv){ if (D.getAttr(this, 'open') === null) return; D.delAttr(this, 'open'); if (rv !== undefined) this.returnValue = String(rv); try { this.dispatchEvent(new Event('close')); } catch(e){} });
    function cls(name, re){ var f = function(){ throw new TypeError('Illegal constructor'); }; Object.defineProperty(f, 'name', { value: name }); Object.defineProperty(f, Symbol.hasInstance, { value: function(o){ return !!o && typeof o === 'object' && Object.getPrototypeOf(o) === P && o.nodeType === 1 && re.test(String(o.localName || o.tagName || '').toLowerCase()); } }); g[name] = f; }
  [['HTMLDialogElement', /^dialog$/], ['HTMLDetailsElement', /^details$/], ['HTMLOptionElement', /^option$/], ['HTMLOptGroupElement', /^optgroup$/], ['HTMLTemplateElement', /^template$/], ['HTMLTableElement', /^table$/], ['HTMLLabelElement', /^label$/], ['HTMLUListElement', /^ul$/], ['HTMLOListElement', /^ol$/], ['HTMLLIElement', /^li$/], ['HTMLParagraphElement', /^p$/], ['HTMLHeadingElement', /^h[1-6]$/], ['HTMLMetaElement', /^meta$/], ['HTMLHtmlElement', /^html$/], ['HTMLHeadElement', /^head$/], ['HTMLSourceElement', /^source$/], ['HTMLSlotElement', /^slot$/], ['HTMLPictureElement', /^picture$/], ['HTMLTableRowElement', /^tr$/], ['HTMLTableCellElement', /^t[dh]$/], ['HTMLFieldSetElement', /^fieldset$/], ['HTMLProgressElement', /^progress$/], ['HTMLOutputElement', /^output$/],
   ['HTMLInputElement', /^input$/], ['HTMLDivElement', /^div$/], ['HTMLAnchorElement', /^a$/], ['HTMLImageElement', /^img$/], ['HTMLButtonElement', /^button$/], ['HTMLFormElement', /^form$/], ['HTMLTextAreaElement', /^textarea$/], ['HTMLSelectElement', /^select$/], ['HTMLCanvasElement', /^canvas$/], ['HTMLScriptElement', /^script$/], ['HTMLStyleElement', /^style$/], ['HTMLLinkElement', /^link$/], ['HTMLIFrameElement', /^iframe$/], ['HTMLVideoElement', /^video$/], ['HTMLAudioElement', /^audio$/], ['HTMLMediaElement', /^(video|audio)$/], ['HTMLBodyElement', /^body$/], ['HTMLSpanElement', /^span$/],
   ['SVGSVGElement', /^svg$/], ['SVGPathElement', /^path$/], ['SVGGraphicsElement', /^(svg|g|path|circle|rect|line|polygon|polyline|ellipse|text|use|image)$/]].forEach(function(p){ cls(p[0], p[1]); });
})();
// ---------- timers ----------
var timers = [], tid = 1, vnow = 0;
function addT(fn, ms, rep, args){ var id = tid++; if (typeof fn !== 'function'){ var s = String(fn); fn = function(){ (0, eval)(s); }; } timers.push({ id: id, fn: fn, at: vnow + Math.max(0, +ms || 0), rep: rep ? Math.max(4, +ms || 0) : 0, args: args }); return id; }
g.setTimeout = function(fn, ms){ return addT(fn, ms, false, Array.prototype.slice.call(arguments, 2)); }; g.setInterval = function(fn, ms){ return addT(fn, ms, true, Array.prototype.slice.call(arguments, 2)); };
g.clearTimeout = g.clearInterval = function(id){ timers = timers.filter(function(t){ return t.id !== id; }); };
g.requestAnimationFrame = function(fn){ return addT(function(){ fn(D.now()); }, 16, false, []); }; g.cancelAnimationFrame = g.clearTimeout;
g.queueMicrotask = function(f){ Promise.resolve().then(f); };
g.setImmediate = function(f){ return addT(f, 0, false, []); };
// virtual clock: timers fire in order without real sleeping; the host calls __tick regularly with its time budget
g.__tick = function(budget){ var ran = 0, limit = 500; vnow += budget > 0 ? Math.min(budget, 1000) : 0; while (limit-- > 0){ var best = -1; for (var i = 0; i < timers.length; i++) if (timers[i].at <= vnow && (best < 0 || timers[i].at < timers[best].at)) best = i; if (best < 0) break; var t = timers[best]; if (t.rep) t.at = vnow + t.rep; else timers.splice(best, 1); try { t.fn.apply(g, t.args); if (g.__ce_hook) g.__ce_hook(); } catch(e){ D.log('timer error: ' + e + (e && e.stack ? ' ' + e.stack : '')); } ran++; }
  var next = -1; for (var j = 0; j < timers.length; j++){ var d = Math.max(0, timers[j].at - vnow); if (next < 0 || d < next) next = d; } return next; };
g.__fire = function(n, type){ var ev = type === 'click' ? new MouseEvent(type, { bubbles: true, cancelable: true }) : new Event(type, { bubbles: true, cancelable: true }); n.dispatchEvent(ev); return ev.defaultPrevented; };
g.__setcs = function(n){ g.__cs = n; if (n === null && g.__ce_hook) g.__ce_hook(); };
g.__lifecycle = function(){ g.__ready = 'interactive'; try { document.dispatchEvent(new Event('readystatechange')); document.dispatchEvent(new Event('DOMContentLoaded', { bubbles: true })); } catch(e){ D.log('DOMContentLoaded error: ' + e); } g.__ready = 'complete'; try { document.dispatchEvent(new Event('readystatechange')); window.dispatchEvent(new Event('load')); } catch(e){ D.log('load error: ' + e); } };
// ---------- fetch / XHR (synchronous transport, promise API) ----------
function Headers(init){ var m = {}; this.get = function(k){ var v = m[String(k).toLowerCase()]; return v === undefined ? null : v; }; this.set = this.append = function(k, v){ m[String(k).toLowerCase()] = String(v); }; this.has = function(k){ return String(k).toLowerCase() in m; }; this.delete = function(k){ delete m[String(k).toLowerCase()]; }; this.forEach = function(f){ for (var k in m) f(m[k], k); }; this.entries = function(){ return Object.entries(m)[Symbol.iterator](); }; if (init){ if (init.forEach && !Array.isArray(init)) init.forEach(function(v, k){ m[String(k).toLowerCase()] = String(v); }); else if (Array.isArray(init)) init.forEach(function(p){ m[String(p[0]).toLowerCase()] = String(p[1]); }); else for (var k in init) m[k.toLowerCase()] = String(init[k]); } }
g.Headers = Headers;
function Response(body, init){ init = init || {}; this.status = init.status === undefined ? 200 : init.status; this.ok = this.status >= 200 && this.status < 300; this.statusText = init.statusText || ''; this.headers = new Headers(init.headers); this.url = init.url || ''; this.redirected = false; this.type = 'basic'; this._b = body == null ? '' : String(body); this.bodyUsed = false; }
Response.prototype.text = function(){ this.bodyUsed = true; return Promise.resolve(this._b); }; Response.prototype.json = function(){ var b = this._b; return new Promise(function(res, rej){ try { res(JSON.parse(b)); } catch(e){ rej(e); } }); };
Response.prototype.arrayBuffer = function(){ var s = this._b, a = new Uint8Array(s.length); for (var i = 0; i < s.length; i++) a[i] = s.charCodeAt(i) & 255; return Promise.resolve(a.buffer); }; Response.prototype.blob = function(){ return Promise.resolve({ size: this._b.length, type: this.headers.get('content-type') || '', text: function(){ return Promise.resolve(this._s); }, _s: this._b }); };
Response.prototype.clone = function(){ return new Response(this._b, { status: this.status, headers: this.headers, url: this.url }); }; Response.error = function(){ return new Response('', { status: 0 }); };
Response.prototype.formData = function(){ return Promise.resolve({}); };
g.Response = Response;
g.Request = function(u, o){ this.url = typeof u === 'string' ? u : u.url; this.method = 'GET'; Object.assign(this, (u && typeof u === 'object' && u.url) ? { method: u.method, headers: u.headers, body: u.body } : {}, o || {}); };
g.navigator.sendBeacon = function(u, d){ try { doFetch(u, { method: 'POST', body: d }); } catch(e){} return true; };
function bodyStr(b){ if (b == null) return null; if (typeof b === 'string') return b; if (b instanceof URLSearchParams) return b.toString(); if (b && b.buffer instanceof ArrayBuffer && b.byteLength !== undefined) { var u8 = new Uint8Array(b.buffer, b.byteOffset || 0, b.byteLength), s = ''; for (var i = 0; i < u8.length; i++) s += String.fromCharCode(u8[i]); return s; } if (b instanceof ArrayBuffer) { var u9 = new Uint8Array(b), s2 = ''; for (var j = 0; j < u9.length; j++) s2 += String.fromCharCode(u9[j]); return s2; } if (b && b._s !== undefined) return b._s; return String(b); }
var pend = {}; g.__netdone = function(id, st, ty, url, text){ var p = pend[id]; delete pend[id]; if (p) p({ status: st, type: ty, url: url, text: text }); };
function prep(u, o){
  o = o || {}; var req = (u && typeof u === 'object' && u.url) ? u : null, url = req ? req.url : u, abs = D.resolve(String(url)), meth = String(o.method || (req && req.method) || 'GET').toUpperCase();
  if (/^(data|blob):/.test(abs)) return { direct: new Response('', { status: 200, url: abs }) };
  var h = new Headers(o.headers || (req && req.headers) || undefined), ct = h.get('content-type'), x = '';
  h.forEach(function(v, k){ if (k !== 'content-type' && k !== 'content-length' && k !== 'host' && k !== 'cookie' && k !== 'user-agent' && k !== 'accept-encoding' && /^[a-z0-9-]+$/.test(k) && String(v).indexOf('\n') < 0) x += k + ': ' + v + '\r\n'; });
  var body = (meth === 'GET' || meth === 'HEAD') ? null : bodyStr(o.body !== undefined ? o.body : (req && req.body));
  if (body !== null && !ct) ct = (o.body instanceof URLSearchParams) ? 'application/x-www-form-urlencoded' : 'text/plain;charset=UTF-8';
  return { m: meth, abs: abs, body: body, ct: ct, x: x };
}
function netp(p){ return new Promise(function(res){ var id = D.afetch(p.m, p.abs, p.body, p.ct, p.x); if (id < 0) res((p.m === 'GET' && !p.x) ? D.get(p.abs) : D.netreq(p.m, p.abs, p.body, p.ct, p.x)); else pend[id] = res; }); }
function toResp(r){ if (!r || !r.status) return null; return new Response(r.text, { status: r.status, url: r.url, headers: { 'content-type': r.type } }); }
function doFetch(u, o){ var p = prep(u, o); if (p.direct) return Promise.resolve(p.direct); return netp(p).then(toResp); }
g.__netp = netp; g.__prep = prep;
g.fetch = function(u, o){ return doFetch(u, o).then(function(r){ if (!r) throw new TypeError('Failed to fetch'); return r; }); };
function XHR(){ this.readyState = 0; this.status = 0; this.responseText = ''; this.response = ''; this._h = {}; }
XHR.prototype = Object.create(EventTarget.prototype);
XHR.prototype.open = function(m, u){ this._m = m; this._u = u; this.readyState = 1; }; XHR.prototype.setRequestHeader = function(k, v){ this._h[k] = v; }; XHR.prototype.getResponseHeader = function(k){ return this.headers ? this.headers.get(k) : null; }; XHR.prototype.getAllResponseHeaders = function(){ return ''; }; XHR.prototype.abort = function(){}; XHR.prototype.overrideMimeType = function(){};
XHR.prototype.send = function(body){ var self = this; setTimeout(function(){ doFetch(self._u, { method: self._m, headers: self._h, body: body }).then(function(r){ self.readyState = 4; if (!r){ self.status = 0; if (self.onerror) self.onerror(new Event('error')); self.dispatchEvent(new Event('error')); } else { self.status = r.status; self.statusText = r.statusText; self.headers = r.headers; self.responseText = r._b; self.response = self.responseType === 'json' ? (function(){ try { return JSON.parse(r._b); } catch(e){ return null; } })() : r._b; self.responseURL = r.url; if (self.onreadystatechange) self.onreadystatechange(new Event('readystatechange')); if (self.onload) self.onload(new Event('load')); self.dispatchEvent(new Event('load')); self.dispatchEvent(new Event('loadend')); } }); }, 0); };
g.XMLHttpRequest = XHR;
g.WebSocket = function(){ var s = this; s.readyState = 3; setTimeout(function(){ if (s.onerror) s.onerror(new Event('error')); if (s.onclose) s.onclose(new Event('close')); }, 0); s.send = s.close = function(){}; s.addEventListener = function(){}; }; g.WebSocket.OPEN = 1; g.WebSocket.CONNECTING = 0; g.WebSocket.CLOSED = 3;
g.EventSource = g.WebSocket; g.Worker = function(){ throw new Error('Workers are not supported'); }; g.BroadcastChannel = function(){ this.postMessage = this.close = function(){}; this.addEventListener = function(){}; };
g.postMessage = function(m){ setTimeout(function(){ var e = new MessageEvent('message', { data: m }); window.dispatchEvent(e); }, 0); };
g.MessageChannel = function(){ var a = { onmessage: null, postMessage: function(m){ setTimeout(function(){ if (b.onmessage) b.onmessage({ data: m }); }, 0); } }, b = { onmessage: null, postMessage: function(m){ setTimeout(function(){ if (a.onmessage) a.onmessage({ data: m }); }, 0); } }; this.port1 = a; this.port2 = b; };
// ---------- misc web APIs ----------
g.AbortController = function(){ var s = { aborted: false, reason: undefined, addEventListener: function(){}, removeEventListener: function(){}, throwIfAborted: function(){} }; this.signal = s; this.abort = function(r){ s.aborted = true; s.reason = r; if (s.onabort) s.onabort(); }; }; g.AbortSignal = { timeout: function(){ return { aborted: false, addEventListener: function(){} }; }, abort: function(){ return { aborted: true }; } };
g.TextEncoder = function(){ this.encoding = 'utf-8'; this.encode = function(s){ s = unescape(encodeURIComponent(String(s))); var a = new Uint8Array(s.length); for (var i = 0; i < s.length; i++) a[i] = s.charCodeAt(i); return a; }; };
g.TextDecoder = function(){ this.encoding = 'utf-8'; this.decode = function(b){ if (!b) return ''; var a = new Uint8Array(b.buffer || b), s = ''; for (var i = 0; i < a.length; i++) s += String.fromCharCode(a[i]); try { return decodeURIComponent(escape(s)); } catch(e){ return s; } }; };
var B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
g.btoa = function(s){ s = String(s); var o = '', i = 0; while (i < s.length){ var a = s.charCodeAt(i++), b = s.charCodeAt(i++), c = s.charCodeAt(i++); o += B64[a >> 2] + B64[((a & 3) << 4) | (b >> 4 || 0)] + (isNaN(b) ? '=' : B64[((b & 15) << 2) | (c >> 6 || 0)]) + (isNaN(c) ? '=' : B64[c & 63]); } return o; };
g.atob = function(s){ s = String(s).replace(/[^A-Za-z0-9+\/]/g, ''); var o = '', b = 0, n = 0; for (var i = 0; i < s.length; i++){ b = (b << 6) | B64.indexOf(s[i]); n += 6; if (n >= 8){ n -= 8; o += String.fromCharCode((b >> n) & 255); } } return o; };
function USP(q){ var l = []; this._l = l; q = String(q || '').replace(/^\?/, ''); if (q) q.split('&').forEach(function(p){ var i = p.indexOf('='); l.push([decodeURIComponent((i < 0 ? p : p.slice(0, i)).replace(/\+/g, ' ')), i < 0 ? '' : decodeURIComponent(p.slice(i + 1).replace(/\+/g, ' '))]); }); }
USP.prototype.get = function(k){ for (var i = 0; i < this._l.length; i++) if (this._l[i][0] === k) return this._l[i][1]; return null; }; USP.prototype.getAll = function(k){ return this._l.filter(function(p){ return p[0] === k; }).map(function(p){ return p[1]; }); }; USP.prototype.has = function(k){ return this.get(k) !== null; };
USP.prototype.set = function(k, v){ this.delete(k); this._l.push([k, String(v)]); }; USP.prototype.append = function(k, v){ this._l.push([k, String(v)]); }; USP.prototype.delete = function(k){ this._l = this._l.filter(function(p){ return p[0] !== k; }); }; USP.prototype.forEach = function(f){ this._l.forEach(function(p){ f(p[1], p[0]); }); }; USP.prototype.entries = function(){ return this._l[Symbol.iterator](); }; USP.prototype.keys = function(){ return this._l.map(function(p){ return p[0]; })[Symbol.iterator](); }; USP.prototype.values = function(){ return this._l.map(function(p){ return p[1]; })[Symbol.iterator](); }; USP.prototype[Symbol.iterator] = USP.prototype.entries;
USP.prototype.toString = function(){ return this._l.map(function(p){ return encodeURIComponent(p[0]) + '=' + encodeURIComponent(p[1]); }).join('&'); }; g.URLSearchParams = USP;
function URL_(u, b){ var s = b ? D.resolve(String(u), String(b)) : String(u); var m = /^([a-z][a-z0-9+.-]*:)\/\/(?:[^@\/]*@)?([^\/?#:]*)(?::(\d+))?([^?#]*)(\?[^#]*)?(#.*)?/i.exec(s); if (!m) throw new TypeError('Invalid URL: ' + u); this.protocol = m[1].toLowerCase(); this.hostname = m[2].toLowerCase(); this.port = m[3] || ''; this.host = this.hostname + (this.port ? ':' + this.port : ''); this.pathname = m[4] || '/'; this.search = m[5] === '?' ? '' : (m[5] || ''); this.hash = m[6] === '#' ? '' : (m[6] || ''); this.origin = this.protocol + '//' + this.host; this.username = ''; this.password = ''; var self = this; this.searchParams = new USP(this.search); Object.defineProperty(this, 'href', { get: function(){ var q = self.searchParams.toString(); return self.origin + self.pathname + (q ? '?' + q : '') + self.hash; }, enumerable: true }); }
URL_.prototype.toString = URL_.prototype.toJSON = function(){ return this.href; }; URL_.createObjectURL = function(){ return 'blob:meridien/' + Math.random().toString(36).slice(2); }; URL_.revokeObjectURL = function(){}; URL_.canParse = function(u){ try { new URL_(u); return true; } catch(e){ return false; } }; g.URL = URL_;
g.Blob = function(parts, o){ this._s = (parts || []).map(String).join(''); this.size = this._s.length; this.type = (o && o.type) || ''; this.text = function(){ return Promise.resolve(this._s); }; this.slice = function(){ return this; }; }; g.File = g.Blob; g.FileReader = function(){ this.readAsText = this.readAsDataURL = this.readAsArrayBuffer = function(){}; };
g.DOMParser = function(){ this.parseFromString = function(s){ var d = document.createElement('div'); d.innerHTML = s; return { body: d, documentElement: d, querySelector: function(q){ return d.querySelector(q); }, querySelectorAll: function(q){ return d.querySelectorAll(q); } }; }; }; g.XMLSerializer = function(){ this.serializeToString = function(n){ return n.outerHTML; }; };
g.DOMException = function(m, n){ this.message = m; this.name = n || 'Error'; }; g.DOMRect = function(x, y, w, h){ this.x = x; this.y = y; this.width = w; this.height = h; };
g.Image = function(w, h){ var i = document.createElement('img'); if (w) i.setAttribute('width', w); if (h) i.setAttribute('height', h); return i; };
g.Audio = function(){ var a = document.createElement('audio'); return a; }; g.Option = function(t, v){ var o = document.createElement('option'); o.textContent = t; if (v !== undefined) o.value = v; return o; };
g.structuredClone = function(o){ return o === undefined ? o : JSON.parse(JSON.stringify(o)); };
g.reportError = function(e){ D.log('error: ' + e); }; g.trustedTypes = undefined; g.visualViewport = { width: 1280, height: 720, scale: 1, offsetTop: 0, offsetLeft: 0, addEventListener: function(){} };
g.addEventListener = function(t, f, o){ return EventTarget.prototype.addEventListener.call(g, t, f, o); }; g.removeEventListener = function(t, f, o){ return EventTarget.prototype.removeEventListener.call(g, t, f, o); }; g.dispatchEvent = function(ev){ return EventTarget.prototype.dispatchEvent.call(g, ev); };
g.onerror = null; g.ontouchstart = null;
g.chrome = undefined; g.process = undefined; g.global = undefined;
// ---------- extras for modern sites (v17): missing globals, DOM bits, Intl, streams, custom elements ----------
(function(){
  function def(o, k, v){ try { if (!(k in o)) Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false }); } catch(e){} }
  function getter(o, k, f){ try { if (!(k in o)) Object.defineProperty(o, k, { get: f, configurable: true, enumerable: false }); } catch(e){} }
  var noop = function(){}, pNone = function(){ return Promise.resolve(); };
  // --- window scalars / handlers
  ['screenX','screenY','length'].forEach(function(k){ def(g, k, 0); }); def(g, 'closed', false); def(g, 'status', ''); def(g, 'name', ''); def(g, 'opener', null); def(g, 'frameElement', null);
  def(g, 'isSecureContext', true); getter(g, 'origin', function(){ return location.origin; }); def(g, 'external', {}); def(g, 'clientInformation', g.navigator);
  ['onload','onresize','onscroll','onbeforeunload','onpagehide','onpageshow','onunload','onhashchange','onpopstate','onmessage','onstorage','ononline','onoffline','onfocus','onblur','onkeydown','onclick','onunhandledrejection','onrejectionhandled','onvisibilitychange'].forEach(function(k){ if (!(k in g)) g[k] = null; });
  ['moveTo','moveBy','resizeTo','resizeBy','captureEvents','releaseEvents','find'].forEach(function(k){ def(g, k, noop); });
  // --- navigator
  var nv = g.navigator; if (nv) { def(nv, 'appVersion', '5.0 (X11)'); def(nv, 'oscpu', 'Linux x86_64'); def(nv, 'productSub', '20100101'); def(nv, 'appName', 'Netscape'); def(nv, 'product', 'Gecko'); def(nv, 'pdfViewerEnabled', false); def(nv, 'vibrate', function(){ return false; }); def(nv, 'share', function(){ return Promise.reject(new Error('NotAllowedError')); }); def(nv, 'canShare', function(){ return false; });
    def(nv, 'getBattery', function(){ return Promise.reject(new Error('NotSupportedError')); }); def(nv, 'getGamepads', function(){ return []; }); def(nv, 'requestMediaKeySystemAccess', function(){ return Promise.reject(new Error('NotSupportedError')); });
    def(nv, 'storage', { estimate: function(){ return Promise.resolve({ quota: 1073741824, usage: 0 }); }, persist: function(){ return Promise.resolve(false); }, persisted: function(){ return Promise.resolve(false); } });
    def(nv, 'locks', { request: function(n, o, cb){ cb = cb || o; return Promise.resolve(cb({ name: n, mode: 'exclusive' })); }, query: function(){ return Promise.resolve({ held: [], pending: [] }); } });
    def(nv, 'mediaSession', { metadata: null, playbackState: 'none', setActionHandler: noop, setPositionState: noop }); def(nv, 'credentials', { get: function(){ return Promise.resolve(null); }, store: pNone, create: function(){ return Promise.resolve(null); }, preventSilentAccess: pNone });
    def(nv, 'wakeLock', { request: function(){ return Promise.reject(new Error('NotAllowedError')); } }); }
  // --- constructors used for instanceof / feature checks
  function stubClass(name, proto){ if (typeof g[name] === 'undefined') { var f = function(){}; Object.defineProperty(f, 'name', { value: name }); if (proto) f.prototype = proto; g[name] = f; return f; } return g[name]; }
  ['NodeList','HTMLCollection','DOMTokenList','CSSStyleDeclaration','Storage','Selection','Touch','SharedWorker','ServiceWorker','CompressionStream','DecompressionStream','Notification','SpeechSynthesisUtterance'].forEach(function(n){ stubClass(n); });
  try { Object.defineProperty(g.NodeList, Symbol.hasInstance, { value: function(o){ return !!o && typeof o.length === 'number' && typeof o.item === 'function' || Array.isArray(o); } }); Object.defineProperty(g.HTMLCollection, Symbol.hasInstance, { value: function(o){ return Array.isArray(o); } }); } catch(e){}
  g.Notification.permission = 'denied'; g.Notification.requestPermission = function(){ return Promise.resolve('denied'); }; g.Notification.maxActions = 2;
  g.speechSynthesis = g.speechSynthesis || { speaking: false, pending: false, paused: false, getVoices: function(){ return []; }, speak: noop, cancel: noop, pause: noop, resume: noop, addEventListener: noop, removeEventListener: noop };
  if (typeof g.Range === 'undefined') { var R = function Range(){}; R.prototype = Object.getPrototypeOf(document.createRange()); g.Range = R; }
  if (typeof g.PromiseRejectionEvent === 'undefined') { g.PromiseRejectionEvent = function PromiseRejectionEvent(type, init){ Event.call(this, type, init); init = init || {}; this.promise = init.promise; this.reason = init.reason; }; g.PromiseRejectionEvent.prototype = Object.create(Event.prototype); }
  // --- document / element additions
  var DP = Object.getPrototypeOf(document) || document;
  function dd(k, v){ if (!(k in document)) { try { Object.defineProperty(document, k, { value: v, writable: true, configurable: true }); } catch(e){} } }
  dd('contains', function(n){ var x = n; while (x){ if (x === document || x === document.documentElement) return true; x = x.parentNode; } return false; });
  dd('compareDocumentPosition', function(n){ return this.contains(n) ? 20 : 1; });
  dd('implementation', { createHTMLDocument: function(t){ return mkdetached(t); }, hasFeature: function(){ return true; }, createDocument: function(){ return mkdetached(''); } });
  function mkdetached(t){
    var root = D.create('html'), head = D.create('head'), body = D.create('body'), dc = Object.create(document), ttl = D.create('title');
    root.appendChild(head); root.appendChild(body); if (t) { ttl.textContent = String(t); head.appendChild(ttl); }
    function def(k, v){ try { Object.defineProperty(dc, k, { value: v, configurable: true, writable: true }); } catch(e){} }
    def('documentElement', root); def('head', head); def('body', body);
    def('querySelector', function(q){ return root.querySelector(q); }); def('querySelectorAll', function(q){ return root.querySelectorAll(q); });
    def('getElementById', function(id){ return root.querySelector('#' + String(id).replace(/([^\w-])/g, '\\$1')); });
    def('getElementsByTagName', function(n){ return root.getElementsByTagName(n); }); def('getElementsByClassName', function(n){ return root.getElementsByClassName(n); });
    def('title', t ? String(t) : ''); def('defaultView', null); def('URL', 'about:blank'); def('cookie', ''); def('readyState', 'complete');
    def('createDocumentFragment', function(){ return document.createDocumentFragment(); });
    return dc;
  }
  dd('doctype', { name: 'html', publicId: '', systemId: '', nodeType: 10 }); dd('timeline', { currentTime: 0 }); dd('adoptedStyleSheets', []); dd('designMode', 'off'); dd('dir', ''); dd('lastModified', new Date().toString());
  try { if (!('location' in document)) Object.defineProperty(document, 'location', { get: function(){ return g.location; }, set: function(v){ g.location.href = v; }, configurable: true }); } catch(e){}
  try { if (!('scrollingElement' in document)) Object.defineProperty(document, 'scrollingElement', { get: function(){ return document.documentElement; }, configurable: true }); } catch(e){}
  try { if (!('all' in document)) Object.defineProperty(document, 'all', { get: function(){ return document.getElementsByTagName('*'); }, configurable: true }); } catch(e){}
  var EP = P;
  function pd(k, v){ if (!(k in EP)) { try { Object.defineProperty(EP, k, { value: v, writable: true, configurable: true }); } catch(e){} } }
  function pg(k, f){ if (!(k in EP)) { try { Object.defineProperty(EP, k, { get: f, configurable: true }); } catch(e){} } }
  pd('insertAdjacentText', function(pos, txt){ return this.insertAdjacentHTML(pos, String(txt).replace(/&/g, '&amp;').replace(/</g, '&lt;')); });
  pd('getRootNode', function(){ var n = this; while (n.parentNode) n = n.parentNode; return n; });
  pd('checkVisibility', function(){ return true; }); pd('requestFullscreen', function(){ return Promise.reject(new Error('NotAllowedError')); });
  pd('setAttributeNS', function(ns, n, v){ return this.setAttribute(n, v); }); pd('getAttributeNS', function(ns, n){ return this.getAttribute(n); }); pd('removeAttributeNS', function(ns, n){ return this.removeAttribute(n); }); pd('hasAttributeNS', function(ns, n){ return this.hasAttribute(n); }); pd('lookupNamespaceURI', function(){ return null; });
  pg('namespaceURI', function(){ return 'http://www.w3.org/1999/xhtml'; }); pg('prefix', function(){ return null; }); pg('assignedSlot', function(){ return null; }); pg('shadowRoot', function(){ return this.__shadow || null; });
  ['lang','dir','slot'].forEach(function(k){ if (!(k in EP)) { try { Object.defineProperty(EP, k, { get: function(){ return this.getAttribute(k) || ''; }, set: function(v){ this.setAttribute(k, v); }, configurable: true }); } catch(e){} } });
  try { if (!('contentEditable' in EP)) Object.defineProperty(EP, 'contentEditable', { get: function(){ return this.getAttribute('contenteditable') || 'inherit'; }, set: function(v){ this.setAttribute('contenteditable', v); }, configurable: true }); } catch(e){}
  // --- Intl (QuickJS has none): enough for the formatting calls pages make
  if (typeof g.Intl === 'undefined') {
    var loc = function(l){ return Array.isArray(l) ? (l[0] || 'en-US') : (l || 'en-US'); };
    function NumberFormat(l, o){ this.o = o || {}; this.l = loc(l); }
    NumberFormat.prototype.format = function(n){ var o = this.o, v = Number(n); if (isNaN(v)) return 'NaN'; var d = o.maximumFractionDigits != null ? o.maximumFractionDigits : (o.style === 'currency' ? 2 : 3); var mn = o.minimumFractionDigits != null ? o.minimumFractionDigits : (o.style === 'currency' ? 2 : 0); if (o.style === 'percent') { v *= 100; d = o.maximumFractionDigits != null ? d : 0; }
      var s = Math.abs(v).toFixed(Math.max(d, mn)); if (s.indexOf('.') >= 0) { var tr = s.replace(/0+$/, ''); var frac = tr.split('.')[1] || ''; while (frac.length < mn) frac += '0'; s = tr.split('.')[0] + (frac ? '.' + frac : ''); }
      if (o.useGrouping !== false) { var pp = s.split('.'); pp[0] = pp[0].replace(/\B(?=(\d{3})+(?!\d))/g, ','); s = pp.join('.'); }
      if (o.notation === 'compact') { var a = Math.abs(v), u = ''; if (a >= 1e9) { s = (a / 1e9).toFixed(a >= 1e10 ? 0 : 1).replace(/\.0$/, ''); u = 'B'; } else if (a >= 1e6) { s = (a / 1e6).toFixed(a >= 1e7 ? 0 : 1).replace(/\.0$/, ''); u = 'M'; } else if (a >= 1e3) { s = (a / 1e3).toFixed(a >= 1e4 ? 0 : 1).replace(/\.0$/, ''); u = 'K'; } s += u; }
      if (o.style === 'currency') s = ({ USD: '$', EUR: '€', GBP: '£', JPY: '¥', TRY: '₺' }[o.currency] || (o.currency + ' ')) + s; if (o.style === 'percent') s += '%'; if (o.unit) s += ' ' + o.unit; return (v < 0 ? '-' : '') + s; };
    NumberFormat.prototype.formatToParts = function(n){ return [{ type: 'literal', value: this.format(n) }]; }; NumberFormat.prototype.resolvedOptions = function(){ return { locale: this.l, numberingSystem: 'latn' }; };
    var MON = ['January','February','March','April','May','June','July','August','September','October','November','December'], DAY = ['Sunday','Monday','Tuesday','Wednesday','Thursday','Friday','Saturday'];
    function DateTimeFormat(l, o){ this.o = o || {}; this.l = loc(l); }
    DateTimeFormat.prototype.format = function(dt){ var d = dt === undefined ? new Date() : new Date(dt), o = this.o, p2 = function(x){ return (x < 10 ? '0' : '') + x; }; var out = [];
      var hasDate = o.year || o.month || o.day || o.weekday || o.dateStyle, hasTime = o.hour || o.minute || o.second || o.timeStyle; if (!hasDate && !hasTime) { hasDate = true; o = { year: 'numeric', month: 'numeric', day: 'numeric' }; }
      if (hasDate) { if (o.dateStyle === 'full') out.push(DAY[d.getDay()] + ', ' + MON[d.getMonth()] + ' ' + d.getDate() + ', ' + d.getFullYear()); else if (o.dateStyle === 'long') out.push(MON[d.getMonth()] + ' ' + d.getDate() + ', ' + d.getFullYear()); else if (o.dateStyle === 'medium') out.push(MON[d.getMonth()].slice(0, 3) + ' ' + d.getDate() + ', ' + d.getFullYear());
        else if (o.month === 'long' || o.month === 'short') { var mn = o.month === 'long' ? MON[d.getMonth()] : MON[d.getMonth()].slice(0, 3); out.push((o.weekday ? DAY[d.getDay()].slice(0, o.weekday === 'long' ? 20 : 3) + ', ' : '') + mn + (o.day ? ' ' + d.getDate() : '') + (o.year ? ', ' + d.getFullYear() : '')); } else out.push((d.getMonth() + 1) + '/' + d.getDate() + '/' + d.getFullYear()); }
      if (hasTime) { var h = d.getHours(), h12 = o.hour12 !== false && o.hourCycle !== 'h23'; var hh = h12 ? (h % 12 || 12) : p2(h); out.push(hh + ':' + p2(d.getMinutes()) + (o.second || o.timeStyle === 'medium' ? ':' + p2(d.getSeconds()) : '') + (h12 ? (h < 12 ? ' AM' : ' PM') : '')); } return out.join(', '); };
    DateTimeFormat.prototype.formatToParts = function(d){ return [{ type: 'literal', value: this.format(d) }]; }; DateTimeFormat.prototype.formatRange = function(a, b){ return this.format(a) + ' – ' + this.format(b); };
    DateTimeFormat.prototype.resolvedOptions = function(){ return { locale: this.l, calendar: 'gregory', numberingSystem: 'latn', timeZone: 'UTC' }; };
    function Collator(l, o){ this.o = o || {}; } Collator.prototype.compare = function(a, b){ a = String(a); b = String(b); if (this.o.sensitivity === 'base' || this.o.sensitivity === 'accent') { a = a.toLowerCase(); b = b.toLowerCase(); } if (this.o.numeric) { var na = parseFloat(a), nb = parseFloat(b); if (!isNaN(na) && !isNaN(nb) && na !== nb) return na < nb ? -1 : 1; } return a.localeCompare(b); }; Collator.prototype.resolvedOptions = function(){ return { locale: 'en-US' }; };
    function PluralRules(l, o){ this.o = o || {}; } PluralRules.prototype.select = function(n){ if (this.o.type === 'ordinal') { var a = n % 10, b = n % 100; return a === 1 && b !== 11 ? 'one' : a === 2 && b !== 12 ? 'two' : a === 3 && b !== 13 ? 'few' : 'other'; } return n === 1 ? 'one' : 'other'; };
    function RelativeTimeFormat(l, o){ this.o = o || {}; } RelativeTimeFormat.prototype.format = function(v, u){ u = String(u).replace(/s$/, ''); var a = Math.abs(v); if (this.o.numeric === 'auto') { if (v === 0 && u === 'day') return 'today'; if (v === 1 && u === 'day') return 'tomorrow'; if (v === -1 && u === 'day') return 'yesterday'; } var s = a + ' ' + u + (a === 1 ? '' : 's'); return v < 0 ? s + ' ago' : 'in ' + s; };
    function ListFormat(l, o){ this.o = o || {}; } ListFormat.prototype.format = function(a){ a = Array.from(a); var w = this.o.type === 'disjunction' ? 'or' : 'and'; if (a.length < 3) return a.join(' ' + w + ' '); return a.slice(0, -1).join(', ') + ', ' + w + ' ' + a[a.length - 1]; };
    function Segmenter(l, o){ this.o = o || {}; } Segmenter.prototype.segment = function(s){ s = String(s); var g2 = this.o.granularity || 'grapheme', parts = g2 === 'word' ? s.split(/(\s+)/).filter(Boolean) : Array.from(s), i = 0; return parts.map(function(p){ var r = { segment: p, index: i, input: s, isWordLike: g2 === 'word' ? /\S/.test(p) : undefined }; i += p.length; return r; }); };
    function DisplayNames(l, o){ } DisplayNames.prototype.of = function(c){ return c; };
    function Locale(t){ this.baseName = String(t); this.language = String(t).split('-')[0]; } Locale.prototype.toString = function(){ return this.baseName; };
    [NumberFormat, DateTimeFormat, Collator, PluralRules, RelativeTimeFormat, ListFormat, Segmenter, DisplayNames].forEach(function(C){ C.supportedLocalesOf = function(l){ return Array.isArray(l) ? l : [l]; }; });
    g.Intl = { NumberFormat: NumberFormat, DateTimeFormat: DateTimeFormat, Collator: Collator, PluralRules: PluralRules, RelativeTimeFormat: RelativeTimeFormat, ListFormat: ListFormat, Segmenter: Segmenter, DisplayNames: DisplayNames, Locale: Locale, getCanonicalLocales: function(l){ return Array.isArray(l) ? l : [l]; }, supportedValuesOf: function(){ return []; } };
  }
  // --- streams (fetch bodies, TextDecoderStream users)
  if (typeof g.ReadableStream === 'undefined') {
    var RS = function ReadableStream(src){ var self = this, q = [], closed = false, err = null, waiters = []; this.locked = false;
      var ctl = { enqueue: function(c){ if (waiters.length) waiters.shift().resolve({ value: c, done: false }); else q.push(c); }, close: function(){ closed = true; while (waiters.length) waiters.shift().resolve({ value: undefined, done: true }); }, error: function(e){ err = e; while (waiters.length) waiters.shift().reject(e); }, desiredSize: 1 };
      this.__pull = function(){ if (q.length) return Promise.resolve({ value: q.shift(), done: false }); if (err) return Promise.reject(err); if (closed) return Promise.resolve({ value: undefined, done: true }); return new Promise(function(res, rej){ waiters.push({ resolve: res, reject: rej }); if (src && src.pull) { try { src.pull(ctl); } catch(e){ rej(e); } } }); };
      this.__cancel = function(r){ closed = true; if (src && src.cancel) src.cancel(r); };
      if (src && src.start) { try { src.start(ctl); } catch(e){ err = e; } } };
    RS.prototype.getReader = function(){ var s = this; s.locked = true; return { read: function(){ return s.__pull(); }, cancel: function(r){ s.__cancel(r); return Promise.resolve(); }, releaseLock: function(){ s.locked = false; }, closed: new Promise(noop) }; };
    RS.prototype.cancel = function(r){ this.__cancel(r); return Promise.resolve(); };
    RS.prototype.tee = function(){ return [this, this]; }; RS.prototype.pipeTo = function(w){ var wr = w.getWriter(), rd = this.getReader(); function step(){ return rd.read().then(function(r){ if (r.done) return wr.close(); return wr.write(r.value).then(step); }); } return step(); };
    RS.prototype.pipeThrough = function(t){ this.pipeTo(t.writable); return t.readable; };
    RS.prototype[Symbol.asyncIterator] = function(){ var rd = this.getReader(); return { next: function(){ return rd.read(); }, return: function(){ return Promise.resolve({ done: true }); } }; };
    g.ReadableStream = RS;
    g.WritableStream = function WritableStream(sink){ var self = this; this.locked = false; this.getWriter = function(){ return { write: function(c){ try { if (sink && sink.write) sink.write(c); } catch(e){} return Promise.resolve(); }, close: function(){ try { if (sink && sink.close) sink.close(); } catch(e){} return Promise.resolve(); }, abort: pNone, releaseLock: noop, ready: Promise.resolve(), closed: new Promise(noop) }; }; };
    g.TransformStream = function TransformStream(t){ var ctl; var readable = new RS({ start: function(c){ ctl = c; } }); var tc = { enqueue: function(c){ ctl.enqueue(c); }, terminate: function(){ ctl.close(); }, error: function(e){ ctl.error(e); } }; this.readable = readable; this.writable = new g.WritableStream({ write: function(c){ if (t && t.transform) t.transform(c, tc); else tc.enqueue(c); }, close: function(){ if (t && t.flush) t.flush(tc); ctl.close(); } }); };
  }
})();

  // --- <template>.content, CSS.supports, number formatting
  try { Object.defineProperty(P, 'content', { get: function(){ if (D.tag(this) !== 'template') return undefined; var h = this.innerHTML; if (this.__ch !== h || !this.__c) { var f = document.createDocumentFragment(), tmp = document.createElement('div'); tmp.innerHTML = h; while (tmp.firstChild) f.appendChild(tmp.firstChild); this.__c = f; this.__ch = h; } return this.__c; }, configurable: true }); } catch(e){}
  try { g.CSS = g.CSS || {}; g.CSS.supports = function(a, b){ var s = (b === undefined ? String(a) : a + ':' + b).replace(/\s+/g, ' ').toLowerCase(); return /display: ?(flex|grid|block|inline|none|inline-block|table)|position: ?(sticky|fixed|absolute|relative)|var\(|gap|flex|grid-template|calc\(|min\(|max\(|clamp\(|object-fit|opacity|transform|transition/.test(s) && !/backdrop|subgrid|container|:has\(|@layer|color-mix|oklch|anchor/.test(s); }; g.CSS.escape = g.CSS.escape || function(v){ return String(v).replace(/[^a-zA-Z0-9_\u00A0-\uFFFF-]/g, function(c){ return '\\' + c; }); }; } catch(e){}
  try { var nfmt = Number.prototype.toLocaleString; Number.prototype.toLocaleString = function(l, o){ try { return new g.Intl.NumberFormat(l, o).format(this); } catch(e){ return nfmt.call(this); } }; } catch(e){}

  // --- shadow DOM, flattened: the shadow tree is drawn inside its host, <slot>s receive the host's light children
  (function(){
    function sheetText(a){ var t = ''; for (var i = 0; i < a.length; i++) if (a[i] && typeof a[i].cssText === 'string') t += a[i].cssText + '\n'; return t; }
    g.CSSStyleSheet = function CSSStyleSheet(){ this.cssText = ''; this.cssRules = []; };
    g.CSSStyleSheet.prototype.replaceSync = function(t){ this.cssText = String(t); }; g.CSSStyleSheet.prototype.replace = function(t){ this.cssText = String(t); return Promise.resolve(this); };
    g.CSSStyleSheet.prototype.insertRule = function(r){ this.cssText += r + '\n'; return 0; }; g.CSSStyleSheet.prototype.deleteRule = function(){};
    function adopt(root, host, list){ var old = root.__adoptedStyle; if (old && old.parentNode) old.parentNode.removeChild(old); var css = sheetText(list || []); if (!css) { root.__adoptedStyle = null; return; } var st = document.createElement('style'); st.textContent = css; (host || document.head || document.documentElement).appendChild(st); root.__adoptedStyle = st; }
    try { var al = []; Object.defineProperty(document, 'adoptedStyleSheets', { get: function(){ return al; }, set: function(v){ al = Array.from(v); adopt(document, document.head, al); }, configurable: true }); } catch(e){}
    function distribute(host, light){
      var slots = host.querySelectorAll('slot'), used = [];
      for (var i = 0; i < slots.length; i++) { var sl = slots[i], name = sl.getAttribute('name') || '', mine = [];
        for (var j = 0; j < light.length; j++) { var n = light[j]; if (used.indexOf(n) >= 0) continue; var nm = n.nodeType === 1 ? (n.getAttribute('slot') || '') : ''; if (n.nodeType === 1 ? nm === name : (n.nodeType === 3 && name === '')) { mine.push(n); used.push(n); } }
        if (mine.length) { while (sl.firstChild) sl.removeChild(sl.firstChild); mine.forEach(function(n){ sl.appendChild(n); }); } }
    }
    P.attachShadow = function(init){
      var host = this; if (host.__sr) return host.__sr;
      var sr = { host: host, mode: (init && init.mode) || 'open', nodeType: 11, nodeName: '#document-fragment', delegatesFocus: false, __adoptedStyle: null };
      function del(n){ sr[n] = function(){ return host[n].apply(host, arguments); }; }
      ['appendChild','removeChild','insertBefore','replaceChild','querySelector','querySelectorAll','getElementsByTagName','getElementsByClassName','contains','addEventListener','removeEventListener','dispatchEvent','append','prepend','replaceChildren','cloneNode','hasChildNodes'].forEach(function(n){ if (typeof host[n] === 'function') del(n); });
      sr.getElementById = function(id){ return host.querySelector('#' + String(id).replace(/[^\w-]/g, '\\$&')); };
      ['children','childNodes','firstChild','lastChild','firstElementChild','lastElementChild','textContent','ownerDocument','isConnected'].forEach(function(k){ Object.defineProperty(sr, k, { get: function(){ return host[k]; }, set: k === 'textContent' ? function(v){ host.textContent = v; } : undefined, configurable: true }); });
      Object.defineProperty(sr, 'innerHTML', { get: function(){ return host.innerHTML; }, set: function(h){ var light = []; var k = host.firstChild; while (k) { var nx = k.nextSibling; if (!(k.nodeType === 1 && k.__shadowOwned)) light.push(k); k = nx; } light.forEach(function(n){ host.removeChild(n); }); host.innerHTML = h; var kids = host.children; for (var i = 0; i < kids.length; i++) kids[i].__shadowOwned = true; distribute(host, light); }, configurable: true });
      var al = []; Object.defineProperty(sr, 'adoptedStyleSheets', { get: function(){ return al; }, set: function(v){ al = Array.from(v); adopt(sr, host, al); }, configurable: true });
      sr.styleSheets = []; sr.activeElement = null; sr.getRootNode = function(){ return sr; }; sr.getSelection = function(){ return g.getSelection(); }; sr.elementFromPoint = function(){ return null; };
      host.__sr = sr; if (sr.mode === 'open') host.__shadow = sr; return sr;
    };
  })();

  // --- scripts inserted by scripts (webpack chunks, loaders, analytics): fetched/run when they enter the document, then onload/onerror fire
  (function(){
    var ran = typeof WeakSet === 'function' ? new WeakSet() : null, seen = [];
    function did(n){ try { if (n.getAttribute('data-mer-ran')) return true; } catch(x){} if (ran) return ran.has(n); return seen.indexOf(n) >= 0; }
    function mark(n, h){ if (h) try { n.setAttribute('data-mer-ran', '1'); } catch(x){} if (ran) ran.add(n); else seen.push(n); }
    function tag(n){ return n && n.nodeType === 1 ? String(n.tagName || '').toLowerCase() : ''; }
    function evt(n, type){ try { n.dispatchEvent(new Event(type)); } catch(x){} }
    function run(n){
      if (did(n)) return; mark(n, 1);
      var ty = (n.getAttribute('type') || '').toLowerCase(); if (ty && ty !== 'text/javascript' && ty !== 'application/javascript' && ty !== 'text/ecmascript' && ty !== 'application/ecmascript' && ty !== 'module') return;
      if (ty === 'module') { var ms = n.getAttribute('src'); var mu = ms ? D.resolve(String(ms)) : 'data:text/javascript;charset=utf-8,' + encodeURIComponent((n.textContent || n.text || '') + '\n//# sourceURL=inline-module'); setTimeout(function(){ try { import(mu).then(function(){ if (ms) evt(n, 'load'); }, function(e){ try { console.error(String(e && e.message || e)); } catch(x){} if (ms) evt(n, 'error'); }); } catch(e){ if (ms) evt(n, 'error'); } }, 0); return; }
      var src = n.getAttribute('src'), cs = document.currentScript, text;
      function exec(text){
        try { g.__cs = n;
          (0, eval)(text);
        } catch(e){ try { g.console && console.error && console.error(String(e && e.message || e)); } catch(x){} if (src) { evt(n, 'error'); return; } }
        finally { g.__cs = cs || null; }
        if (src) evt(n, 'load');
      }
      if (!src) { exec(n.textContent || n.text || ''); return; }      /* an inline script runs the moment it enters the document */
      setTimeout(function(){
        var abs = D.resolve(String(src));
        netp({ m: 'GET', abs: abs, body: null, ct: null, x: '' }).then(function(r){ if (!r || r.status !== 200) { evt(n, 'error'); return; } exec(r.text + '\n//# sourceURL=' + abs); });
      }, 0);
    }
    function scan(n){
      if (!n || n.nodeType !== 1 && n.nodeType !== 11) return;
      if (tag(n) === 'script') { if (document.documentElement && document.documentElement.contains(n)) run(n); return; }
      if (n.querySelectorAll) { var l = n.querySelectorAll('script'); for (var i = 0; i < l.length; i++) if (document.documentElement.contains(l[i])) run(l[i]); }
    }
    ['appendChild','insertBefore','replaceChild','append','prepend','after','before','insertAdjacentElement'].forEach(function(name){
      var o = P[name]; if (typeof o !== 'function') return;
      P[name] = function(){ var r = o.apply(this, arguments); for (var i = 0; i < arguments.length; i++) { var a = arguments[i]; if (a && typeof a === 'object') scan(a); } return r; };
    });
    try { var df = DocumentFragment && DocumentFragment.prototype; } catch(e){}
    // parser-inserted scripts already ran (or are run by the page loader): never run them again
    try { var al = D.qsa(document.documentElement, 'script', false); for (var i = 0; i < al.length; i++) mark(al[i]); } catch(e){}
  })();

  // --- Fullscreen API: the browser window drops its chrome and fills the screen
  (function(){
    var fsEl = null;
    function fire(el){ try { var ev = new Event('fullscreenchange', { bubbles: true }); if (el) el.dispatchEvent(ev); document.dispatchEvent(new Event('fullscreenchange', { bubbles: true })); document.dispatchEvent(new Event('webkitfullscreenchange', { bubbles: true })); } catch(e){} }
    function enter(){ var el = this; fsEl = el; D.fullscreen(1); setTimeout(function(){ fire(el); }, 0); return Promise.resolve(); }
    function leave(){ var el = fsEl; fsEl = null; D.fullscreen(0); setTimeout(function(){ fire(el); }, 0); return Promise.resolve(); }
    P.requestFullscreen = enter; P.webkitRequestFullscreen = enter; P.webkitRequestFullScreen = enter; P.mozRequestFullScreen = enter;
    function setp(o, k, v){ try { Object.defineProperty(o, k, { value: v, writable: true, configurable: true }); } catch(e){} }
    setp(document, 'exitFullscreen', leave); setp(document, 'webkitExitFullscreen', leave); setp(document, 'webkitCancelFullScreen', leave);
    ['fullscreenElement','webkitFullscreenElement','webkitCurrentFullScreenElement'].forEach(function(k){ Object.defineProperty(document, k, { get: function(){ return fsEl; }, configurable: true }); });
    ['fullscreenEnabled','webkitFullscreenEnabled'].forEach(function(k){ Object.defineProperty(document, k, { value: true, configurable: true }); });
    var ot = g.__tick; if (typeof ot === 'function') g.__tick = function(b){ if (fsEl && !D.fsOn()) { var el = fsEl; fsEl = null; fire(el); } return ot.apply(this, arguments); };
  })();

  // --- canvas 2D (recording stub: scripts that probe or fingerprint get consistent answers; nothing is drawn), WebGL unsupported, audio/media/geometry stubs
  (function(){
    var noop = function(){}, pr = function(){ return Promise.resolve(); };
    function Gradient(){ this.addColorStop = noop; }
    function Pattern(){ this.setTransform = noop; }
    function ImageData(a, b, c){ if (typeof a === 'number') { this.width = a; this.height = b; this.data = new Uint8ClampedArray(a * b * 4); } else { this.data = a; this.width = b; this.height = c || (a.length / 4 / b); } this.colorSpace = 'srgb'; }
    function TextMetrics(w, fs){ this.width = w; this.actualBoundingBoxLeft = 0; this.actualBoundingBoxRight = w; this.actualBoundingBoxAscent = fs * 0.8; this.actualBoundingBoxDescent = fs * 0.2; this.fontBoundingBoxAscent = fs * 0.9; this.fontBoundingBoxDescent = fs * 0.25; this.emHeightAscent = fs * 0.8; this.emHeightDescent = fs * 0.2; this.alphabeticBaseline = 0; }
    function Ctx(cv){
      var st = { fillStyle: '#000000', strokeStyle: '#000000', lineWidth: 1, lineCap: 'butt', lineJoin: 'miter', miterLimit: 10, font: '10px sans-serif', textAlign: 'start', textBaseline: 'alphabetic', globalAlpha: 1, globalCompositeOperation: 'source-over', shadowBlur: 0, shadowColor: 'rgba(0, 0, 0, 0)', shadowOffsetX: 0, shadowOffsetY: 0, imageSmoothingEnabled: true, imageSmoothingQuality: 'low', filter: 'none', direction: 'ltr', letterSpacing: '0px', fontKerning: 'auto', textRendering: 'auto', lineDashOffset: 0 };
      var stack = []; this.canvas = cv;
      for (var k in st) (function(k){ Object.defineProperty(this, k, { get: function(){ return st[k]; }, set: function(v){ st[k] = v; }, enumerable: true }); }).call(this, k);
      this.save = function(){ stack.push(JSON.stringify(st)); }; this.restore = function(){ if (stack.length) { var o = JSON.parse(stack.pop()); for (var k in o) st[k] = o[k]; } };
    }
    ['beginPath','closePath','moveTo','lineTo','bezierCurveTo','quadraticCurveTo','arc','arcTo','ellipse','rect','roundRect','fill','stroke','clip','fillRect','strokeRect','clearRect','fillText','strokeText','drawImage','putImageData','scale','rotate','translate','transform','setTransform','resetTransform','setLineDash','drawFocusIfNeeded','reset'].forEach(function(n){ Ctx.prototype[n] = noop; });
    Ctx.prototype.getLineDash = function(){ return []; }; Ctx.prototype.isPointInPath = function(){ return false; }; Ctx.prototype.isPointInStroke = function(){ return false; };
    Ctx.prototype.createLinearGradient = function(){ return new Gradient(); }; Ctx.prototype.createRadialGradient = function(){ return new Gradient(); }; Ctx.prototype.createConicGradient = function(){ return new Gradient(); }; Ctx.prototype.createPattern = function(){ return new Pattern(); };
    Ctx.prototype.measureText = function(t){ var m = /(\d+(?:\.\d+)?)px/.exec(this.font), fs = m ? parseFloat(m[1]) : 10; return new TextMetrics(String(t).length * fs * 0.55, fs); };
    Ctx.prototype.getImageData = function(x, y, w, h){ return new ImageData(Math.max(1, w | 0), Math.max(1, h | 0)); }; Ctx.prototype.createImageData = function(w, h){ return typeof w === 'object' ? new ImageData(w.width, w.height) : new ImageData(w, h); };
    Ctx.prototype.getTransform = function(){ return new g.DOMMatrix(); }; Ctx.prototype.getContextAttributes = function(){ return { alpha: true, desynchronized: false, colorSpace: 'srgb', willReadFrequently: false }; };
    var PNG1 = 'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==';
    P.getContext = function(type){ var t = String(type); if (t === '2d') { return this.__ctx || (this.__ctx = new Ctx(this)); } if (t === 'bitmaprenderer') return { transferFromImageBitmap: noop, canvas: this }; return null; };
    P.toDataURL = function(){ return PNG1; }; P.toBlob = function(cb){ setTimeout(function(){ cb(new Blob([''], { type: 'image/png' })); }, 0); }; P.captureStream = function(){ return { getTracks: function(){ return []; }, getVideoTracks: function(){ return []; } }; }; P.transferControlToOffscreen = function(){ return new g.OffscreenCanvas(this.width || 300, this.height || 150); };
    if (typeof g.OffscreenCanvas === 'undefined') { g.OffscreenCanvas = function OffscreenCanvas(w, h){ this.width = w; this.height = h; }; g.OffscreenCanvas.prototype.getContext = function(t){ return String(t) === '2d' ? (this.__c || (this.__c = new Ctx(this))) : null; }; g.OffscreenCanvas.prototype.convertToBlob = function(){ return Promise.resolve(new Blob([''], { type: 'image/png' })); }; g.OffscreenCanvas.prototype.transferToImageBitmap = function(){ return { width: this.width, height: this.height, close: noop }; }; }
    g.ImageData = g.ImageData || ImageData; g.CanvasGradient = Gradient; g.CanvasPattern = Pattern; g.TextMetrics = TextMetrics; g.CanvasRenderingContext2D = Ctx;
    g.Path2D = g.Path2D || function Path2D(){ ['moveTo','lineTo','bezierCurveTo','quadraticCurveTo','arc','arcTo','ellipse','rect','roundRect','closePath','addPath'].forEach(function(n){ this[n] = noop; }, this); };
    g.createImageBitmap = g.createImageBitmap || function(img){ return Promise.resolve({ width: (img && img.width) || 0, height: (img && img.height) || 0, close: noop }); };
    g.ImageBitmap = g.ImageBitmap || function ImageBitmap(){};
    g.WebGLRenderingContext = g.WebGLRenderingContext || function WebGLRenderingContext(){}; g.WebGL2RenderingContext = g.WebGL2RenderingContext || function WebGL2RenderingContext(){};
    // geometry
    function DOMMatrix(init){ var a = 1, b = 0, c = 0, d = 1, e = 0, f = 0; if (Array.isArray(init) && init.length >= 6) { a = init[0]; b = init[1]; c = init[2]; d = init[3]; e = init[4]; f = init[5]; } this.a = a; this.b = b; this.c = c; this.d = d; this.e = e; this.f = f; this.m11 = a; this.m12 = b; this.m21 = c; this.m22 = d; this.m41 = e; this.m42 = f; this.is2D = true; this.isIdentity = (a === 1 && b === 0 && c === 0 && d === 1 && e === 0 && f === 0); }
    ['multiply','translate','scale','rotate','inverse','flipX','flipY','skewX','skewY','multiplySelf','translateSelf','scaleSelf','rotateSelf','invertSelf'].forEach(function(n){ DOMMatrix.prototype[n] = function(){ return this; }; }); DOMMatrix.prototype.transformPoint = function(p){ return { x: p.x, y: p.y, z: 0, w: 1 }; };
    g.DOMMatrix = g.DOMMatrix || DOMMatrix; g.DOMMatrixReadOnly = g.DOMMatrixReadOnly || DOMMatrix; g.WebKitCSSMatrix = g.WebKitCSSMatrix || DOMMatrix;
    g.DOMPoint = g.DOMPoint || function DOMPoint(x, y, z, w){ this.x = x || 0; this.y = y || 0; this.z = z || 0; this.w = w === undefined ? 1 : w; }; g.DOMPointReadOnly = g.DOMPointReadOnly || g.DOMPoint;
    g.DOMRectReadOnly = g.DOMRectReadOnly || g.DOMRect; g.DOMQuad = g.DOMQuad || function DOMQuad(){};
    // audio / media
    function AudioNode(){ this.connect = function(n){ return n; }; this.disconnect = noop; this.channelCount = 2; }
    function AudioParam(v){ this.value = v || 0; this.setValueAtTime = noop; this.linearRampToValueAtTime = noop; this.exponentialRampToValueAtTime = noop; this.setTargetAtTime = noop; this.cancelScheduledValues = noop; }
    function AudioContext(){ var ctx = this; this.state = 'suspended'; this.sampleRate = 44100; this.currentTime = 0; this.baseLatency = 0.01; this.outputLatency = 0; this.destination = new AudioNode(); this.listener = {};
      this.resume = function(){ ctx.state = 'running'; return Promise.resolve(); }; this.suspend = function(){ ctx.state = 'suspended'; return Promise.resolve(); }; this.close = function(){ ctx.state = 'closed'; return Promise.resolve(); };
      ['createGain','createOscillator','createAnalyser','createBiquadFilter','createDynamicsCompressor','createBufferSource','createMediaElementSource','createMediaStreamSource','createPanner','createStereoPanner','createScriptProcessor','createDelay','createConvolver','createWaveShaper','createChannelSplitter','createChannelMerger'].forEach(function(n){ ctx[n] = function(){ var nd = new AudioNode(); nd.gain = new AudioParam(1); nd.frequency = new AudioParam(440); nd.detune = new AudioParam(0); nd.Q = new AudioParam(1); nd.start = noop; nd.stop = noop; nd.getByteFrequencyData = noop; nd.getFloatFrequencyData = noop; nd.getByteTimeDomainData = noop; nd.frequencyBinCount = 1024; nd.fftSize = 2048; nd.threshold = new AudioParam(-24); nd.knee = new AudioParam(30); nd.ratio = new AudioParam(12); nd.attack = new AudioParam(0.003); nd.release = new AudioParam(0.25); return nd; }; });
      this.createBuffer = function(c, l, r){ return { numberOfChannels: c, length: l, sampleRate: r, duration: l / r, getChannelData: function(){ return new Float32Array(l); } }; }; this.decodeAudioData = function(){ return Promise.reject(new Error('EncodingError')); }; }
    g.AudioContext = g.AudioContext || AudioContext; g.webkitAudioContext = g.webkitAudioContext || AudioContext; g.OfflineAudioContext = g.OfflineAudioContext || AudioContext; g.AudioNode = AudioNode; g.AudioParam = AudioParam;
    g.MediaSource = g.MediaSource || function MediaSource(){ this.readyState = 'closed'; this.sourceBuffers = []; this.addSourceBuffer = function(){ throw new Error('NotSupportedError'); }; this.endOfStream = noop; this.addEventListener = noop; this.removeEventListener = noop; }; g.MediaSource.isTypeSupported = function(){ return false; };
    g.ManagedMediaSource = undefined; g.SourceBuffer = g.SourceBuffer || function SourceBuffer(){}; g.MediaStream = g.MediaStream || function MediaStream(){ this.getTracks = function(){ return []; }; this.getAudioTracks = function(){ return []; }; this.getVideoTracks = function(){ return []; }; this.active = false; };
    g.MediaRecorder = g.MediaRecorder || function MediaRecorder(){}; g.MediaRecorder.isTypeSupported = function(){ return false; };
    g.RTCPeerConnection = g.RTCPeerConnection || undefined; g.webkitRTCPeerConnection = undefined;
    P.canPlayType = function(){ return ''; }; P.getVideoPlaybackQuality = function(){ return { totalVideoFrames: 0, droppedVideoFrames: 0, corruptedVideoFrames: 0, creationTime: 0 }; };
    P.requestVideoFrameCallback = function(){ return 0; }; P.cancelVideoFrameCallback = noop; P.requestPictureInPicture = function(){ return Promise.reject(new Error('NotSupportedError')); }; P.captureStream = P.captureStream || function(){ return new g.MediaStream(); };
    ['paused','ended','seeking','muted','loop','autoplay','controls','defaultMuted'].forEach(function(k){ if (!(k in P)) Object.defineProperty(P, k, { get: function(){ return k === 'paused'; }, set: noop, configurable: true }); });
    ['currentTime','duration','volume','playbackRate','defaultPlaybackRate','readyState','networkState','videoWidth','videoHeight'].forEach(function(k){ if (!(k in P)) Object.defineProperty(P, k, { get: function(){ return k === 'volume' || k === 'playbackRate' || k === 'defaultPlaybackRate' ? 1 : (k === 'duration' ? NaN : 0); }, set: noop, configurable: true }); });
    if (!('buffered' in P)) Object.defineProperty(P, 'buffered', { get: function(){ return { length: 0, start: function(){ return 0; }, end: function(){ return 0; } }; }, configurable: true });
    if (!('played' in P)) Object.defineProperty(P, 'played', { get: function(){ return { length: 0, start: function(){ return 0; }, end: function(){ return 0; } }; }, configurable: true });
    // performance extras
    var perf = g.performance; if (perf) { ['mark','measure','clearMarks','clearMeasures','clearResourceTimings','setResourceTimingBufferSize'].forEach(function(n){ if (typeof perf[n] !== 'function') perf[n] = function(){ return { name: '', entryType: 'mark', startTime: perf.now(), duration: 0 }; }; }); ['getEntries','getEntriesByType','getEntriesByName'].forEach(function(n){ if (typeof perf[n] !== 'function') perf[n] = function(){ return []; }; }); if (!perf.timing) perf.timing = { navigationStart: Date.now() - 500, fetchStart: Date.now() - 480, responseStart: Date.now() - 300, domLoading: Date.now() - 250, domInteractive: Date.now() - 100, domContentLoadedEventStart: Date.now() - 90, domContentLoadedEventEnd: Date.now() - 80, loadEventStart: Date.now() - 50, loadEventEnd: Date.now() - 40 }; if (!perf.navigation) perf.navigation = { type: 0, redirectCount: 0 }; if (!('timeOrigin' in perf)) perf.timeOrigin = Date.now() - 1000; if (!('memory' in perf)) perf.memory = { jsHeapSizeLimit: 2147483648, totalJSHeapSize: 10000000, usedJSHeapSize: 8000000 }; }
  })();
// ======================================================================================================
// scroll, observers, web components, DOM traversal, CSSOM bits
(function(){
  function sy(){ return D.scrollY(); }
  function vp(){ return D.viewport(); }
  function clampY(y){ var m = Math.max(0, D.docHeight() - vp()[1]); return Math.max(0, Math.min(m, y)); }
  function toY(a, b){ if (a && typeof a === 'object') return a.top !== undefined ? +a.top : sy(); return b === undefined ? sy() : +b; }
  g.scrollTo = g.scroll = function(a, b){ D.scrollTo(clampY(toY(a, b))); };
  g.scrollBy = function(a, b){ D.scrollTo(clampY(sy() + (a && typeof a === 'object' ? +(a.top || 0) : +(b || 0)))); };
  Object.defineProperties(g, { scrollY: { get: sy, set: function(){}, configurable: true }, pageYOffset: { get: sy, set: function(){}, configurable: true }, scrollX: { get: function(){ return 0; }, configurable: true }, pageXOffset: { get: function(){ return 0; }, configurable: true } });
  try { Object.defineProperty(document, 'scrollingElement', { get: function(){ return document.documentElement; }, configurable: true }); } catch(e){}
  // element.scrollTop on the root scrolls the page; elsewhere it is a plain number
  (function(){ var d = Object.getOwnPropertyDescriptor(P, 'scrollTop'); var store = new WeakMap();
    try { Object.defineProperty(P, 'scrollTop', { configurable: true, get: function(){ if (this === document.documentElement || this === document.body) return sy(); return store.get(this) || 0; }, set: function(v){ if (this === document.documentElement || this === document.body) D.scrollTo(clampY(+v || 0)); else store.set(this, +v || 0); } }); } catch(e){ D.log('scrollTop: ' + e); } })();
  function viewRect(el){ var r = D.rect(el); if (!r) return { x: 0, y: 0, left: 0, top: 0, width: 0, height: 0, right: 0, bottom: 0 }; var y = r[1]; if (r[4] === 0) y -= sy(); else if (r[4] === 2) y = Math.max(r[1] - sy(), r[5]); return { x: r[0], y: y, left: r[0], top: y, width: r[2], height: r[3], right: r[0] + r[2], bottom: y + r[3], toJSON: function(){ return this; } }; }
  try { Object.defineProperty(P, 'getBoundingClientRect', { configurable: true, writable: true, value: function(){ return viewRect(this); } }); } catch(e){ P.getBoundingClientRect = function(){ return viewRect(this); }; }
  var scrollIV = function(opt){ var el = this, r = D.rect(el); if (!r) return; var vh = vp()[1], top = r[1], h = r[3], y;
    var blk = opt && typeof opt === 'object' ? opt.block : (opt === false ? 'end' : 'start');
    if (blk === 'center') y = top - (vh - h) / 2; else if (blk === 'end') y = top + h - vh; else if (blk === 'nearest') { var cur = sy(); if (top >= cur && top + h <= cur + vh) return; y = top < cur ? top : top + h - vh; } else y = top;
    D.scrollTo(clampY(y)); };
  try { Object.defineProperty(P, 'scrollIntoView', { configurable: true, writable: true, value: scrollIV }); } catch(e){ P.scrollIntoView = scrollIV; }
  g.scrollMaxY = 0;

  // ---- IntersectionObserver / ResizeObserver, driven by real geometry
  var ios = [], ros = [], iot = 0;
  function rootRect(o){ var v = vp(), rm = o.rootMargin || '0px', m = rm.split(/\s+/).map(function(x){ return parseFloat(x) || 0; }); while (m.length < 4) m.push(m[m.length === 1 ? 0 : m.length === 2 ? 0 : 1]); if (o.root && o.root.nodeType === 1) { var b = viewRect(o.root); return { left: b.left - m[3], top: b.top - m[0], right: b.right + m[1], bottom: b.bottom + m[2] }; } return { left: -m[3], top: -m[0], right: v[0] + m[1], bottom: v[1] + m[2] }; }
  function entryFor(o, el, now){ var b = viewRect(el), rr = rootRect(o), ix0 = Math.max(b.left, rr.left), iy0 = Math.max(b.top, rr.top), ix1 = Math.min(b.right, rr.right), iy1 = Math.min(b.bottom, rr.bottom), w = Math.max(0, ix1 - ix0), h = Math.max(0, iy1 - iy0), area = b.width * b.height, vis = w * h, inter = (b.width === 0 && b.height === 0) ? (ix1 >= ix0 && iy1 >= iy0 && b.left <= rr.right && b.right >= rr.left && b.top <= rr.bottom && b.bottom >= rr.top) : vis > 0, ratio = area > 0 ? Math.min(1, vis / area) : (inter ? 1 : 0);
    return { target: el, isIntersecting: inter, intersectionRatio: ratio, boundingClientRect: b, intersectionRect: { x: ix0, y: iy0, left: ix0, top: iy0, width: w, height: h, right: ix1, bottom: iy1 }, rootBounds: { left: rr.left, top: rr.top, right: rr.right, bottom: rr.bottom, width: rr.right - rr.left, height: rr.bottom - rr.top }, time: D.now() }; }
  function thIndex(o, e){ if (!e.isIntersecting) return -1; var t = o.thresholds, i = 0; for (var k = 0; k < t.length; k++) if (e.intersectionRatio >= t[k]) i = k + 1; return i; }
  function ioCheck(){ for (var i = 0; i < ios.length; i++){ var o = ios[i], out = []; o.__t.forEach(function(st, el){ if (!el.isConnected && st.seen) return; var e = entryFor(o, el), k = thIndex(o, e); if (!st.seen || k !== st.k || e.isIntersecting !== st.in){ st.seen = true; st.k = k; st.in = e.isIntersecting; out.push(e); } }); if (out.length){ try { o.__cb(out, o); } catch(x){ D.log('IntersectionObserver callback: ' + x); } } } }
  var roSizes = new WeakMap();
  function roCheck(){ for (var i = 0; i < ros.length; i++){ var o = ros[i], out = []; o.__t.forEach(function(_v, el){ var r = D.rect(el), w = r ? r[2] : 0, h = r ? r[3] : 0, p = roSizes.get(el), key = o.__id; var prev = p && p[key]; if (!prev || prev.w !== w || prev.h !== h){ p = p || {}; p[key] = { w: w, h: h }; roSizes.set(el, p); out.push({ target: el, contentRect: { x: 0, y: 0, left: 0, top: 0, width: w, height: h, right: w, bottom: h }, borderBoxSize: [{ inlineSize: w, blockSize: h }], contentBoxSize: [{ inlineSize: w, blockSize: h }], devicePixelContentBoxSize: [{ inlineSize: w, blockSize: h }] }); } }); if (out.length){ try { o.__cb(out, o); } catch(x){ D.log('ResizeObserver callback: ' + x); } } } }
  function poll(){ if (!ios.length && !ros.length){ iot = 0; return; } try { ioCheck(); roCheck(); } catch(e){} iot = setTimeout(poll, 250); }
  function arm(){ if (!iot) iot = setTimeout(poll, 30); }
  var roId = 0;
  g.IntersectionObserver = function IntersectionObserver(cb, opt){ opt = opt || {}; this.__cb = cb; this.__t = new Map(); this.root = opt.root || null; this.rootMargin = opt.rootMargin || '0px'; var th = opt.threshold === undefined ? [0] : [].concat(opt.threshold); this.thresholds = th.slice().sort(function(a, b){ return a - b; }); };
  g.IntersectionObserver.prototype = { observe: function(el){ if (!el || this.__t.has(el)) return; this.__t.set(el, { seen: false, k: -2, in: false }); if (ios.indexOf(this) < 0) ios.push(this); arm(); }, unobserve: function(el){ this.__t.delete(el); }, disconnect: function(){ this.__t.clear(); var i = ios.indexOf(this); if (i >= 0) ios.splice(i, 1); }, takeRecords: function(){ return []; } };
  g.ResizeObserver = function ResizeObserver(cb){ this.__cb = cb; this.__t = new Map(); this.__id = 'o' + (++roId); };
  g.ResizeObserver.prototype = { observe: function(el){ if (!el) return; this.__t.set(el, 1); if (ros.indexOf(this) < 0) ros.push(this); var p = roSizes.get(el); if (p) delete p[this.__id]; arm(); }, unobserve: function(el){ this.__t.delete(el); }, disconnect: function(){ this.__t.clear(); var i = ros.indexOf(this); if (i >= 0) ros.splice(i, 1); } };
  g.__scrolled = function(){ var e = new Event('scroll', { bubbles: false }); try { document.dispatchEvent(new Event('scroll', { bubbles: true })); } catch(x){} try { window.dispatchEvent(e); } catch(x){} try { ioCheck(); } catch(x){} };
  var oh = g.history; try { var pushed = 0; var op = oh.pushState, orp = oh.replaceState; oh.pushState = function(){ pushed++; this.length = 1 + pushed; return op.apply(this, arguments); }; } catch(e){}

  // ---- URLSearchParams(init), Date locale formatting
  (function(){ var USPo = g.URLSearchParams; g.URLSearchParams = function URLSearchParams(init){ var u = new USPo(''); if (init && typeof init === 'object'){ if (typeof init.entries === 'function' && !Array.isArray(init)){ for (var p of init.entries()) u.append(p[0], p[1]); } else if (Array.isArray(init)) init.forEach(function(p){ u.append(p[0], p[1]); }); else Object.keys(init).forEach(function(k){ u.append(k, init[k]); }); } else if (init !== undefined) return new USPo(init); Object.defineProperty(u, 'size', { get: function(){ return this._l.length; } }); u.sort = function(){ this._l.sort(function(a, b){ return a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0; }); }; return u; }; g.URLSearchParams.prototype = USPo.prototype; })();
  try { var DTF = g.Intl && g.Intl.DateTimeFormat; if (DTF){
    Date.prototype.toLocaleDateString = function(l, o){ o = Object.assign({}, o || {}); if (!o.weekday && !o.year && !o.month && !o.day && !o.dateStyle) { o.year = 'numeric'; o.month = 'numeric'; o.day = 'numeric'; } return new DTF(l, o).format(this); };
    Date.prototype.toLocaleTimeString = function(l, o){ o = Object.assign({}, o || {}); if (!o.hour && !o.minute && !o.second && !o.timeStyle) { o.hour = 'numeric'; o.minute = '2-digit'; o.second = '2-digit'; } return new DTF(l, o).format(this); };
    Date.prototype.toLocaleString = function(l, o){ o = Object.assign({}, o || {}); if (!o.weekday && !o.year && !o.month && !o.day && !o.hour && !o.minute && !o.second && !o.dateStyle && !o.timeStyle) { o.year = 'numeric'; o.month = 'numeric'; o.day = 'numeric'; o.hour = 'numeric'; o.minute = '2-digit'; o.second = '2-digit'; } return new DTF(l, o).format(this); }; } } catch(e){}

  // ---- NodeFilter, TreeWalker, NodeIterator
  g.NodeFilter = { FILTER_ACCEPT: 1, FILTER_REJECT: 2, FILTER_SKIP: 3, SHOW_ALL: 0xFFFFFFFF, SHOW_ELEMENT: 1, SHOW_ATTRIBUTE: 2, SHOW_TEXT: 4, SHOW_CDATA_SECTION: 8, SHOW_COMMENT: 128, SHOW_DOCUMENT: 256, SHOW_DOCUMENT_TYPE: 512, SHOW_DOCUMENT_FRAGMENT: 1024 };
  function accept(w, n){ var bit = 1 << (n.nodeType - 1); if (!(w.whatToShow & bit)) return 3; var f = w.filter; if (!f) return 1; try { return (typeof f === 'function' ? f(n) : f.acceptNode(n)); } catch(e){ return 3; } }
  function nextIn(w, from, skipKids){ var n = from; for (;;){ if (!skipKids && n.firstChild) n = n.firstChild; else { while (n && n !== w.root && !n.nextSibling) n = n.parentNode; if (!n || n === w.root) return null; n = n.nextSibling; } skipKids = false; var a = accept(w, n); if (a === 1) return n; if (a === 2) skipKids = true; } }
  function TreeWalker(root, what, filter){ this.root = root; this.whatToShow = what === undefined ? 0xFFFFFFFF : what >>> 0; this.filter = filter || null; this.currentNode = root; }
  TreeWalker.prototype.nextNode = function(){ var n = nextIn(this, this.currentNode, false); if (n) this.currentNode = n; return n; };
  TreeWalker.prototype.previousNode = function(){ var n = this.currentNode; while (n && n !== this.root){ var p = n.previousSibling; if (p){ n = p; while (n.lastChild) n = n.lastChild; } else n = n.parentNode; if (n && accept(this, n) === 1) { this.currentNode = n; return n; } if (!n) break; } return null; };
  TreeWalker.prototype.parentNode = function(){ var n = this.currentNode; while (n && n !== this.root){ n = n.parentNode; if (n && accept(this, n) === 1){ this.currentNode = n; return n; } } return null; };
  TreeWalker.prototype.firstChild = function(){ var n = this.currentNode.firstChild; while (n){ if (accept(this, n) === 1){ this.currentNode = n; return n; } n = n.nextSibling; } return null; };
  TreeWalker.prototype.lastChild = function(){ var n = this.currentNode.lastChild; while (n){ if (accept(this, n) === 1){ this.currentNode = n; return n; } n = n.previousSibling; } return null; };
  TreeWalker.prototype.nextSibling = function(){ var n = this.currentNode.nextSibling; while (n){ if (accept(this, n) === 1){ this.currentNode = n; return n; } n = n.nextSibling; } return null; };
  TreeWalker.prototype.previousSibling = function(){ var n = this.currentNode.previousSibling; while (n){ if (accept(this, n) === 1){ this.currentNode = n; return n; } n = n.previousSibling; } return null; };
  g.TreeWalker = TreeWalker;
  function NodeIterator(root, what, filter){ this.root = root; this.whatToShow = what === undefined ? 0xFFFFFFFF : what >>> 0; this.filter = filter || null; this.referenceNode = root; this.__started = false; }
  NodeIterator.prototype.nextNode = function(){ var n; if (!this.__started){ this.__started = true; n = accept(this, this.root) === 1 ? this.root : nextIn(this, this.root, false); } else n = nextIn(this, this.referenceNode, false); if (n) this.referenceNode = n; return n; };
  NodeIterator.prototype.previousNode = function(){ var n = this.referenceNode; if (n === this.root) return null; var p = n.previousSibling; if (p){ n = p; while (n.lastChild) n = n.lastChild; } else n = n.parentNode; this.referenceNode = n; return n; };
  NodeIterator.prototype.detach = function(){};
  g.NodeIterator = NodeIterator;
  document.createTreeWalker = function(r, w, f){ return new TreeWalker(r, w, f); }; document.createNodeIterator = function(r, w, f){ return new NodeIterator(r, w, f); };

  // ---- attribute nodes, document position
  function Attr(el, name){ this.ownerElement = el; this.name = this.localName = name; this.specified = true; }
  Object.defineProperties(Attr.prototype, { value: { get: function(){ var v = this.ownerElement ? D.getAttr(this.ownerElement, this.name) : this.__v; return v == null ? '' : v; }, set: function(v){ if (this.ownerElement) D.setAttr(this.ownerElement, this.name, String(v)); else this.__v = String(v); } }, nodeValue: { get: function(){ return this.value; } }, textContent: { get: function(){ return this.value; } }, nodeName: { get: function(){ return this.name; } }, nodeType: { value: 2 } });
  g.Attr = Attr;
  try { Object.defineProperty(P, 'getAttributeNode', { configurable: true, writable: true, value: function(n){ return D.getAttr(this, String(n)) === null ? null : new Attr(this, String(n)); } }); } catch(e){}
  document.createAttribute = function(n){ var a = new Attr(null, String(n)); a.__v = ''; return a; };
  try { Object.defineProperty(P, 'setAttributeNode', { configurable: true, writable: true, value: function(a){ D.setAttr(this, a.name, a.value); a.ownerElement = this; return null; } }); } catch(e){}
  function cdp(a, b){ if (a === b) return 0; var pa = [], pb = [], n; for (n = a; n; n = n.parentNode) pa.unshift(n); for (n = b; n; n = n.parentNode) pb.unshift(n); if (pa[0] !== pb[0]) return 1 | 32; var i = 0; while (pa[i] && pa[i] === pb[i]) i++; if (i === pa.length) return 20; if (i === pb.length) return 10; var x = pa[i], y = pb[i], c = x.parentNode.firstChild; while (c){ if (c === x) return 4; if (c === y) return 2; c = c.nextSibling; } return 1; }
  try { Object.defineProperty(P, 'compareDocumentPosition', { configurable: true, writable: true, value: function(o){ return cdp(this, o); } }); } catch(e){ P.compareDocumentPosition = function(o){ return cdp(this, o); }; }
  try { Object.defineProperty(P, 'getRootNode', { configurable: true, writable: true, value: function(){ var n = this; while (n.parentNode) n = n.parentNode; return n.nodeType === 9 || n === document.documentElement ? document : n; } }); } catch(e){}
  ['DOCUMENT_POSITION_DISCONNECTED', 'DOCUMENT_POSITION_PRECEDING', 'DOCUMENT_POSITION_FOLLOWING', 'DOCUMENT_POSITION_CONTAINS', 'DOCUMENT_POSITION_CONTAINED_BY'].forEach(function(k, i){ g.Node[k] = [1, 2, 4, 8, 16][i]; });

  // ---- selection / ranges
  (function(){ var rng = []; function Rg(){ this.startContainer = this.endContainer = document; this.startOffset = this.endOffset = 0; this.collapsed = true; this.commonAncestorContainer = document; }
    Rg.prototype = { setStart: function(n, o){ this.startContainer = n; this.startOffset = o; this.__upd(); }, setEnd: function(n, o){ this.endContainer = n; this.endOffset = o; this.__upd(); }, setStartBefore: function(n){ this.setStart(n.parentNode, 0); }, setEndAfter: function(n){ this.setEnd(n.parentNode, 0); }, setStartAfter: function(n){ this.setStart(n.parentNode, 0); }, setEndBefore: function(n){ this.setEnd(n.parentNode, 0); }, selectNode: function(n){ this.startContainer = this.endContainer = n.parentNode; this.__n = n; this.collapsed = false; this.commonAncestorContainer = n.parentNode; }, selectNodeContents: function(n){ this.startContainer = this.endContainer = this.commonAncestorContainer = n; this.startOffset = 0; this.endOffset = n.childNodes ? n.childNodes.length : 0; this.collapsed = this.endOffset === 0; this.__n = n; },
      collapse: function(){ this.collapsed = true; this.endContainer = this.startContainer; this.endOffset = this.startOffset; }, __upd: function(){ this.collapsed = this.startContainer === this.endContainer && this.startOffset === this.endOffset; this.commonAncestorContainer = this.startContainer; }, cloneRange: function(){ var r = new Rg(); Object.assign(r, this); return r; }, detach: function(){}, toString: function(){ return this.__n ? String(this.__n.textContent || '') : ''; }, getBoundingClientRect: function(){ return this.__n && this.__n.nodeType === 1 ? this.__n.getBoundingClientRect() : { x: 0, y: 0, left: 0, top: 0, width: 0, height: 0, right: 0, bottom: 0 }; }, getClientRects: function(){ return []; }, cloneContents: function(){ var f = document.createDocumentFragment(); if (this.__n) for (var c = this.__n.firstChild; c; c = c.nextSibling) f.appendChild(c.cloneNode(true)); return f; }, deleteContents: function(){ if (this.__n) while (this.__n.firstChild) this.__n.removeChild(this.__n.firstChild); }, extractContents: function(){ var f = this.cloneContents(); this.deleteContents(); return f; }, insertNode: function(n){ if (this.startContainer && this.startContainer.insertBefore) this.startContainer.insertBefore(n, this.startContainer.childNodes[this.startOffset] || null); }, surroundContents: function(w){ if (this.__n){ while (this.__n.firstChild) w.appendChild(this.__n.firstChild); this.__n.appendChild(w); } }, createContextualFragment: function(h){ var t = document.createElement('template'); t.innerHTML = h; return t.content; }, compareBoundaryPoints: function(){ return 0; }, isPointInRange: function(){ return false; }, intersectsNode: function(){ return false; } };
    g.Range = Rg; document.createRange = function(){ return new Rg(); };
    var sel = { rangeCount: 0, anchorNode: null, focusNode: null, anchorOffset: 0, focusOffset: 0, isCollapsed: true, type: 'None', getRangeAt: function(i){ if (!rng[i]) throw new Error('IndexSizeError'); return rng[i]; }, addRange: function(r){ rng = [r]; this.rangeCount = 1; this.isCollapsed = r.collapsed; this.type = r.collapsed ? 'Caret' : 'Range'; }, removeAllRanges: function(){ rng = []; this.rangeCount = 0; this.type = 'None'; this.isCollapsed = true; }, empty: function(){ this.removeAllRanges(); }, removeRange: function(){ this.removeAllRanges(); }, collapse: function(){}, collapseToStart: function(){}, collapseToEnd: function(){}, selectAllChildren: function(n){ var r = new Rg(); r.selectNodeContents(n); this.addRange(r); }, containsNode: function(){ return false; }, toString: function(){ return rng.length ? rng[0].toString() : ''; }, setPosition: function(){}, modify: function(){} };
    g.getSelection = document.getSelection = function(){ return sel; }; })();

  // ---- CSSOM: styleSheets / cssRules / insertRule on <style> elements
  (function(){ function parseRules(t){ var out = [], re = /([^{}]+)\{([^{}]*)\}/g, m; t = String(t || '').replace(/\/\*[\s\S]*?\*\//g, ''); while ((m = re.exec(t))){ var sel = m[1].trim(); if (sel.charAt(0) === '@') continue; out.push(mkRule(sel, m[2].trim())); } return out; }
    function mkRule(sel, body){ var r = { type: 1, selectorText: sel, cssText: sel + ' { ' + body + ' }', parentStyleSheet: null }; var st = document.createElement('div'); try { st.style.cssText = body; } catch(e){} r.style = st.style; return r; }
    function Sheet(owner, text){ this.ownerNode = owner || null; this.disabled = false; this.media = { mediaText: '' }; this.__text = text; this.type = 'text/css'; this.href = null; this.parentStyleSheet = null; }
    Object.defineProperty(Sheet.prototype, 'cssRules', { get: function(){ if (!this.__rules || this.__rt !== this.__text()) { this.__rt = this.__text(); this.__rules = parseRules(this.__rt); } return this.__rules; } }); Sheet.prototype.rules = undefined;
    Sheet.prototype.insertRule = function(rule, i){ var r = String(rule), m = /^([^{]+)\{([\s\S]*)\}\s*$/.exec(r); this.cssRules; var o = this.__owner; if (o && o.nodeType === 1) o.textContent = String(o.textContent || '') + '\n' + r; else this.__extra = (this.__extra || '') + '\n' + r; this.__rules = null; this.__rt = null; this.__text = this.__text; return i || 0; };
    Sheet.prototype.deleteRule = function(i){ var rs = this.cssRules.slice(); rs.splice(i, 1); var txt = rs.map(function(r){ return r.cssText; }).join('\n'); if (this.__owner) this.__owner.textContent = txt; this.__rules = null; this.__rt = null; };
    Sheet.prototype.addRule = function(s, b){ return this.insertRule(s + '{' + b + '}'); }; Sheet.prototype.removeRule = Sheet.prototype.deleteRule;
    var sheets = new WeakMap(); try { Object.defineProperty(P, 'sheet', { configurable: true, get: function(){ var t = D.tag(this); if (t !== 'style' && t !== 'link') return undefined; var s = sheets.get(this); if (!s){ var el = this; s = new Sheet(el, function(){ return String(el.textContent || ''); }); s.__owner = el; sheets.set(this, s); } return s; } }); } catch(e){}
    var oldSS = document.styleSheets; try { Object.defineProperty(document, 'styleSheets', { configurable: true, get: function(){ var a = []; document.querySelectorAll('style,link[rel~=stylesheet]').forEach(function(e){ var s = e.sheet; if (s) a.push(s); }); a.item = function(i){ return a[i] || null; }; return a; } }); } catch(e){}
    g.CSSStyleSheet = function CSSStyleSheet(){ var self = this; Sheet.call(this, null, function(){ return self.cssText || ''; }); this.cssText = ''; }; g.CSSStyleSheet.prototype = Object.create(Sheet.prototype); g.CSSStyleSheet.prototype.replaceSync = function(t){ this.cssText = String(t); this.__rules = null; }; g.CSSStyleSheet.prototype.replace = function(t){ this.replaceSync(t); return Promise.resolve(this); };
    g.CSSStyleSheet.prototype.insertRule = function(rule, i){ this.cssText += '\n' + rule; this.__rules = null; return i || 0; };
    g.CSSRule = { STYLE_RULE: 1, MEDIA_RULE: 4, IMPORT_RULE: 3, KEYFRAMES_RULE: 7 }; g.StyleSheet = Sheet; })();

  // ---- custom elements with real constructors and lifecycle callbacks
  (function(){
    var reg = Object.create(null), byCtor = new Map(), pend = {}, names = [], live = [], pendingEl = null, busy = false;
    var rawCreate = document.createElement;
    function HTMLElementCtor(){ var C = new.target, el = pendingEl; if (!C) throw new TypeError("Failed to construct 'HTMLElement': Please use the 'new' operator"); if (el) pendingEl = null; else { var nm = byCtor.get(C); if (!nm) throw new TypeError('Illegal constructor'); el = rawCreate.call(document, nm); } Object.setPrototypeOf(el, C.prototype); return el; }
    Object.defineProperty(HTMLElementCtor, 'name', { value: 'HTMLElement' }); HTMLElementCtor.prototype = P;
    Object.defineProperty(HTMLElementCtor, Symbol.hasInstance, { value: function(o){ return !!o && typeof o === 'object' && o.nodeType === 1 && P.isPrototypeOf(o); } });
    g.HTMLElement = g.Element = HTMLElementCtor;
    function cb(el, name, a, b, c){ var f = el[name]; if (typeof f === 'function') { try { f.call(el, a, b, c); } catch(e){ D.log('custom element ' + name + ': ' + e + (e && e.stack ? ' ' + e.stack : '')); } } }
    function connect(el){ if (el.__conn || !el.isConnected) return; el.__conn = 1; live.push(el); cb(el, 'connectedCallback'); }
    function upgrade(el, C){ if (el.__ce) return; el.__ce = 1; pendingEl = el; try { new C(); } catch(e){ D.log('custom element constructor: ' + e + (e && e.stack ? ' ' + e.stack : '')); } pendingEl = null; Object.setPrototypeOf(el, C.prototype);
      var oa = C.observedAttributes; if (oa && el.attributeChangedCallback) oa.forEach(function(a){ var v = D.getAttr(el, a); if (v !== null) cb(el, 'attributeChangedCallback', a, null, v); });
      connect(el); }
    function sweep(){ for (var i = live.length - 1; i >= 0; i--){ var el = live[i]; if (!el.isConnected){ live.splice(i, 1); el.__conn = 0; cb(el, 'disconnectedCallback'); } } }
    function scan(root){ if (!names.length || busy) return; busy = true; try { var r = root || document, list = r.querySelectorAll(names.join(',')); for (var i = 0; i < list.length; i++){ var el = list[i], C = reg[el.localName]; if (!C) continue; if (!el.__ce) upgrade(el, C); else if (!el.__conn) connect(el); } if (r.nodeType === 1 && reg[r.localName] && !r.__ce) upgrade(r, reg[r.localName]); sweep(); } finally { busy = false; } }
    g.__ce_hook = function(){ if (names.length || live.length) { if (D.isdirty()) scan(null); } };
    // attributeChangedCallback for observed attributes
    var sa = P.setAttribute, ra = P.removeAttribute;
    try { Object.defineProperty(P, 'setAttribute', { configurable: true, writable: true, value: function(n, v){ var old = this.__ce ? D.getAttr(this, String(n).toLowerCase()) : 0; sa.call(this, n, v); if (this.__ce && this.constructor && this.constructor.observedAttributes && this.constructor.observedAttributes.indexOf(String(n).toLowerCase()) >= 0 && typeof this.attributeChangedCallback === 'function') cb(this, 'attributeChangedCallback', String(n).toLowerCase(), old, String(v)); } }); Object.defineProperty(P, 'removeAttribute', { configurable: true, writable: true, value: function(n){ var old = this.__ce ? D.getAttr(this, String(n).toLowerCase()) : 0; ra.call(this, n); if (this.__ce && old !== null && this.constructor && this.constructor.observedAttributes && this.constructor.observedAttributes.indexOf(String(n).toLowerCase()) >= 0 && typeof this.attributeChangedCallback === 'function') cb(this, 'attributeChangedCallback', String(n).toLowerCase(), old, null); } }); } catch(e){ D.log('ce attr hook: ' + e); }
    // synchronous lifecycle around the common insertion / removal methods
    ['appendChild', 'insertBefore', 'append', 'prepend', 'before', 'after', 'replaceWith', 'replaceChild', 'insertAdjacentElement', 'insertAdjacentHTML', 'replaceChildren', 'removeChild', 'remove'].forEach(function(m){ var o = P[m]; if (typeof o !== 'function') return; try { Object.defineProperty(P, m, { configurable: true, writable: true, value: function(){ var r = o.apply(this, arguments); if (names.length || live.length) { var rt = this.nodeType === 11 || this === document ? this : (m === 'before' || m === 'after' || m === 'replaceWith' || m === 'remove' ? (this.parentNode || document) : this); scan(rt.nodeType === 1 || rt.nodeType === 11 || rt === document ? (rt === document ? null : rt) : null); } return r; } }); } catch(e){} });
    g.customElements = { define: function(name, C, opt){ name = String(name).toLowerCase(); if (!/^[a-z][a-z0-9._]*-[a-z0-9._-]*$/.test(name)) throw new DOMException ? new DOMException("'" + name + "' is not a valid custom element name", 'SyntaxError') : new Error('invalid name'); if (reg[name]) throw new Error("the name '" + name + "' has already been used with this registry"); reg[name] = C; byCtor.set(C, name); names.push(name); try { Object.defineProperty(C, Symbol.hasInstance, { value: function(x){ return !!x && typeof x === 'object' && Object.getPrototypeOf(x) !== null && C.prototype.isPrototypeOf(x); }, configurable: true }); } catch(e){} scan(null); if (pend[name]) { pend[name].forEach(function(r){ r(C); }); delete pend[name]; } },
      get: function(n){ return reg[String(n).toLowerCase()]; }, getName: function(C){ return byCtor.get(C) || null; }, whenDefined: function(n){ n = String(n).toLowerCase(); if (reg[n]) return Promise.resolve(reg[n]); return new Promise(function(r){ (pend[n] = pend[n] || []).push(r); }); }, upgrade: function(root){ scan(root && root !== document ? root : null); } };
    g.CustomElementRegistry = function(){};
    document.createElement = function(t, o){ var e = rawCreate.call(document, t), nm = String(t).toLowerCase(), C = reg[nm]; if (C) upgrade(e, C); return e; };
    document.createElementNS = (function(orig){ return function(ns, t){ var e = orig.call(document, ns, t), C = ns === 'http://www.w3.org/1999/xhtml' ? reg[String(t).toLowerCase()] : null; if (C) upgrade(e, C); return e; }; })(document.createElementNS);
  })();
})();
})();

/* <details>/<summary> open and close on click; <meta http-equiv=refresh> redirects (as Firefox does) */
(function(){
  document.addEventListener('click', function(e){
    if (e.defaultPrevented) return;
    var n = e.target; while (n && !(n.tagName && n.tagName.toLowerCase() === 'summary')) n = n.parentNode;
    if (!n || !n.parentNode || !n.parentNode.tagName || n.parentNode.tagName.toLowerCase() !== 'details') return;
    var d = n.parentNode; if (d.hasAttribute('open')) d.removeAttribute('open'); else d.setAttribute('open', '');
    try { d.dispatchEvent(new Event('toggle')); } catch (x) {}
  });
  setTimeout(function(){
    var ms = document.getElementsByTagName('meta');
    for (var i = 0; i < ms.length; i++) {
      var he = ms[i].getAttribute('http-equiv'); if (!he || he.toLowerCase() !== 'refresh') continue;
      var ns = false, an = ms[i].parentNode; while (an && an.nodeType === 1) { if (an.localName === 'noscript') { ns = true; break; } an = an.parentNode; } if (ns) continue;   /* <noscript> content does not apply while scripts run */
      var c = ms[i].getAttribute('content') || '', m = /^\s*(\d+)\s*(?:[;,]\s*(?:url\s*=\s*)?['"]?([^'"]*)['"]?)?/i.exec(c); if (!m) continue;
      var delay = parseInt(m[1], 10) || 0, target = m[2] ? m[2] : location.href;
      if (delay > 30) continue;
      setTimeout(function(t){ return function(){ location.href = t; }; }(target), delay * 1000);
      break;
    }
  }, 0);

})();
