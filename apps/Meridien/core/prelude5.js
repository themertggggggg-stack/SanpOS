// ===================== prelude5: forms (named access, validation), attribute reflection, DOMParser, history/location, popover, ElementInternals, IndexedDB, misc =====================
(function(){
'use strict';
var D = __dom, P = __P, g = globalThis;
function def(o, k, v){ Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false }); }
function later(f){ setTimeout(f, 0); }
function T(e){ return e && e.nodeType === 1 ? String(e.tagName || '').toLowerCase() : ''; }
var DE = g.DOMException;
// property on the shared element prototype that only means something for some tags: other elements keep plain data properties
function tprop(name, tags, getter, setter, ro){
  var old = Object.getOwnPropertyDescriptor(P, name); if (old && old.configurable === false) return;
  var re = tags === null ? null : new RegExp('^(' + tags + ')$');
  Object.defineProperty(P, name, { configurable: true, enumerable: true,
    get: function(){ var t = T(this); if (re && !re.test(t)) return old && old.get ? old.get.call(this) : (old && 'value' in old ? old.value : undefined); return getter.call(this, t); },
    set: function(v){ var t = T(this); if (re && !re.test(t)) { if (old && old.set) { old.set.call(this, v); return; } Object.defineProperty(this, name, { value: v, writable: true, configurable: true, enumerable: true }); return; } if (setter) setter.call(this, v, t); else if (!ro) Object.defineProperty(this, name, { value: v, writable: true, configurable: true, enumerable: true }); } });
}
function has(e, a){ return e.getAttribute(a) !== null; }

// ---------- attribute reflection ----------
var TAGS_FORMCTL = 'input|select|textarea|button|fieldset|output|object';
function refl(kind, name, attr, tags, opt){
  attr = attr || name.toLowerCase(); opt = opt || {};
  if (kind === 'str') tprop(name, tags, function(){ var v = this.getAttribute(attr); return v === null ? (opt.def !== undefined ? opt.def : '') : v; }, function(v){ this.setAttribute(attr, String(v)); });
  else if (kind === 'bool') tprop(name, tags, function(){ return has(this, attr); }, function(v){ if (v) this.setAttribute(attr, ''); else this.removeAttribute(attr); });
  else if (kind === 'int') tprop(name, tags, function(){ var v = parseInt(this.getAttribute(attr), 10); return isNaN(v) || (opt.min !== undefined && v < opt.min) ? (opt.def !== undefined ? opt.def : 0) : v; }, function(v){ this.setAttribute(attr, String(Math.trunc(+v) || 0)); });
  else if (kind === 'num') tprop(name, tags, function(){ var v = parseFloat(this.getAttribute(attr)); return isNaN(v) ? (opt.def !== undefined ? opt.def : 0) : v; }, function(v){ this.setAttribute(attr, String(+v)); });
  else if (kind === 'url') tprop(name, tags, function(){ var v = this.getAttribute(attr); if (v === null) return ''; try { return new URL(v, D.base()).href; } catch(e){ return v; } }, function(v){ this.setAttribute(attr, String(v)); });
  else if (kind === 'enum') tprop(name, tags, function(){ var v = this.getAttribute(attr); if (v === null) return opt.missing !== undefined ? opt.missing : opt.def; v = v.toLowerCase(); return opt.vals.indexOf(v) >= 0 ? v : (opt.invalid !== undefined ? opt.invalid : opt.def); }, function(v){ this.setAttribute(attr, String(v)); });
  else if (kind === 'nstr') tprop(name, tags, function(){ return this.getAttribute(attr); }, function(v){ if (v === null) this.removeAttribute(attr); else this.setAttribute(attr, String(v)); });
}
[['accessKey', 'accesskey'], ['autocapitalize'], ['inputMode', 'inputmode'], ['enterKeyHint', 'enterkeyhint'], ['nonce'], ['popover']].forEach(function(a){ refl(a[0] === 'popover' ? 'nstr' : 'str', a[0], a[1], null); });
refl('bool', 'autofocus', 'autofocus', null); refl('bool', 'inert', 'inert', null);
tprop('translate', null, function(){ var v = this.getAttribute('translate'); return !(v !== null && /^no$/i.test(v)); }, function(v){ this.setAttribute('translate', v ? 'yes' : 'no'); });
tprop('spellcheck', null, function(){ var v = this.getAttribute('spellcheck'); return v === null || v === '' || /^true$/i.test(v); }, function(v){ this.setAttribute('spellcheck', v ? 'true' : 'false'); });
tprop('draggable', null, function(){ var v = this.getAttribute('draggable'); return v !== null ? /^true$/i.test(v) : (T(this) === 'img' || (T(this) === 'a' && has(this, 'href'))); }, function(v){ this.setAttribute('draggable', v ? 'true' : 'false'); });
// ARIA reflection
['ActiveDescendant', 'Atomic', 'AutoComplete', 'Busy', 'Checked', 'ColCount', 'ColIndex', 'ColSpan', 'Controls', 'Current', 'DescribedBy', 'Details', 'Disabled', 'ErrorMessage', 'Expanded', 'FlowTo', 'HasPopup', 'Hidden', 'Invalid', 'KeyShortcuts', 'Label', 'LabelledBy', 'Level', 'Live', 'Modal', 'MultiLine', 'MultiSelectable', 'Orientation', 'Owns', 'Placeholder', 'PosInSet', 'Pressed', 'ReadOnly', 'Relevant', 'Required', 'RoleDescription', 'RowCount', 'RowIndex', 'RowSpan', 'Selected', 'SetSize', 'Sort', 'ValueMax', 'ValueMin', 'ValueNow', 'ValueText', 'BrailleLabel', 'BrailleRoleDescription'].forEach(function(n){
  var prop = 'aria' + n, attr = 'aria-' + n.toLowerCase(); if (n === 'ActiveDescendant' || n === 'LabelledBy' || n === 'DescribedBy' || n === 'ErrorMessage' || n === 'FlowTo' || n === 'Controls' || n === 'Details' || n === 'Owns') { /* element refs reflect as strings for our purposes */ }
  refl('nstr', prop, attr, null);
});
refl('nstr', 'role', 'role', null);
tprop('ariaLabelledByElements', null, function(){ var v = this.getAttribute('aria-labelledby'); return v ? v.split(/\s+/).map(function(i){ return document.getElementById(i); }).filter(Boolean) : null; }, null, true);
// <a>/<area>
refl('str', 'download', 'download', 'a|area'); refl('str', 'hreflang', 'hreflang', 'a|link'); refl('str', 'ping', 'ping', 'a|area'); refl('str', 'target', 'target', 'a|area|form|base'); refl('str', 'rel', 'rel', 'a|area|link'); refl('str', 'type', 'type', 'a|link|source|script|embed|object|style|ol|menu|button|input|select|textarea|output|fieldset', {});
refl('str', 'referrerPolicy', 'referrerpolicy', 'a|area|img|iframe|link|script');
// <img>
refl('str', 'srcset', 'srcset', 'img|source'); refl('str', 'sizes', 'sizes', 'img|source|link'); refl('str', 'useMap', 'usemap', 'img|object'); refl('bool', 'isMap', 'ismap', 'img');
refl('enum', 'loading', 'loading', 'img|iframe', { vals: ['lazy', 'eager'], def: 'eager' }); refl('enum', 'decoding', 'decoding', 'img', { vals: ['sync', 'async', 'auto'], def: 'auto' }); refl('enum', 'fetchPriority', 'fetchpriority', 'img|link|script|iframe', { vals: ['high', 'low', 'auto'], def: 'auto' });
tprop('crossOrigin', 'img|script|link|video|audio|source|track', function(){ var v = this.getAttribute('crossorigin'); return v === null ? null : (/^use-credentials$/i.test(v) ? 'use-credentials' : 'anonymous'); }, function(v){ if (v === null) this.removeAttribute('crossorigin'); else this.setAttribute('crossorigin', String(v)); });
tprop('currentSrc', 'img|video|audio', function(){ var v = this.getAttribute('src'); if (!v) return ''; try { return new URL(v, D.base()).href; } catch(e){ return v; } }, null, true);
tprop('decode', 'img', function(){ var self = this; return function(){ return Promise.resolve(); }; }, null, true);
tprop('align', null, function(){ return this.getAttribute('align') || ''; }, function(v){ this.setAttribute('align', String(v)); });
// <input>/<textarea>/<select>/<button>/<form>
refl('str', 'accept', 'accept', 'input'); refl('str', 'alt', 'alt', 'input|img|area'); refl('str', 'autocomplete', 'autocomplete', 'input|select|textarea|form'); refl('str', 'dirName', 'dirname', 'input|textarea');
refl('str', 'formAction', 'formaction', 'input|button'); refl('str', 'formEnctype', 'formenctype', 'input|button'); refl('str', 'formMethod', 'formmethod', 'input|button'); refl('bool', 'formNoValidate', 'formnovalidate', 'input|button'); refl('str', 'formTarget', 'formtarget', 'input|button');
refl('str', 'max', 'max', 'input|meter|progress'); refl('str', 'min', 'min', 'input|meter'); refl('str', 'step', 'step', 'input'); refl('str', 'pattern', 'pattern', 'input'); refl('str', 'placeholder', 'placeholder', 'input|textarea');
refl('int', 'maxLength', 'maxlength', 'input|textarea', { def: -1, min: 0 }); refl('int', 'minLength', 'minlength', 'input|textarea', { def: -1, min: 0 });
refl('bool', 'multiple', 'multiple', 'input|select'); refl('bool', 'readOnly', 'readonly', 'input|textarea'); refl('bool', 'required', 'required', 'input|select|textarea');
refl('int', 'size', 'size', 'input|select', { def: 0, min: 1 }); refl('int', 'rows', 'rows', 'textarea', { def: 2, min: 1 }); refl('int', 'cols', 'cols', 'textarea', { def: 20, min: 1 }); refl('enum', 'wrap', 'wrap', 'textarea', { vals: ['soft', 'hard', 'off'], def: 'soft' });
refl('str', 'capture', 'capture', 'input');
tprop('defaultValue', 'input|textarea|output', function(t){ return t === 'textarea' || t === 'output' ? String(this.textContent || '') : (this.getAttribute('value') || ''); }, function(v, t){ if (t === 'textarea' || t === 'output') this.textContent = String(v); else this.setAttribute('value', String(v)); });
tprop('defaultChecked', 'input', function(){ return has(this, 'checked'); }, function(v){ if (v) this.setAttribute('checked', ''); else this.removeAttribute('checked'); });
var indet = new WeakMap(); tprop('indeterminate', 'input', function(){ return !!indet.get(this); }, function(v){ indet.set(this, !!v); });
tprop('list', 'input', function(){ var id = this.getAttribute('list'); return id ? document.getElementById(id) : null; }, null, true);
tprop('labels', 'input|select|textarea|button|meter|progress|output', function(){ var self = this, id = this.id, all = Array.prototype.slice.call(document.querySelectorAll('label')); return all.filter(function(l){ var f = l.getAttribute('for'); if (f !== null) return f === id && id !== ''; return !!(l.querySelector && Array.prototype.indexOf.call(l.querySelectorAll('input,select,textarea,button,meter,progress,output'), self) === 0); }); }, null, true);
tprop('control', 'label', function(){ var f = this.getAttribute('for'); if (f !== null) return document.getElementById(f); return this.querySelector('input,select,textarea,button,meter,progress,output'); }, null, true);
// selection / value helpers
var selState = new WeakMap();
function sel(e){ var s = selState.get(e); if (!s) { var l = String(e.value || '').length; s = { s: l, e: l, d: 'none' }; selState.set(e, s); } return s; }
function clampSel(e, s){ var l = String(e.value || '').length; if (s.s > l) s.s = l; if (s.e > l) s.e = l; return s; }
tprop('selectionStart', 'input|textarea', function(){ return clampSel(this, sel(this)).s; }, function(v){ var s = sel(this); s.s = Math.max(0, +v | 0); if (s.e < s.s) s.e = s.s; });
tprop('selectionEnd', 'input|textarea', function(){ return clampSel(this, sel(this)).e; }, function(v){ var s = sel(this); s.e = Math.max(0, +v | 0); if (s.s > s.e) s.s = s.e; });
tprop('selectionDirection', 'input|textarea', function(){ return sel(this).d; }, function(v){ sel(this).d = String(v); });
tprop('textLength', 'textarea|input', function(){ return String(this.value || '').length; }, null, true);
var oldSSR = Object.getOwnPropertyDescriptor(P, 'setSelectionRange'), oldSelect = Object.getOwnPropertyDescriptor(P, 'select');
function selEvent(e){ try { e.dispatchEvent(new g.Event('select', { bubbles: true })); } catch(x){} }
def(P, 'setSelectionRange', function(a, b, d){ if (!/^(input|textarea)$/.test(T(this))) return oldSSR && oldSSR.value ? oldSSR.value.apply(this, arguments) : undefined; var s = sel(this); var l = String(this.value || '').length; s.s = Math.min(Math.max(0, a | 0), l); s.e = Math.min(Math.max(s.s, b | 0), l); s.d = d || 'none'; selEvent(this); });
def(P, 'select', function(){ if (!/^(input|textarea)$/.test(T(this))) return oldSelect && oldSelect.value ? oldSelect.value.apply(this, arguments) : undefined; var s = sel(this); s.s = 0; s.e = String(this.value || '').length; s.d = 'none'; selEvent(this); });
def(P, 'setRangeText', function(r, a, b, mode){ var s = sel(this), v = String(this.value || ''); if (a === undefined) { a = s.s; b = s.e; } var nv = v.slice(0, a) + r + v.slice(b); this.value = nv; mode = mode || 'preserve'; var end = a + r.length; if (mode === 'select') { s.s = a; s.e = end; } else if (mode === 'end') { s.s = s.e = end; } else if (mode === 'start') { s.s = s.e = a; } else { var d = r.length - (b - a); if (s.s > b) s.s += d; else if (s.s > a) s.s = a; if (s.e > b) s.e += d; else if (s.e > a) s.e = end; } });
// number / date value accessors
function parseDateVal(v, ty){ var m; if (ty === 'date' && (m = /^(\d{4,})-(\d\d)-(\d\d)$/.exec(v))) return Date.UTC(+m[1], +m[2] - 1, +m[3]); if (ty === 'datetime-local' && (m = /^(\d{4,})-(\d\d)-(\d\d)[T ](\d\d):(\d\d)(?::(\d\d)(?:\.(\d{1,3}))?)?$/.exec(v))) return Date.UTC(+m[1], +m[2] - 1, +m[3], +m[4], +m[5], +(m[6] || 0), +((m[7] || '0') + '00').slice(0, 3)); if (ty === 'time' && (m = /^(\d\d):(\d\d)(?::(\d\d)(?:\.(\d{1,3}))?)?$/.exec(v))) return ((+m[1] * 60 + +m[2]) * 60 + +(m[3] || 0)) * 1000 + +((m[4] || '0') + '00').slice(0, 3); if (ty === 'month' && (m = /^(\d{4,})-(\d\d)$/.exec(v))) return (+m[1] - 1970) * 12 + +m[2] - 1; if (ty === 'week' && (m = /^(\d{4,})-W(\d\d)$/.exec(v))) { var j = new Date(Date.UTC(+m[1], 0, 4)); var dow = (j.getUTCDay() + 6) % 7; return j.getTime() - dow * 864e5 + (+m[2] - 1) * 7 * 864e5; } return NaN; }
function fmtDateVal(n, ty){ function p(x, l){ x = String(x); while (x.length < (l || 2)) x = '0' + x; return x; } if (isNaN(n)) return ''; var d = new Date(n); if (ty === 'date') return p(d.getUTCFullYear(), 4) + '-' + p(d.getUTCMonth() + 1) + '-' + p(d.getUTCDate()); if (ty === 'datetime-local') return p(d.getUTCFullYear(), 4) + '-' + p(d.getUTCMonth() + 1) + '-' + p(d.getUTCDate()) + 'T' + p(d.getUTCHours()) + ':' + p(d.getUTCMinutes()); if (ty === 'time') return p(d.getUTCHours()) + ':' + p(d.getUTCMinutes()); if (ty === 'month') return p(1970 + Math.floor(n / 12), 4) + '-' + p(((n % 12) + 12) % 12 + 1); return ''; }
function itype(e){ return (e.getAttribute('type') || 'text').toLowerCase(); }
tprop('valueAsNumber', 'input', function(){ var ty = itype(this), v = String(this.value || ''); if (ty === 'number' || ty === 'range') { return v === '' || isNaN(+v) ? NaN : +v; } if (/^(date|datetime-local|time|month|week)$/.test(ty)) return parseDateVal(v, ty); return NaN; }, function(v){ var ty = itype(this); if (ty === 'number' || ty === 'range') this.value = isNaN(v) ? '' : String(v); else if (/^(date|datetime-local|time|month|week)$/.test(ty)) this.value = fmtDateVal(+v, ty); else throw new DE("Failed to set the 'valueAsNumber' property on 'HTMLInputElement': This input element does not support Number values.", 'InvalidStateError'); });
tprop('valueAsDate', 'input', function(){ var ty = itype(this); if (!/^(date|time|month|week)$/.test(ty)) return null; var n = parseDateVal(String(this.value || ''), ty); if (isNaN(n)) return null; return new Date(ty === 'month' ? Date.UTC(1970, n, 1) : n); }, function(v){ var ty = itype(this); if (v === null) { this.value = ''; return; } this.value = fmtDateVal(ty === 'month' ? (v.getUTCFullYear() - 1970) * 12 + v.getUTCMonth() : v.getTime(), ty); });
function stepBy(e, n, dir){ var ty = itype(e); var st = parseFloat(e.getAttribute('step')); if (isNaN(st) || st <= 0) st = ty === 'range' || ty === 'number' ? 1 : (ty === 'time' ? 60 : 1); var cur = e.valueAsNumber; if (isNaN(cur)) cur = 0; var mx = parseFloat(e.getAttribute('max')), mn = parseFloat(e.getAttribute('min')); var nv = cur + dir * (n === undefined ? 1 : n) * st; if (!isNaN(mx) && nv > mx) nv = mx; if (!isNaN(mn) && nv < mn) nv = mn; e.valueAsNumber = nv; }
def(P, 'stepUp', function(n){ stepBy(this, n, 1); }); def(P, 'stepDown', function(n){ stepBy(this, n, -1); });
def(P, 'showPicker', function(){});
// files
var filesStore = new WeakMap();
tprop('files', 'input', function(){ if (itype(this) !== 'file') return null; var f = filesStore.get(this); if (!f) { f = new g.FileList([]); filesStore.set(this, f); } return f; }, function(v){ if (v instanceof g.FileList) filesStore.set(this, v); });
g.__setFiles = function(el, arr){ filesStore.set(el, new g.FileList(arr)); };
// <form>
refl('str', 'acceptCharset', 'accept-charset', 'form'); refl('str', 'enctype', 'enctype', 'form'); refl('bool', 'noValidate', 'novalidate', 'form');
tprop('encoding', 'form', function(){ return this.getAttribute('enctype') || 'application/x-www-form-urlencoded'; }, function(v){ this.setAttribute('enctype', String(v)); });
tprop('method', 'form', function(){ var v = (this.getAttribute('method') || 'get').toLowerCase(); return v === 'post' || v === 'dialog' ? v : 'get'; }, function(v){ this.setAttribute('method', String(v)); });
tprop('action', 'form', function(){ var v = this.getAttribute('action'); if (v === null || v === '') return D.base(); try { return new URL(v, D.base()).href; } catch(e){ return v; } }, function(v){ this.setAttribute('action', String(v)); });
// <option>, <label>, <script>, <link>, <iframe>, media, table, misc
refl('str', 'label', 'label', 'option|optgroup|track|menu'); refl('bool', 'async', 'async', 'script'); refl('bool', 'defer', 'defer', 'script'); refl('bool', 'noModule', 'nomodule', 'script'); refl('str', 'integrity', 'integrity', 'script|link');
refl('str', 'as', 'as', 'link'); refl('str', 'media', 'media', 'link|source|style'); refl('str', 'imageSrcset', 'imagesrcset', 'link'); refl('bool', 'disabled', 'disabled', 'link|style|input|select|textarea|button|fieldset|optgroup|option');
refl('str', 'allow', 'allow', 'iframe'); refl('bool', 'allowFullscreen', 'allowfullscreen', 'iframe'); refl('str', 'srcdoc', 'srcdoc', 'iframe');
refl('bool', 'autoplay', 'autoplay', 'audio|video'); refl('bool', 'controls', 'controls', 'audio|video'); refl('bool', 'loop', 'loop', 'audio|video'); refl('bool', 'defaultMuted', 'muted', 'audio|video'); refl('enum', 'preload', 'preload', 'audio|video', { vals: ['none', 'metadata', 'auto'], def: 'metadata' }); refl('url', 'poster', 'poster', 'video'); refl('bool', 'playsInline', 'playsinline', 'video');
refl('int', 'colSpan', 'colspan', 'td|th', { def: 1, min: 1 }); refl('int', 'rowSpan', 'rowspan', 'td|th', { def: 1, min: 1 }); refl('int', 'span', 'span', 'col|colgroup', { def: 1, min: 1 }); refl('str', 'headers', 'headers', 'td|th'); refl('str', 'scope', 'scope', 'th'); refl('str', 'abbr', 'abbr', 'td|th');
refl('int', 'start', 'start', 'ol', { def: 1 }); refl('bool', 'reversed', 'reversed', 'ol'); refl('str', 'cite', 'cite', 'blockquote|q|ins|del'); refl('str', 'dateTime', 'datetime', 'time|ins|del'); refl('str', 'httpEquiv', 'http-equiv', 'meta'); refl('str', 'content', 'content', 'meta');
refl('num', 'low', 'low', 'meter'); refl('num', 'high', 'high', 'meter'); refl('num', 'optimum', 'optimum', 'meter');
refl('str', 'htmlFor_', 'for', 'output');
refl('str', 'charset', 'charset', 'meta|script|a|link'); refl('str', 'coords', 'coords', 'area|a'); refl('str', 'shape', 'shape', 'area|a');
tprop('hidden', null, function(){ var v = this.getAttribute('hidden'); return v !== null; }, function(v){ if (v) this.setAttribute('hidden', v === 'until-found' ? 'until-found' : ''); else this.removeAttribute('hidden'); });
tprop('part', null, function(){ var self = this; return { toString: function(){ return self.getAttribute('part') || ''; }, add: function(t){ var c = (self.getAttribute('part') || '').split(/\s+/).filter(Boolean); if (c.indexOf(t) < 0) c.push(t); self.setAttribute('part', c.join(' ')); }, contains: function(t){ return (self.getAttribute('part') || '').split(/\s+/).indexOf(t) >= 0; }, remove: function(t){ self.setAttribute('part', (self.getAttribute('part') || '').split(/\s+/).filter(function(x){ return x && x !== t; }).join(' ')); }, get length(){ return (self.getAttribute('part') || '').split(/\s+/).filter(Boolean).length; } }; }, null, true);
tprop('baseURI', null, function(){ return D.base(); }, null, true);
tprop('scrollIntoViewIfNeeded', null, function(){ return function(){}; }, null, true);
// media element state (no playback engine): enough for players that poll
var mstate = new WeakMap();
function ms(e){ var s = mstate.get(e); if (!s) { s = { paused: true, ct: 0, vol: 1, muted: has(e, 'muted'), rate: 1, ended: false }; mstate.set(e, s); } return s; }
var MEDIA = 'audio|video';
tprop('paused', MEDIA, function(){ return ms(this).paused; }, null, true); tprop('ended', MEDIA, function(){ return ms(this).ended; }, null, true);
tprop('currentTime', MEDIA, function(){ return ms(this).ct; }, function(v){ ms(this).ct = +v || 0; var e = this; later(function(){ e.dispatchEvent(new g.Event('seeking')); e.dispatchEvent(new g.Event('seeked')); e.dispatchEvent(new g.Event('timeupdate')); }); });
tprop('duration', MEDIA, function(){ return NaN; }, null, true); tprop('readyState', MEDIA, function(){ return 0; }, null, true); tprop('networkState', MEDIA, function(){ return has(this, 'src') ? 2 : 0; }, null, true);
tprop('volume', MEDIA, function(){ return ms(this).vol; }, function(v){ ms(this).vol = Math.min(1, Math.max(0, +v)); var e = this; later(function(){ e.dispatchEvent(new g.Event('volumechange')); }); });
tprop('muted', MEDIA, function(){ return ms(this).muted; }, function(v){ ms(this).muted = !!v; var e = this; later(function(){ e.dispatchEvent(new g.Event('volumechange')); }); });
tprop('playbackRate', MEDIA, function(){ return ms(this).rate; }, function(v){ ms(this).rate = +v; }); tprop('defaultPlaybackRate', MEDIA, function(){ return 1; }, null, true);
tprop('buffered', MEDIA, function(){ return { length: 0, start: function(){ throw new DE('Index out of range', 'IndexSizeError'); }, end: function(){ throw new DE('Index out of range', 'IndexSizeError'); } }; }, null, true);
tprop('seekable', MEDIA, function(){ return { length: 0 }; }, null, true); tprop('played', MEDIA, function(){ return { length: 0 }; }, null, true); tprop('seeking', MEDIA, function(){ return false; }, null, true);
tprop('error', MEDIA, function(){ return null; }, null, true); tprop('textTracks', MEDIA, function(){ return []; }, null, true); tprop('audioTracks', MEDIA, function(){ return []; }, null, true);
tprop('videoWidth', 'video', function(){ return 0; }, null, true); tprop('videoHeight', 'video', function(){ return 0; }, null, true);
tprop('srcObject', MEDIA, function(){ return ms(this).so || null; }, function(v){ ms(this).so = v; });
def(P, 'canPlayType', function(t){ return /mp4|webm|ogg|mpeg|wav|aac|opus|flac|mp3/i.test(String(t)) ? 'maybe' : ''; });
['play', 'pause', 'load'].forEach(function(n){ var old = Object.getOwnPropertyDescriptor(P, n); var ov = old && old.value; def(P, n, function(){ if (!/^(audio|video)$/.test(T(this))) return ov ? ov.apply(this, arguments) : undefined; var s = ms(this), e = this; if (n === 'play') { var was = s.paused; s.paused = false; if (was) later(function(){ e.dispatchEvent(new g.Event('play')); }); return Promise.reject(new DE('The play() request was interrupted because the media could not be loaded.', 'NotSupportedError')); } if (n === 'pause') { var wasp = s.paused; s.paused = true; if (!wasp) later(function(){ e.dispatchEvent(new g.Event('pause')); }); return; } s.paused = true; s.ct = 0; later(function(){ e.dispatchEvent(new g.Event('emptied')); }); }); });
def(P, 'fastSeek', function(t){ this.currentTime = t; }); def(P, 'captureStream', function(){ return {}; });
tprop('disablePictureInPicture', 'video', function(){ return has(this, 'disablepictureinpicture'); }, function(v){ if (v) this.setAttribute('disablepictureinpicture', ''); else this.removeAttribute('disablepictureinpicture'); });
})();
// ===================== part 2: named access, validity, DOMParser, history, popover, ElementInternals, IndexedDB =====================
(function(){
'use strict';
var D = __dom, P = __P, g = globalThis;
var DE = g.DOMException;
function def(o, k, v){ Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false }); }
function T(e){ try { return e && e.nodeType === 1 ? String(e.tagName || '').toLowerCase() : ''; } catch(x){ return ''; } }
function later(f){ setTimeout(f, 0); }

// ---------- named access on <form> and document (proxy in the prototype chain; misses only) ----------
function formNamed(f, k){ var c = f.elements, i; for (i = 0; i < c.length; i++) { var n = c[i]; if (n.id === k || n.getAttribute('name') === k) return n; } var im = f.querySelectorAll('img[name="' + k + '"],img[id="' + k + '"]'); return im.length ? im[0] : undefined; }
var mid = new Proxy(Object.create(Object.getPrototypeOf(P)), { get: function(t, k, r){ var v = Reflect.get(t, k, r); if (v !== undefined || typeof k !== 'string') return v; if (T(r) === 'form') { try { return formNamed(r, k); } catch(e){} } return v; } });
Object.setPrototypeOf(P, mid);
var dmid = new Proxy(Object.create(Object.getPrototypeOf(document)), { get: function(t, k, r){ var v = Reflect.get(t, k, r); if (v !== undefined || typeof k !== 'string' || k === '' || k.charAt(0) === '_') return v; try { var e = document.querySelectorAll('form[name="' + k + '"],img[name="' + k + '"],embed[name="' + k + '"],object[name="' + k + '"],iframe[name="' + k + '"]'); if (e.length) return e[0]; } catch(x){} return v; } });
Object.setPrototypeOf(document, dmid);
var fdesc = Object.getOwnPropertyDescriptor(document, 'forms') || Object.getOwnPropertyDescriptor(Object.getPrototypeOf(document), 'forms');
(function(){ var holder = Object.prototype.hasOwnProperty.call(document, 'forms') ? document : null; if (!holder || !fdesc || !fdesc.get) return; var og = fdesc.get; Object.defineProperty(document, 'forms', { configurable: true, enumerable: true, get: function(){ var a = Array.prototype.slice.call(og.call(this)); a.item = function(i){ return a[i] || null; }; a.namedItem = function(n){ return a.filter(function(f){ return f.id === n || f.getAttribute('name') === n; })[0] || null; }; a.forEach(function(f){ var n = f.getAttribute('name') || f.id; if (n && !(n in a)) a[n] = f; }); return a; } }); })();

// ---------- validity ----------
var custom = new WeakMap();
function itype(e){ return (e.getAttribute('type') || 'text').toLowerCase(); }
var CTL = /^(input|select|textarea|button|fieldset|output|object)$/;
function valFor(e){ return String(e.value === undefined || e.value === null ? '' : e.value); }
function candidate(e){ var t = T(e); if (!CTL.test(t)) return false; if (t === 'fieldset' || t === 'output' || t === 'object') return false; if (e.hasAttribute && e.hasAttribute('disabled')) return false; if (t === 'button') return itype(e) === 'submit' && false; if (t === 'input' && /^(hidden|reset|button|image)$/.test(itype(e))) return false; if (t === 'input' && /^(?:readonly)$/.test('')) return false; var p = e.parentNode; while (p && p.nodeType === 1) { if (T(p) === 'fieldset' && p.hasAttribute('disabled')) { var lg = p.querySelector('legend'); if (!(lg && lg.contains(e))) return false; } if (T(p) === 'datalist') return false; p = p.parentNode; } return true; }
function Validity(e){ this._e = e; }
function vcalc(e){
  var t = T(e), ty = t === 'input' ? itype(e) : t, v = valFor(e), s = { valueMissing: false, typeMismatch: false, patternMismatch: false, tooLong: false, tooShort: false, rangeUnderflow: false, rangeOverflow: false, stepMismatch: false, badInput: false, customError: false };
  var c = custom.get(e) || ''; s.customError = c !== '';
  if (candidate(e)) {
    var req = e.hasAttribute('required');
    if (req) { if (t === 'input' && (ty === 'checkbox')) s.valueMissing = !e.checked; else if (t === 'input' && ty === 'radio') { var nm = e.getAttribute('name'); var grp = nm ? Array.prototype.slice.call((e.form || document).querySelectorAll('input[type=radio][name="' + nm + '"]')) : [e]; s.valueMissing = !grp.some(function(r){ return r.checked; }); } else if (t === 'select') { var sel = e.selectedOptions; s.valueMissing = !(sel && sel.length && (e.multiple || sel[0].value !== '' || e.size > 1 && false)) ; if (!e.multiple && e.selectedIndex === 0 && e.options[0] && e.options[0].value === '' && e.options[0].parentNode === e) s.valueMissing = true; } else if (t === 'input' && ty === 'file') s.valueMissing = !(e.files && e.files.length); else if (!e.hasAttribute('readonly')) s.valueMissing = v === ''; }
    if (t === 'input' || t === 'textarea') {
      if (v !== '') {
        if (t === 'input') {
          if (ty === 'email') { var parts = e.hasAttribute('multiple') ? v.split(',').map(function(x){ return x.trim(); }) : [v]; s.typeMismatch = !parts.every(function(x){ return /^[a-zA-Z0-9.!#$%&'*+\/=?^_`{|}~-]+@[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?(?:\.[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?)*$/.test(x); }); }
          else if (ty === 'url') { s.typeMismatch = !/^[a-zA-Z][a-zA-Z0-9+.-]*:\/\/?[^\s]+$|^[a-zA-Z][a-zA-Z0-9+.-]*:[^\s]+$/.test(v); }
          else if (ty === 'number' || ty === 'range') { if (isNaN(+v) || !/^-?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?$/.test(v)) s.badInput = true; }
          var pat = e.getAttribute('pattern'); if (pat !== null && /^(text|search|tel|url|email|password)$/.test(ty)) { try { s.patternMismatch = !new RegExp('^(?:' + pat + ')$', 'u').test(v); } catch(x){} }
          if (/^(number|range|date|datetime-local|time|month|week)$/.test(ty) && !s.badInput) { var n = e.valueAsNumber, mx = e.getAttribute('max'), mn = e.getAttribute('min'); function pv(x){ if (x === null) return NaN; if (ty === 'number' || ty === 'range') return parseFloat(x); var old = e.value; var sv = x; var tmp = document.createElement('input'); tmp.type = ty; tmp.value = sv; return tmp.valueAsNumber; } if (!isNaN(n)) { var a = pv(mn), b = pv(mx); if (!isNaN(a) && n < a) s.rangeUnderflow = true; if (!isNaN(b) && n > b) s.rangeOverflow = true; var st = e.getAttribute('step'); if ((ty === 'number' || ty === 'range') && st !== 'any') { var step = parseFloat(st); if (isNaN(step) || step <= 0) step = 1; var base = isNaN(a) ? (parseFloat(e.getAttribute('value')) || 0) : a; var q = (n - base) / step; if (Math.abs(q - Math.round(q)) > 1e-7) s.stepMismatch = true; } } else if (/^(date|datetime-local|time|month|week)$/.test(ty)) s.badInput = true; }
        }
        var ml = parseInt(e.getAttribute('maxlength'), 10), nl = parseInt(e.getAttribute('minlength'), 10);
        // tooLong/tooShort only trigger after user edits per spec; we flag against the current value when not programmatic default
        if (!isNaN(nl) && v.length < nl && v.length > 0) s.tooShort = true;
        if (!isNaN(ml) && v.length > ml) s.tooLong = true;
      }
    }
  }
  s.valid = !(s.valueMissing || s.typeMismatch || s.patternMismatch || s.tooLong || s.tooShort || s.rangeUnderflow || s.rangeOverflow || s.stepMismatch || s.badInput || s.customError);
  return s;
}
['valueMissing', 'typeMismatch', 'patternMismatch', 'tooLong', 'tooShort', 'rangeUnderflow', 'rangeOverflow', 'stepMismatch', 'badInput', 'customError', 'valid'].forEach(function(k){ Object.defineProperty(Validity.prototype, k, { get: function(){ return vcalc(this._e)[k]; }, enumerable: true, configurable: true }); });
g.ValidityState = Validity;
var vstore = new WeakMap();
function tprop(name, tags, getter, setter){ var re = new RegExp('^(' + tags + ')$'); var old = Object.getOwnPropertyDescriptor(P, name); if (old && old.configurable === false) return; Object.defineProperty(P, name, { configurable: true, enumerable: true, get: function(){ if (!re.test(T(this))) return old && old.get ? old.get.call(this) : undefined; return getter.call(this); }, set: function(v){ if (!re.test(T(this))) { if (old && old.set) old.set.call(this, v); else Object.defineProperty(this, name, { value: v, writable: true, configurable: true, enumerable: true }); return; } if (setter) setter.call(this, v); } }); }
tprop('validity', 'input|select|textarea|button|fieldset|output|object', function(){ var v = vstore.get(this); if (!v) { v = new Validity(this); vstore.set(this, v); } return v; });
tprop('willValidate', 'input|select|textarea|button|fieldset|output|object', function(){ return candidate(this); });
var MSG = { valueMissing: 'Please fill out this field.', typeMismatch: 'Please enter a valid value.', patternMismatch: 'Please match the requested format.', tooLong: 'Please shorten this text.', tooShort: 'Please lengthen this text.', rangeUnderflow: 'Value must be greater than or equal to the minimum.', rangeOverflow: 'Value must be less than or equal to the maximum.', stepMismatch: 'Please enter a valid value.', badInput: 'Please enter a valid value.' };
tprop('validationMessage', 'input|select|textarea|button|fieldset|output|object', function(){ if (!candidate(this)) return ''; var c = custom.get(this); if (c) return c; var s = vcalc(this); for (var k in MSG) if (s[k]) return MSG[k]; return ''; });
var P_set = function(name, fn){ var old = Object.getOwnPropertyDescriptor(P, name); var ov = old && old.value; def(P, name, function(){ var t = T(this); if (CTL.test(t) || (name === 'checkValidity' || name === 'reportValidity') && t === 'form') return fn.apply(this, arguments); return ov ? ov.apply(this, arguments) : undefined; }); };
P_set('setCustomValidity', function(m){ custom.set(this, String(m)); });
function formList(f){ return Array.prototype.slice.call(f.elements); }
function checkOne(e){ if (!candidate(e)) return true; if (vcalc(e).valid) return true; var ev = new g.Event('invalid', { cancelable: true }); e.dispatchEvent(ev); return false; }
P_set('checkValidity', function(){ var t = T(this); if (t === 'form') { var ok = true; formList(this).forEach(function(c){ if (!checkOne(c)) ok = false; }); return ok; } if (t === 'fieldset') { var ok2 = true; Array.prototype.slice.call(this.querySelectorAll('input,select,textarea')).forEach(function(c){ if (!checkOne(c)) ok2 = false; }); return ok2; } return checkOne(this); });
P_set('reportValidity', function(){ var ok = this.checkValidity(); if (!ok) { var bad = (T(this) === 'form' ? formList(this) : [this]).filter(function(c){ return candidate(c) && !vcalc(c).valid; })[0]; if (bad && bad.focus) try { bad.focus(); } catch(x){} } return ok; });
// form.submit / requestSubmit with validation; reset restores defaults
var oldRS = Object.getOwnPropertyDescriptor(P, 'requestSubmit'), oldReset = Object.getOwnPropertyDescriptor(P, 'reset'), oldSubmit = Object.getOwnPropertyDescriptor(P, 'submit');
def(P, 'requestSubmit', function(sub){ if (T(this) !== 'form') return oldRS && oldRS.value && oldRS.value.apply(this, arguments); if (sub !== undefined && sub !== null) { if (!(sub && sub.nodeType === 1 && /^(input|button)$/.test(T(sub)) && /^(submit|image)$/.test((sub.getAttribute('type') || (T(sub) === 'button' ? 'submit' : '')).toLowerCase()) || false)) throw new TypeError("Failed to execute 'requestSubmit' on 'HTMLFormElement': The specified element is not a submit button."); if (sub.form !== this) throw new DE("The specified element is not owned by this form element.", 'NotFoundError'); }
  if (!this.hasAttribute('novalidate') && !(sub && sub.hasAttribute && sub.hasAttribute('formnovalidate'))) { if (!this.reportValidity()) return; }
  var ev = new g.SubmitEvent('submit', { bubbles: true, cancelable: true, submitter: sub || null }); this.dispatchEvent(ev); if (!ev.defaultPrevented) { if (this.method === 'dialog') { var d = this.closest('dialog'); if (d && d.close) d.close(sub && sub.value); } else oldSubmit.value.call(this); } });
def(P, 'reset', function(){ if (T(this) !== 'form') return oldReset && oldReset.value && oldReset.value.apply(this, arguments); var ev = new g.Event('reset', { bubbles: true, cancelable: true }); this.dispatchEvent(ev); if (ev.defaultPrevented) return; formList(this).forEach(function(c){ var t = T(c), ty = itype(c); if (t === 'input') { if (ty === 'checkbox' || ty === 'radio') c.checked = c.hasAttribute('checked'); else if (ty !== 'file') c.value = c.getAttribute('value') || ''; } else if (t === 'textarea') c.value = c.defaultValue; else if (t === 'select') { var os = c.options, any = false, i; for (i = 0; i < os.length; i++) { os[i].selected = os[i].hasAttribute('selected'); if (os[i].selected) any = true; } if (!any && !c.multiple && os.length) os[0].selected = true; } }); });
// default form-associated click behaviours: submit/reset buttons
if (!g.SubmitEvent) { g.SubmitEvent = function SubmitEvent(t, i){ var e = new g.Event(t, i); e.submitter = (i && i.submitter) || null; Object.setPrototypeOf(e, SubmitEvent.prototype); return e; }; g.SubmitEvent.prototype = Object.create(g.Event.prototype, { constructor: { value: g.SubmitEvent, configurable: true, writable: true } }); }

// ---------- DOMParser / XML ----------
function parseXML(s){
  var doc = document.implementation.createDocument(null, null, null), stack = [], cur = doc, re = /<!--([\s\S]*?)-->|<!\[CDATA\[([\s\S]*?)\]\]>|<\?([\s\S]*?)\?>|<!DOCTYPE[^>]*>|<\/([^\s>]+)\s*>|<([^\s\/>!?]+)((?:\s+[^\s=\/>]+(?:\s*=\s*(?:"[^"]*"|'[^']*'|[^\s>]+))?)*)\s*(\/?)>|([^<]+)/g, m, err = null;
  function ent(t){ return t.replace(/&(#x[0-9a-fA-F]+|#\d+|lt|gt|amp|quot|apos);/g, function(a, b){ if (b === 'lt') return '<'; if (b === 'gt') return '>'; if (b === 'amp') return '&'; if (b === 'quot') return '"'; if (b === 'apos') return "'"; return String.fromCodePoint(b.charAt(1) === 'x' ? parseInt(b.slice(2), 16) : parseInt(b.slice(1), 10)); }); }
  var nsStack = [{ xml: 'http://www.w3.org/XML/1998/namespace' }];
  while ((m = re.exec(s))) {
    if (m[1] !== undefined) cur.appendChild(doc.createComment(m[1]));
    else if (m[2] !== undefined) cur.appendChild(doc.createTextNode(m[2]));
    else if (m[3] !== undefined) { }
    else if (m[4] !== undefined) { var top = stack.pop(); if (!top || top.name !== m[4]) { err = "Opening and ending tag mismatch: " + (top ? top.name : '?') + " and " + m[4]; break; } nsStack.pop(); cur = top.parent; }
    else if (m[5] !== undefined) {
      var ns = Object.create(nsStack[nsStack.length - 1]), attrs = [], ar = /([^\s=\/>]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+)))?/g, am, rest = m[6] || '';
      while ((am = ar.exec(rest))) { var av = ent(am[2] !== undefined ? am[2] : am[3] !== undefined ? am[3] : am[4] || ''); if (am[1] === 'xmlns') ns[''] = av; else if (am[1].indexOf('xmlns:') === 0) ns[am[1].slice(6)] = av; attrs.push([am[1], av]); }
      var qn = m[5], pre = qn.indexOf(':') > 0 ? qn.slice(0, qn.indexOf(':')) : '', uri = pre ? ns[pre] : ns[''];
      var el = uri ? doc.createElementNS(uri, qn) : doc.createElement(qn);
      attrs.forEach(function(a){ try { el.setAttribute(a[0], a[1]); } catch(x){} });
      cur.appendChild(el); if (!m[7]) { stack.push({ name: qn, parent: cur }); nsStack.push(ns); cur = el; }
    } else if (m[8] !== undefined) { if (cur === doc) { if (/\S/.test(m[8])) { err = 'Start tag expected, \'<\' not found'; break; } } else cur.appendChild(doc.createTextNode(ent(m[8]))); }
  }
  if (!err && stack.length) err = 'Premature end of data in tag ' + stack[stack.length - 1].name;
  if (!err && !doc.documentElement) err = 'Document is empty';
  if (err) { var e2 = document.implementation.createDocument(null, null, null); var pe = e2.createElementNS('http://www.mozilla.org/newlayout/xml/parsererror.xml', 'parsererror'); pe.textContent = 'XML Parsing Error: ' + err; e2.appendChild(pe); return e2; }
  return doc;
}
g.DOMParser = function DOMParser(){};
def(g.DOMParser.prototype, 'parseFromString', function(s, type){
  s = String(s); type = String(type);
  if (!/^(text\/html|text\/xml|application\/xml|application\/xhtml\+xml|image\/svg\+xml)$/.test(type)) throw new TypeError("Failed to execute 'parseFromString' on 'DOMParser': The provided value '" + type + "' is not a valid enum value of type DOMParserSupportedType.");
  if (type !== 'text/html') return parseXML(s);
  var d = document.implementation.createHTMLDocument('');
  var m = /<html[\s>]/i.test(s);
  if (m) { var hm = /<head[^>]*>([\s\S]*?)<\/head>/i.exec(s), bm = /<body[^>]*>([\s\S]*)<\/body>/i.exec(s) || /<body[^>]*>([\s\S]*)$/i.exec(s); d.head.innerHTML = hm ? hm[1] : ''; d.body.innerHTML = bm ? bm[1] : s.replace(/<head[\s\S]*?<\/head>/i, '').replace(/<\/?html[^>]*>/gi, ''); var tm = /<title[^>]*>([\s\S]*?)<\/title>/i.exec(s); if (tm) { var oldT = d.head.querySelector('title'); if (oldT) oldT.textContent = tm[1]; else d.title = tm[1]; } }
  else { var rest = s, hd = '', mm, hre = /^\s*(?:<title[^>]*>[\s\S]*?<\/title>|<style[^>]*>[\s\S]*?<\/style>|<(?:meta|link|base)\b[^>]*>)/i; while ((mm = hre.exec(rest))) { hd += mm[0]; rest = rest.slice(mm[0].length); } var tt = /<title[^>]*>([\s\S]*?)<\/title>/i.exec(hd); d.head.innerHTML = hd.replace(/<title[^>]*>[\s\S]*?<\/title>/i, ''); if (tt) d.title = tt[1]; d.body.innerHTML = rest; }
  return d;
});
// ---------- document.implementation ----------
var implDesc = Object.getOwnPropertyDescriptor(document, 'implementation');
function newDoc(){ var d = new (function Document(){})(); Object.setPrototypeOf(d, Object.getPrototypeOf(document)); return d; }
function mkDoc(kind, title){
  var root = document.createElement('div'); // detached container supplies the element factory + query machinery
  var d = Object.create(Object.getPrototypeOf(document)); var h = null, b = null, de = null;
  function mk(t){ return document.createElement(t); }
  var holder = mk('div');
  d.nodeType = 9; d.nodeName = '#document'; d.contentType = kind === 'html' ? 'text/html' : 'application/xml'; d.characterSet = 'UTF-8'; d.compatMode = 'CSS1Compat'; d.defaultView = null; d.URL = d.documentURI = 'about:blank'; d.readyState = 'complete'; d.cookie = ''; d.hidden = true;
  d._root = holder; d.ownerDocument = null; d.parentNode = null; d.isConnected = true;
  var kids = [];
  Object.defineProperty(d, 'childNodes', { get: function(){ return kids.slice(); } });
  Object.defineProperty(d, 'children', { get: function(){ return kids.filter(function(k){ return k.nodeType === 1; }); } });
  Object.defineProperty(d, 'firstChild', { get: function(){ return kids[0] || null; } }); Object.defineProperty(d, 'lastChild', { get: function(){ return kids[kids.length - 1] || null; } });
  Object.defineProperty(d, 'documentElement', { get: function(){ return kids.filter(function(k){ return k.nodeType === 1; })[0] || null; } });
  d.appendChild = function(n){ kids.push(n); holder.appendChild(n); return n; }; d.removeChild = function(n){ var i = kids.indexOf(n); if (i >= 0) kids.splice(i, 1); if (n.parentNode === holder) holder.removeChild(n); return n; };
  d.insertBefore = function(n, r){ var i = r ? kids.indexOf(r) : -1; if (i < 0) kids.push(n); else kids.splice(i, 0, n); holder.appendChild(n); return n; };
  ['createElement', 'createTextNode', 'createComment', 'createDocumentFragment', 'createElementNS', 'createEvent', 'createRange', 'createTreeWalker', 'createNodeIterator', 'createAttribute', 'createCDATASection', 'createProcessingInstruction'].forEach(function(n){ if (typeof document[n] === 'function') d[n] = function(){ return document[n].apply(document, arguments); }; });
  d.importNode = function(n, deep){ return n.cloneNode(deep); }; d.adoptNode = function(n){ if (n.parentNode) n.parentNode.removeChild(n); return n; };
  d.getElementById = function(i){ for (var k = 0; k < kids.length; k++) { if (kids[k].nodeType !== 1) continue; if (kids[k].id === i) return kids[k]; var r = kids[k].querySelector('[id="' + String(i).replace(/"/g, '\\"') + '"]'); if (r) return r; } return null; };
  function qs(sel, all){ var out = []; kids.forEach(function(k){ if (k.nodeType !== 1) return; try { if (k.matches && k.matches(sel)) out.push(k); } catch(e){ throw e; } var r = k.querySelectorAll(sel); for (var i = 0; i < r.length; i++) out.push(r[i]); }); return all ? out : (out[0] || null); }
  d.querySelector = function(s){ return qs(s, false); }; d.querySelectorAll = function(s){ return qs(s, true); };
  d.getElementsByTagName = function(t){ t = String(t); var all = qs('*', true); return t === '*' ? all : all.filter(function(e){ return e.tagName.toLowerCase() === t.toLowerCase() || e.tagName === t; }); };
  d.getElementsByClassName = function(c){ return qs('.' + String(c).split(/\s+/).join('.'), true); }; d.getElementsByName = function(n){ return qs('[name="' + n + '"]', true); };
  d.getElementsByTagNameNS = function(ns, t){ return d.getElementsByTagName(t); };
  d.contains = function(n){ return kids.some(function(k){ return k === n || (k.contains && k.contains(n)); }); };
  Object.defineProperty(d, 'textContent', { get: function(){ return null; } });
  d.addEventListener = EventTarget.prototype.addEventListener; d.removeEventListener = EventTarget.prototype.removeEventListener; d.dispatchEvent = EventTarget.prototype.dispatchEvent;
  d.implementation = document.implementation; d.createDocument = null;
  d.cloneNode = function(){ return mkDoc(kind); };
  d.getSelection = function(){ return null; }; d.hasFocus = function(){ return false; }; d.write = d.writeln = d.open = d.close = function(){ };
  d.serialize_ = function(){ return kids.map(function(k){ return k.outerHTML || (k.nodeType === 8 ? '<!--' + k.data + '-->' : ''); }).join(''); };
  if (kind === 'html') {
    var de2 = mk('html'), hd = mk('head'), bd = mk('body'); de2.appendChild(hd); de2.appendChild(bd); d.appendChild(de2);
    Object.defineProperty(d, 'head', { get: function(){ return hd; } }); Object.defineProperty(d, 'body', { get: function(){ return bd; }, set: function(v){ de2.replaceChild(v, bd); bd = v; } });
    Object.defineProperty(d, 'title', { get: function(){ var t = hd.querySelector('title'); return t ? t.textContent.replace(/\s+/g, ' ').trim() : ''; }, set: function(v){ var t = hd.querySelector('title'); if (!t) { t = mk('title'); hd.appendChild(t); } t.textContent = String(v); } });
    ['forms', 'images', 'links', 'scripts'].forEach(function(n, i){ var sels = ['form', 'img', 'a[href],area[href]', 'script']; Object.defineProperty(d, n, { get: function(){ return qs(sels[i], true); } }); });
    if (title !== undefined) d.title = title;
    d.documentElement.__doc = d;
  }
  d.doctype = null;
  return d;
}
Object.defineProperty(document, 'implementation', { configurable: true, enumerable: true, get: function(){ return { createHTMLDocument: function(t){ return mkDoc('html', t === undefined ? '' : String(t)); }, createDocument: function(ns, q, dt){ var d = mkDoc('xml'); if (q) { var e = ns ? d.createElementNS(ns, q) : d.createElement(q); d.appendChild(e); } return d; }, createDocumentType: function(n, p, s){ return { nodeType: 10, name: n, publicId: p || '', systemId: s || '', nodeName: n }; }, hasFeature: function(){ return true; } }; } });
g.__parseXML = parseXML;
// XMLSerializer for documents/elements, with xml namespaces
g.XMLSerializer = function XMLSerializer(){};
def(g.XMLSerializer.prototype, 'serializeToString', function(n){ if (n && n.nodeType === 9) return n.serialize_ ? n.serialize_() : (n.documentElement ? n.documentElement.outerHTML : ''); if (n && n.nodeType === 3) return String(n.data).replace(/&/g, '&amp;').replace(/</g, '&lt;'); if (n && n.nodeType === 8) return '<!--' + n.data + '-->'; return n.outerHTML; });

// ---------- history / location ----------
var hist = { entries: [{ url: null, state: null }], idx: 0 }, hs = 'auto';
function curUrl(){ return D.base(); }
hist.entries[0].url = curUrl();
function parseU(u){ try { return new URL(u, curUrl()); } catch(e){ throw new DE("Failed to execute 'pushState' on 'History': A history state object with URL '" + u + "' cannot be created in a document with origin '" + (location.origin || 'null') + "'.", 'SecurityError'); } }
function sameOrigin(a){ var b = new URL(curUrl()); return a.origin === b.origin || a.protocol === 'file:' && b.protocol === 'file:' || a.protocol === 'about:' ; }
var applyUrl = function(url){ var r = String(url); try { location.__set(r); } catch(e){} var q = /^([a-z]+:)\/\/([^\/?#:]*)(?::(\d+))?([^?#]*)(\?[^#]*)?(#.*)?/i.exec(r); if (q) { try { location.pathname = q[4] || '/'; location.search = q[5] || ''; location.hash = q[6] || ''; } catch(e){} } };
var hobj = {};
function sclone(s){ if (s === undefined || s === null) return s === undefined ? null : s; try { return g.structuredClone(s); } catch(e){ throw new DE('The history state could not be cloned.', 'DataCloneError'); } }
def(hobj, 'pushState', function(s, t, u){ var st = sclone(s), url = null; if (u !== undefined && u !== null && u !== '') { var pu = parseU(String(u)); if (!sameOrigin(pu)) throw new DE("Failed to execute 'pushState' on 'History': A history state object with URL '" + pu.href + "' cannot be created in a document with origin '" + (location.origin || 'null') + "' and URL '" + curUrl() + "'.", 'SecurityError'); url = pu.href; } hist.entries.length = hist.idx + 1; hist.entries.push({ url: url || curUrl(), state: st }); hist.idx++; if (url) applyUrl(url); });
def(hobj, 'replaceState', function(s, t, u){ var st = sclone(s), url = null; if (u !== undefined && u !== null && u !== '') { var pu = parseU(String(u)); if (!sameOrigin(pu)) throw new DE("Failed to execute 'replaceState' on 'History': cannot be created in a document with a different origin.", 'SecurityError'); url = pu.href; } hist.entries[hist.idx] = { url: url || hist.entries[hist.idx].url, state: st }; if (url) applyUrl(url); });
function traverse(delta){ var ni = hist.idx + delta; if (!delta || ni < 0 || ni >= hist.entries.length) return; setTimeout(function(){ var prev = hist.entries[hist.idx]; hist.idx = ni; var e = hist.entries[ni]; var oldU = prev.url; applyUrl(e.url); var ev = new g.Event('popstate'); ev.state = e.state; g.dispatchEvent(ev); try { if (oldU !== e.url && oldU.split('#')[0] === e.url.split('#')[0]) { var hv = new g.Event('hashchange'); hv.oldURL = oldU; hv.newURL = e.url; g.dispatchEvent(hv); } } catch(x){} }, 0); }
def(hobj, 'back', function(){ traverse(-1); }); def(hobj, 'forward', function(){ traverse(1); }); def(hobj, 'go', function(n){ traverse(n | 0); });
Object.defineProperty(hobj, 'length', { get: function(){ return hist.entries.length; }, enumerable: true, configurable: true });
Object.defineProperty(hobj, 'state', { get: function(){ var s = hist.entries[hist.idx].state; return s === undefined ? null : s; }, enumerable: true, configurable: true });
Object.defineProperty(hobj, 'scrollRestoration', { get: function(){ return hs; }, set: function(v){ if (v === 'auto' || v === 'manual') hs = v; }, enumerable: true, configurable: true });
Object.defineProperty(hobj, Symbol.toStringTag, { value: 'History' });
g.History = function History(){ throw new TypeError('Illegal constructor'); }; g.History.prototype = hobj;
g.history = hobj;
// fragment navigation fires hashchange + creates entries
(function(){ var hv = location.hash || ''; Object.defineProperty(location, 'hash', { configurable: true, enumerable: true, get: function(){ return hv === '#' ? '' : hv; }, set: function(v){ var old = curUrl(); var h = String(v); if (h && h.charAt(0) !== '#') h = '#' + h; if (h === '#') h = ''; var nu = old.split('#')[0] + h; if (nu === old) { return; } hist.entries.length = hist.idx + 1; hist.entries.push({ url: nu, state: null }); hist.idx++; hv = h; try { location.__set(nu); } catch(e){} setTimeout(function(){ var ev = new g.Event('hashchange'); ev.oldURL = old; ev.newURL = nu; g.dispatchEvent(ev); }, 0); } }); var oapply = applyUrl; applyUrl = function(url){ var q = /(#.*)?$/.exec(String(url)); hv = q && q[1] || ''; try { location.__set(String(url)); } catch(e){} var m = /^([a-z]+:)\/\/([^\/?#:]*)(?::(\d+))?([^?#]*)(\?[^#]*)?/i.exec(String(url)); if (m) { try { location.pathname = m[4] || '/'; location.search = m[5] || ''; } catch(e){} } }; })();

// ---------- popover API ----------
var popOpen = [];
function popType(e){ var v = e.getAttribute('popover'); if (v === null) return null; v = v.toLowerCase(); return v === 'manual' ? 'manual' : (v === 'hint' ? 'hint' : 'auto'); }
function popFire(e, type, o){ var ev = new (g.ToggleEvent || g.Event)(type, { bubbles: false, cancelable: type === 'beforetoggle', oldState: o.o, newState: o.n }); try { ev.oldState = o.o; ev.newState = o.n; } catch(x){} e.dispatchEvent(ev); return ev; }
var invokers = new WeakMap();
function showPop(e, src){ if (popType(e) === null) throw new DE("Failed to execute 'showPopover' on 'HTMLElement': The element does not have a 'popover' attribute.", 'NotSupportedError'); if (popOpen.indexOf(e) >= 0) throw new DE("Failed to execute 'showPopover' on 'HTMLElement': The element is already showing.", 'InvalidStateError'); if (!e.isConnected) throw new DE("Failed to execute 'showPopover' on 'HTMLElement': Invalid on disconnected popovers.", 'InvalidStateError'); var b = popFire(e, 'beforetoggle', { o: 'closed', n: 'open' }); if (b.defaultPrevented) return; if (popType(e) === 'auto') popOpen.slice().forEach(function(o){ if (popType(o) === 'auto' && !o.contains(e) && !e.contains(o)) hidePop(o, true); }); popOpen.push(e); e.setAttribute('data-mer-popover-open', ''); invokers.set(e, src || null); popFire(e, 'toggle', { o: 'closed', n: 'open' }); if (src && src.setAttribute) try { src.setAttribute('aria-expanded', 'true'); } catch(x){} }
function hidePop(e, fromShow){ var i = popOpen.indexOf(e); if (i < 0) return; popOpen.splice(i, 1); popOpen.slice().forEach(function(o){ if (e.contains(o) && o !== e) hidePop(o); }); popFire(e, 'beforetoggle', { o: 'open', n: 'closed' }); e.removeAttribute('data-mer-popover-open'); popFire(e, 'toggle', { o: 'open', n: 'closed' }); var s = invokers.get(e); if (s && s.setAttribute) try { s.setAttribute('aria-expanded', 'false'); } catch(x){} }
def(P, 'showPopover', function(o){ showPop(this, o && o.source); }); def(P, 'hidePopover', function(){ if (popType(this) === null) throw new DE("Failed to execute 'hidePopover' on 'HTMLElement': The element does not have a 'popover' attribute.", 'NotSupportedError'); if (popOpen.indexOf(this) < 0) throw new DE("Failed to execute 'hidePopover' on 'HTMLElement': The element is not showing.", 'InvalidStateError'); hidePop(this); });
def(P, 'togglePopover', function(f){ var open = popOpen.indexOf(this) >= 0; if (f === undefined ? open : !f) { if (open) hidePop(this); return false; } if (!open) showPop(this); return true; });
// :popover-open selector support through attribute
document.addEventListener('click', function(ev){ var t = ev.target; var inv = t && t.closest && t.closest('[popovertarget]'); if (inv && !inv.disabled) { var tg = document.getElementById(inv.getAttribute('popovertarget')); if (tg && popType(tg) !== null) { var act = (inv.getAttribute('popovertargetaction') || 'toggle').toLowerCase(); var op = popOpen.indexOf(tg) >= 0; if (act === 'show' && !op) showPop(tg, inv); else if (act === 'hide' && op) hidePop(tg); else if (act === 'toggle') { if (op) hidePop(tg); else showPop(tg, inv); } } }
  // light dismiss
  for (var i = popOpen.length - 1; i >= 0; i--) { var p = popOpen[i]; if (popType(p) === 'auto' && !p.contains(t) && !(inv && document.getElementById(inv.getAttribute('popovertarget')) === p)) hidePop(p); } });
document.addEventListener('keydown', function(ev){ if (ev.key === 'Escape') { for (var i = popOpen.length - 1; i >= 0; i--) if (popType(popOpen[i]) !== 'manual') { hidePop(popOpen[i]); break; } } });

// ---------- custom element internals / form-associated ----------
var intern = new WeakMap();
function Internals(host){ this._h = host; this._v = ''; this._st = null; this._msg = ''; this._flags = {}; this._states = new Set(); this._role = null; }
Object.defineProperties(Internals.prototype, {
  shadowRoot: { get: function(){ return this._h.shadowRoot || null; } }, form: { get: function(){ return this._h.closest ? this._h.closest('form') : null; } },
  labels: { get: function(){ return this._h.labels || []; } }, willValidate: { get: function(){ return !this._h.hasAttribute('disabled'); } },
  validity: { get: function(){ var f = this._flags, self = this; var o = {}; ['valueMissing', 'typeMismatch', 'patternMismatch', 'tooLong', 'tooShort', 'rangeUnderflow', 'rangeOverflow', 'stepMismatch', 'badInput', 'customError'].forEach(function(k){ o[k] = !!f[k]; }); o.valid = !Object.keys(f).some(function(k){ return f[k]; }); return o; } },
  validationMessage: { get: function(){ return this._msg; } }, states: { get: function(){ var s = this._states, h = this._h; var o = { add: function(k){ s.add(k); h.setAttribute('data-mer-state-' + k, ''); return o; }, delete: function(k){ h.removeAttribute('data-mer-state-' + k); return s.delete(k); }, has: function(k){ return s.has(k); }, clear: function(){ s.forEach(function(k){ h.removeAttribute('data-mer-state-' + k); }); s.clear(); }, forEach: function(f){ s.forEach(f); }, get size(){ return s.size; }, values: function(){ return s.values(); }, keys: function(){ return s.values(); }, entries: function(){ return s.entries(); } }; o[Symbol.iterator] = function(){ return s.values(); }; return o; } },
  role: { get: function(){ return this._role; }, set: function(v){ this._role = v; } }
});
def(Internals.prototype, 'setFormValue', function(v, st){ this._v = v; this._st = st === undefined ? v : st; });
def(Internals.prototype, 'setValidity', function(f, m, anchor){ this._flags = f && typeof f === 'object' ? Object.assign({}, f) : {}; this._msg = Object.keys(this._flags).some(function(k){ return this._flags[k]; }, this) ? String(m || '') : ''; });
def(Internals.prototype, 'checkValidity', function(){ var ok = this.validity.valid; if (!ok) this._h.dispatchEvent(new g.Event('invalid', { cancelable: true })); return ok; });
def(Internals.prototype, 'reportValidity', function(){ return this.checkValidity(); });
g.ElementInternals = Internals;
def(P, 'attachInternals', function(){ if (intern.has(this)) throw new DE("Failed to execute 'attachInternals' on 'HTMLElement': ElementInternals for the specified element was already attached.", 'NotSupportedError'); var i = new Internals(this); intern.set(this, i); return i; });
g.__internalsOf = function(e){ return intern.get(e); };
// form-associated custom elements contribute to FormData
var oFD = g.FormData;
if (oFD && oFD.prototype) { var oa = oFD.prototype; var orig = g.FormData; g.FormData = function FormData(form){ var fd = new orig(form); if (form && T(form) === 'form') { var els = form.querySelectorAll('*'); for (var i = 0; i < els.length; i++) { var c = els[i], I = intern.get(c); if (I && c.constructor && c.constructor.formAssociated && !c.hasAttribute('disabled')) { var nm = c.getAttribute('name'); if (nm && I._st !== null && I._st !== undefined) { if (I._st instanceof g.FormData || I._st && typeof I._st.entries === 'function' && !(I._st instanceof g.Blob)) { I._st.forEach(function(v, k){ fd.append(k, v); }); } else fd.append(nm, I._st); } } } } return fd; }; g.FormData.prototype = orig.prototype; }

// ---------- IndexedDB (in-memory) ----------
(function(){
  var dbs = {};
  function ET(o){ if (Object.getPrototypeOf(o) === Object.prototype) Object.setPrototypeOf(o, EventTarget.prototype); return o; }
  function Req(src, tx){ var r = ET({}); r.result = undefined; r.error = null; r.source = src || null; r.transaction = tx || null; r.readyState = 'pending'; r.onsuccess = null; r.onerror = null; return r; }
  function fire(r, type, extra){ var ev = new g.Event(type, { bubbles: type === 'error', cancelable: type === 'error' }); ev.target; Object.defineProperty(ev, 'target', { value: r, configurable: true }); Object.defineProperty(ev, 'currentTarget', { value: r, configurable: true }); if (extra) for (var k in extra) ev[k] = extra[k]; r.dispatchEvent(ev); return ev; }
  function cmp(a, b){ function ty(x){ return typeof x === 'number' ? 1 : x instanceof Date ? 2 : typeof x === 'string' ? 3 : Array.isArray(x) ? 5 : 4; } var ta = ty(a), tb = ty(b); if (ta !== tb) return ta < tb ? -1 : 1; if (ta === 5) { for (var i = 0; i < Math.min(a.length, b.length); i++) { var c = cmp(a[i], b[i]); if (c) return c; } return a.length - b.length < 0 ? -1 : a.length > b.length ? 1 : 0; } if (ta === 2) { a = +a; b = +b; } return a < b ? -1 : a > b ? 1 : 0; }
  function validKey(k){ return typeof k === 'number' && !isNaN(k) || typeof k === 'string' || k instanceof Date || Array.isArray(k) && k.every(validKey); }
  function getPath(o, p){ if (Array.isArray(p)) return p.map(function(x){ return getPath(o, x); }); if (p === '') return o; var parts = p.split('.'); for (var i = 0; i < parts.length; i++) { if (o === undefined || o === null) return undefined; o = o[parts[i]]; } return o; }
  function setPath(o, p, v){ var parts = p.split('.'); for (var i = 0; i < parts.length - 1; i++) { if (typeof o[parts[i]] !== 'object' || o[parts[i]] === null) o[parts[i]] = {}; o = o[parts[i]]; } o[parts[parts.length - 1]] = v; }
  function KeyRange(lo, hi, lo_o, hi_o){ this.lower = lo; this.upper = hi; this.lowerOpen = !!lo_o; this.upperOpen = !!hi_o; }
  KeyRange.prototype.includes = function(k){ if (this.lower !== undefined) { var c = cmp(k, this.lower); if (c < 0 || (c === 0 && this.lowerOpen)) return false; } if (this.upper !== undefined) { var d = cmp(k, this.upper); if (d > 0 || (d === 0 && this.upperOpen)) return false; } return true; };
  KeyRange.only = function(v){ if (!validKey(v)) throw new DE('The parameter is not a valid key.', 'DataError'); return new KeyRange(v, v, false, false); }; KeyRange.lowerBound = function(v, o){ return new KeyRange(v, undefined, o, true); }; KeyRange.upperBound = function(v, o){ return new KeyRange(undefined, v, true, o); }; KeyRange.bound = function(l, u, lo, uo){ if (cmp(l, u) > 0) throw new DE('The lower key is greater than the upper key.', 'DataError'); return new KeyRange(l, u, lo, uo); };
  g.IDBKeyRange = KeyRange;
  function toRange(q){ if (q === undefined || q === null) return null; if (q instanceof KeyRange) return q; if (!validKey(q)) throw new DE('The parameter is not a valid key.', 'DataError'); return KeyRange.only(q); }
  function Store(db, tx, meta){ this._m = meta; this.transaction = tx; this._tx = tx; this.name = meta.name; this.keyPath = meta.keyPath; this.autoIncrement = meta.autoInc; }
  function rows(m, range, dir){ var r = m.rows.filter(function(x){ return !range || range.includes(x.k); }); r.sort(function(a, b){ return cmp(a.k, b.k) * (dir === 'prev' || dir === 'prevunique' ? -1 : 1); }); return r; }
  function enq(tx, src, fn){ var r = Req(src, tx); tx._pending++; tx._queue.push(function(){ try { var res = fn(); r.result = res; r.readyState = 'done'; fire(r, 'success'); } catch(e){ r.error = e; r.readyState = 'done'; var ev = fire(r, 'error'); if (!ev.defaultPrevented) { tx._abort(e); } } tx._pending--; }); tx._schedule(); return r; }
  function keyFor(m, v, key){ if (m.keyPath !== null && m.keyPath !== undefined) { if (key !== undefined) throw new DE('The object store uses in-line keys and the key parameter was provided.', 'DataError'); var k = getPath(v, m.keyPath); if (k === undefined) { if (!m.autoInc) throw new DE('Evaluating the object store\'s key path did not yield a value.', 'DataError'); k = ++m.gen; setPath(v, m.keyPath, k); } else if (m.autoInc && typeof k === 'number' && k > m.gen) m.gen = Math.floor(k); if (!validKey(k)) throw new DE('The key is not valid.', 'DataError'); return k; } if (key === undefined) { if (!m.autoInc) throw new DE('The object store uses out-of-line keys and has no key generator and the key parameter was not provided.', 'DataError'); return ++m.gen; } if (!validKey(key)) throw new DE('The parameter is not a valid key.', 'DataError'); if (m.autoInc && typeof key === 'number' && key > m.gen) m.gen = Math.floor(key); return key; }
  function idxKeys(ix, v){ var k = getPath(v, ix.keyPath); if (k === undefined || (Array.isArray(ix.keyPath) ? false : !validKey(k) && !(ix.multi && Array.isArray(k)))) return []; if (ix.multi && Array.isArray(k)) return k.filter(validKey); return validKey(k) ? [k] : []; }
  function writeRow(m, k, v, noOver){ var i; for (i = 0; i < m.rows.length; i++) if (cmp(m.rows[i].k, k) === 0) break; if (i < m.rows.length) { if (noOver) throw new DE('Unable to add key: a record with the given key already exists.', 'ConstraintError'); } Object.keys(m.indexes).forEach(function(n){ var ix = m.indexes[n]; if (ix.unique) { idxKeys(ix, v).forEach(function(ik){ m.rows.forEach(function(r, j){ if (j !== i && cmp(r.k, k) !== 0 && idxKeys(ix, r.v).some(function(x){ return cmp(x, ik) === 0; })) throw new DE('Unable to add key: unique index constraint violated.', 'ConstraintError'); }); }); } }); var row = { k: k, v: g.structuredClone(v) }; if (i < m.rows.length) m.rows[i] = row; else m.rows.push(row); return k; }
  function Cursor(req, src, list, dir, keyOnly, store){ this._r = req; this.source = src; this._l = list; this._i = -1; this.direction = dir; this._ko = keyOnly; this._st = store; }
  function curStep(c){ c._i++; var row = c._l[c._i]; if (!row) { c._r.result = null; return; } c._r.result = c; Object.defineProperty(c, 'key', { value: row.ik !== undefined ? row.ik : row.k, configurable: true }); Object.defineProperty(c, 'primaryKey', { value: row.k, configurable: true }); if (!c._ko) Object.defineProperty(c, 'value', { value: g.structuredClone(row.v), configurable: true }); }
  Cursor.prototype.continue = function(k){ var c = this, r = c._r, tx = c._st._tx; if (k !== undefined) while (c._i + 1 < c._l.length && cmp((c._l[c._i + 1].ik !== undefined ? c._l[c._i + 1].ik : c._l[c._i + 1].k), k) < 0) c._i++; tx._pending++; tx._queue.push(function(){ curStep(c); fire(r, 'success'); tx._pending--; }); tx._schedule(); };
  Cursor.prototype.advance = function(n){ var c = this; c._i += n - 1; c.continue(); };
  Cursor.prototype.update = function(v){ var c = this, m = c._st._m; return enq(c._st._tx, c, function(){ var k = c._l[c._i].k; var kk = m.keyPath !== null ? getPath(v, m.keyPath) : k; if (cmp(kk, k) !== 0) throw new DE('The effective key of the updated value does not match the cursor key.', 'DataError'); return writeRow(m, k, v); }); };
  Cursor.prototype.delete = function(){ var c = this, m = c._st._m; return enq(c._st._tx, c, function(){ var k = c._l[c._i].k; m.rows = m.rows.filter(function(r){ return cmp(r.k, k) !== 0; }); }); };
  function openCursor(src, st, listFn, dir, ko, range){ var r = Req(src, st._tx); var c = new Cursor(r, src, [], dir, ko, st); st._tx._pending++; st._tx._queue.push(function(){ c._l = listFn(); curStep(c); fire(r, 'success'); st._tx._pending--; }); st._tx._schedule(); return r; }
  var SP = Store.prototype;
  function needWrite(s){ if (s._tx.mode === 'readonly') throw new DE('The transaction is read-only.', 'ReadOnlyError'); if (s._tx._done) throw new DE('The transaction has finished.', 'TransactionInactiveError'); if (s._m.deleted) throw new DE('The object store has been deleted.', 'InvalidStateError'); }
  SP.add = function(v, key){ needWrite(this); var s = this, m = this._m; var cv = g.structuredClone(v); var k = keyFor(m, cv, key); return enq(this._tx, this, function(){ return writeRow(m, k, cv, true); }); };
  SP.put = function(v, key){ needWrite(this); var s = this, m = this._m; var cv = g.structuredClone(v); var k = keyFor(m, cv, key); return enq(this._tx, this, function(){ return writeRow(m, k, cv, false); }); };
  SP.get = function(q){ var m = this._m, r = toRange(q); if (!r) throw new DE('The parameter is not a valid key.', 'DataError'); return enq(this._tx, this, function(){ var x = rows(m, r)[0]; return x ? g.structuredClone(x.v) : undefined; }); };
  SP.getKey = function(q){ var m = this._m, r = toRange(q); return enq(this._tx, this, function(){ var x = rows(m, r)[0]; return x ? x.k : undefined; }); };
  SP.getAll = function(q, n){ var m = this._m, r = toRange(q); return enq(this._tx, this, function(){ var l = rows(m, r); if (n) l = l.slice(0, n); return l.map(function(x){ return g.structuredClone(x.v); }); }); };
  SP.getAllKeys = function(q, n){ var m = this._m, r = toRange(q); return enq(this._tx, this, function(){ var l = rows(m, r); if (n) l = l.slice(0, n); return l.map(function(x){ return x.k; }); }); };
  SP.count = function(q){ var m = this._m, r = toRange(q); return enq(this._tx, this, function(){ return rows(m, r).length; }); };
  SP.delete = function(q){ needWrite(this); var m = this._m, r = toRange(q); return enq(this._tx, this, function(){ m.rows = m.rows.filter(function(x){ return !r.includes(x.k); }); }); };
  SP.clear = function(){ needWrite(this); var m = this._m; return enq(this._tx, this, function(){ m.rows = []; }); };
  SP.openCursor = function(q, dir){ var m = this._m; var rg = toRange(q); return openCursor(this, this, function(){ return rows(m, rg, dir || 'next'); }, dir || 'next', false); };
  SP.openKeyCursor = function(q, dir){ var m = this._m; var rg = toRange(q); return openCursor(this, this, function(){ return rows(m, rg, dir || 'next'); }, dir || 'next', true); };
  SP.createIndex = function(name, kp, o){ if (!this._tx._upgrade) throw new DE('The database is not running a version change transaction.', 'InvalidStateError'); var m = this._m; if (m.indexes[name]) throw new DE('An index with the specified name already exists.', 'ConstraintError'); o = o || {}; m.indexes[name] = { name: name, keyPath: kp, unique: !!o.unique, multi: !!o.multiEntry }; return new Index(this, m.indexes[name]); };
  SP.index = function(name){ var ix = this._m.indexes[name]; if (!ix) throw new DE('The specified index was not found.', 'NotFoundError'); return new Index(this, ix); };
  SP.deleteIndex = function(name){ delete this._m.indexes[name]; };
  Object.defineProperty(SP, 'indexNames', { get: function(){ var l = Object.keys(this._m.indexes); l.contains = function(x){ return l.indexOf(x) >= 0; }; l.item = function(i){ return l[i] || null; }; return l; } });
  function Index(st, ix){ this.objectStore = st; this._ix = ix; this.name = ix.name; this.keyPath = ix.keyPath; this.unique = ix.unique; this.multiEntry = ix.multi; this._st = st; }
  function ixRows(ix, m, range, dir){ var out = []; m.rows.forEach(function(r){ idxKeys(ix, r.v).forEach(function(k){ if (!range || range.includes(k)) out.push({ k: r.k, ik: k, v: r.v }); }); }); out.sort(function(a, b){ var c = cmp(a.ik, b.ik) || cmp(a.k, b.k); return dir === 'prev' ? -c : c; }); return out; }
  var XP = Index.prototype;
  XP.get = function(q){ var s = this._st, ix = this._ix, r = toRange(q); return enq(s._tx, this, function(){ var x = ixRows(ix, s._m, r)[0]; return x ? g.structuredClone(x.v) : undefined; }); };
  XP.getKey = function(q){ var s = this._st, ix = this._ix, r = toRange(q); return enq(s._tx, this, function(){ var x = ixRows(ix, s._m, r)[0]; return x ? x.k : undefined; }); };
  XP.getAll = function(q, n){ var s = this._st, ix = this._ix, r = toRange(q); return enq(s._tx, this, function(){ var l = ixRows(ix, s._m, r); if (n) l = l.slice(0, n); return l.map(function(x){ return g.structuredClone(x.v); }); }); };
  XP.getAllKeys = function(q, n){ var s = this._st, ix = this._ix, r = toRange(q); return enq(s._tx, this, function(){ var l = ixRows(ix, s._m, r); if (n) l = l.slice(0, n); return l.map(function(x){ return x.k; }); }); };
  XP.count = function(q){ var s = this._st, ix = this._ix, r = toRange(q); return enq(s._tx, this, function(){ return ixRows(ix, s._m, r).length; }); };
  XP.openCursor = function(q, dir){ var rg = toRange(q), self = this; return openCursor(this, this._st, function(){ return ixRows(self._ix, self._st._m, rg, dir || 'next'); }, dir || 'next', false); };
  XP.openKeyCursor = function(q, dir){ var rg = toRange(q), self = this; return openCursor(this, this._st, function(){ return ixRows(self._ix, self._st._m, rg, dir || 'next'); }, dir || 'next', true); };
  function Tx(db, names, mode, upgrade){ ET(this); this.db = db; this.mode = mode; this.error = null; this._names = names; this._pending = 0; this._queue = []; this._done = false; this._upgrade = !!upgrade; this._sched = false; this.oncomplete = null; this.onabort = null; this.onerror = null; this._stores = {}; this.durability = 'default'; }
  Tx.prototype._schedule = function(){ var t = this; if (t._sched) return; t._sched = true; setTimeout(function pump(){ var f = t._queue.shift(); if (f) { f(); setTimeout(pump, 0); return; } t._sched = false; if (!t._pending && !t._done) { t._done = true; if (t._upgrade) { t.db._upgrading = false; } t._complete && t._complete(); var ev = new g.Event('complete'); t.dispatchEvent(ev); } }, 0); };
  Tx.prototype._abort = function(e){ if (this._done) return; this._done = true; this._queue = []; this._pending = 0; this.error = e || null; if (this._snap) { this.db._m.stores = this._snap; this.db._m.version = this._snapv; } var ev = new g.Event('abort'); this.dispatchEvent(ev); if (this._onabort2) this._onabort2(); };
  Tx.prototype.abort = function(){ if (this._done) throw new DE('The transaction has already finished.', 'InvalidStateError'); this._abort(null); };
  Tx.prototype.commit = function(){ };
  Tx.prototype.objectStore = function(n){ var m = this.db._m.stores[n]; if (!m || (this._names && this._names.indexOf(n) < 0 && !this._upgrade)) throw new DE("The specified object store was not found.", 'NotFoundError'); if (!this._stores[n]) this._stores[n] = new Store(this.db, this, m); return this._stores[n]; };
  Object.defineProperty(Tx.prototype, 'objectStoreNames', { get: function(){ var t = this; var l = (t._names || Object.keys(t.db._m.stores)).slice(); l.contains = function(x){ return l.indexOf(x) >= 0; }; return l; } });
  function DB(m){ ET(this); this._m = m; this.name = m.name; this.version = m.version; this.onversionchange = null; this.onclose = null; this._closed = false; }
  Object.defineProperty(DB.prototype, 'objectStoreNames', { get: function(){ var l = Object.keys(this._m.stores).sort(); l.contains = function(x){ return l.indexOf(x) >= 0; }; l.item = function(i){ return l[i] || null; }; return l; } });
  DB.prototype.transaction = function(names, mode){ if (this._closed) throw new DE('The database connection is closing.', 'InvalidStateError'); names = typeof names === 'string' ? [names] : Array.prototype.slice.call(names); var self = this; names.forEach(function(n){ if (!self._m.stores[n]) throw new DE("One of the specified object stores was not found.", 'NotFoundError'); }); var t = new Tx(this, names, mode || 'readonly'); t._schedule(); return t; };
  DB.prototype.createObjectStore = function(name, o){ var t = this._upg; if (!t) throw new DE('The database is not running a version change transaction.', 'InvalidStateError'); if (this._m.stores[name]) throw new DE('An object store with the specified name already exists.', 'ConstraintError'); o = o || {}; if (o.autoIncrement && (o.keyPath === '' || Array.isArray(o.keyPath))) throw new DE('autoIncrement with that keyPath is invalid.', 'InvalidAccessError'); var m = { name: name, keyPath: o.keyPath === undefined ? null : o.keyPath, autoInc: !!o.autoIncrement, rows: [], gen: 0, indexes: {} }; this._m.stores[name] = m; return t.objectStore(name); };
  DB.prototype.deleteObjectStore = function(name){ if (!this._upg) throw new DE('The database is not running a version change transaction.', 'InvalidStateError'); if (!this._m.stores[name]) throw new DE('The specified object store was not found.', 'NotFoundError'); this._m.stores[name].deleted = true; delete this._m.stores[name]; };
  DB.prototype.close = function(){ this._closed = true; };
  function snap(m){ var o = {}; Object.keys(m.stores).forEach(function(k){ var s = m.stores[k]; o[k] = { name: s.name, keyPath: s.keyPath, autoInc: s.autoInc, gen: s.gen, rows: s.rows.map(function(r){ return { k: r.k, v: r.v }; }), indexes: Object.assign({}, s.indexes) }; }); return o; }
  Object.setPrototypeOf(Tx.prototype, EventTarget.prototype); Object.setPrototypeOf(DB.prototype, EventTarget.prototype);
  var F = {
    open: function(name, version){ name = String(name); if (version !== undefined && (!(version >= 1) || version > 9007199254740991)) throw new TypeError("Failed to execute 'open' on 'IDBFactory': The optional version provided must not be 0."); var req = Req(null, null); req.onupgradeneeded = null; req.onblocked = null;
      setTimeout(function(){ var m = dbs[name], isNew = !m; if (m && version !== undefined && version < m.version) { req.error = new DE('The requested version (' + version + ') is less than the existing version (' + m.version + ').', 'VersionError'); req.readyState = 'done'; fire(req, 'error'); return; }
        if (!m) { m = dbs[name] = { name: name, version: 0, stores: {} }; } var nv = version === undefined ? (isNew ? 1 : m.version) : version; var db = new DB(m);
        function opened(){ db.version = m.version; req.result = db; req.readyState = 'done'; fire(req, 'success'); }
        if (nv > m.version) { var oldv = m.version; var t = new Tx(db, null, 'versionchange', true); t._snap = snap(m); t._snapv = oldv; db._upg = t; req.transaction = t; req.result = db; m.version = nv; db.version = nv; t._onabort2 = function(){ db._upg = null; delete dbs[name] && 0; if (oldv === 0) delete dbs[name]; req.error = new DE('The upgrade transaction was aborted.', 'AbortError'); req.result = undefined; fire(req, 'error'); }; t._complete = function(){ db._upg = null; req.transaction = null; opened(); }; t._pending++; var ev = fire(req, 'upgradeneeded', { oldVersion: oldv, newVersion: nv }); t._pending--; t._schedule(); }
        else opened(); }, 0); return req; },
    deleteDatabase: function(name){ var req = Req(null, null); setTimeout(function(){ var old = dbs[String(name)]; delete dbs[String(name)]; req.result = undefined; req.readyState = 'done'; fire(req, 'success', { oldVersion: old ? old.version : 0, newVersion: null }); }, 0); return req; },
    databases: function(){ return Promise.resolve(Object.keys(dbs).map(function(k){ return { name: k, version: dbs[k].version }; })); },
    cmp: function(a, b){ if (!validKey(a) || !validKey(b)) throw new DE('The parameter is not a valid key.', 'DataError'); return cmp(a, b); }
  };
  g.indexedDB = F; g.IDBFactory = function IDBFactory(){}; g.IDBDatabase = DB; g.IDBTransaction = Tx; g.IDBObjectStore = Store; g.IDBIndex = Index; g.IDBCursor = Cursor; g.IDBRequest = function IDBRequest(){}; g.IDBOpenDBRequest = g.IDBRequest; g.IDBVersionChangeEvent = function IDBVersionChangeEvent(t, i){ var e = new g.Event(t, i); e.oldVersion = i && i.oldVersion || 0; e.newVersion = i && i.newVersion !== undefined ? i.newVersion : null; return e; };
})();
})();
// ===================== part 3: Intl.DateTimeFormat (parts, timeZone, locales), Date toLocale*, misc platform objects =====================
(function(){
'use strict';
var g = globalThis, DE = g.DOMException;
function def(o, k, v){ Object.defineProperty(o, k, { value: v, writable: true, configurable: true, enumerable: false }); }
var NAMES = {
  en: { mon: ['January','February','March','April','May','June','July','August','September','October','November','December'], day: ['Sunday','Monday','Tuesday','Wednesday','Thursday','Friday','Saturday'], am: 'AM', pm: 'PM' },
  de: { mon: ['Januar','Februar','März','April','Mai','Juni','Juli','August','September','Oktober','November','Dezember'], day: ['Sonntag','Montag','Dienstag','Mittwoch','Donnerstag','Freitag','Samstag'] },
  fr: { mon: ['janvier','février','mars','avril','mai','juin','juillet','août','septembre','octobre','novembre','décembre'], day: ['dimanche','lundi','mardi','mercredi','jeudi','vendredi','samedi'] },
  es: { mon: ['enero','febrero','marzo','abril','mayo','junio','julio','agosto','septiembre','octubre','noviembre','diciembre'], day: ['domingo','lunes','martes','miércoles','jueves','viernes','sábado'] },
  tr: { mon: ['Ocak','Şubat','Mart','Nisan','Mayıs','Haziran','Temmuz','Ağustos','Eylül','Ekim','Kasım','Aralık'], day: ['Pazar','Pazartesi','Salı','Çarşamba','Perşembe','Cuma','Cumartesi'] },
  it: { mon: ['gennaio','febbraio','marzo','aprile','maggio','giugno','luglio','agosto','settembre','ottobre','novembre','dicembre'], day: ['domenica','lunedì','martedì','mercoledì','giovedì','venerdì','sabato'] },
  pt: { mon: ['janeiro','fevereiro','março','abril','maio','junho','julho','agosto','setembro','outubro','novembro','dezembro'], day: ['domingo','segunda-feira','terça-feira','quarta-feira','quinta-feira','sexta-feira','sábado'] },
  nl: { mon: ['januari','februari','maart','april','mei','juni','juli','augustus','september','oktober','november','december'], day: ['zondag','maandag','dinsdag','woensdag','donderdag','vrijdag','zaterdag'] },
  ja: { mon: ['1月','2月','3月','4月','5月','6月','7月','8月','9月','10月','11月','12月'], day: ['日曜日','月曜日','火曜日','水曜日','木曜日','金曜日','土曜日'] }
};
// time zones: [std offset minutes, dst rule, std abbr, dst abbr]
var TZ = {
  'UTC': [0, 0, 'UTC', 'UTC'], 'GMT': [0, 0, 'GMT', 'GMT'], 'Etc/UTC': [0, 0, 'UTC', 'UTC'], 'Etc/GMT': [0, 0, 'GMT', 'GMT'],
  'America/New_York': [-300, 'us', 'EST', 'EDT'], 'America/Detroit': [-300, 'us', 'EST', 'EDT'], 'America/Toronto': [-300, 'us', 'EST', 'EDT'], 'America/Chicago': [-360, 'us', 'CST', 'CDT'], 'America/Mexico_City': [-360, 0, 'CST', 'CST'], 'America/Denver': [-420, 'us', 'MST', 'MDT'], 'America/Phoenix': [-420, 0, 'MST', 'MST'], 'America/Los_Angeles': [-480, 'us', 'PST', 'PDT'], 'America/Vancouver': [-480, 'us', 'PST', 'PDT'], 'America/Anchorage': [-540, 'us', 'AKST', 'AKDT'], 'Pacific/Honolulu': [-600, 0, 'HST', 'HST'], 'America/Sao_Paulo': [-180, 0, 'GMT-3', 'GMT-3'], 'America/Argentina/Buenos_Aires': [-180, 0, 'GMT-3', 'GMT-3'], 'America/Bogota': [-300, 0, 'GMT-5', 'GMT-5'], 'America/Halifax': [-240, 'us', 'AST', 'ADT'],
  'Europe/London': [0, 'eu', 'GMT', 'BST'], 'Europe/Dublin': [0, 'eu', 'GMT', 'IST'], 'Europe/Lisbon': [0, 'eu', 'WET', 'WEST'], 'Europe/Paris': [60, 'eu', 'CET', 'CEST'], 'Europe/Berlin': [60, 'eu', 'CET', 'CEST'], 'Europe/Madrid': [60, 'eu', 'CET', 'CEST'], 'Europe/Rome': [60, 'eu', 'CET', 'CEST'], 'Europe/Amsterdam': [60, 'eu', 'CET', 'CEST'], 'Europe/Brussels': [60, 'eu', 'CET', 'CEST'], 'Europe/Vienna': [60, 'eu', 'CET', 'CEST'], 'Europe/Zurich': [60, 'eu', 'CET', 'CEST'], 'Europe/Stockholm': [60, 'eu', 'CET', 'CEST'], 'Europe/Oslo': [60, 'eu', 'CET', 'CEST'], 'Europe/Copenhagen': [60, 'eu', 'CET', 'CEST'], 'Europe/Warsaw': [60, 'eu', 'CET', 'CEST'], 'Europe/Prague': [60, 'eu', 'CET', 'CEST'], 'Europe/Athens': [120, 'eu', 'EET', 'EEST'], 'Europe/Helsinki': [120, 'eu', 'EET', 'EEST'], 'Europe/Kiev': [120, 'eu', 'EET', 'EEST'], 'Europe/Kyiv': [120, 'eu', 'EET', 'EEST'], 'Europe/Istanbul': [180, 0, 'GMT+3', 'GMT+3'], 'Europe/Moscow': [180, 0, 'MSK', 'MSK'],
  'Asia/Istanbul': [180, 0, 'GMT+3', 'GMT+3'], 'Asia/Dubai': [240, 0, 'GMT+4', 'GMT+4'], 'Asia/Karachi': [300, 0, 'GMT+5', 'GMT+5'], 'Asia/Kolkata': [330, 0, 'GMT+5:30', 'GMT+5:30'], 'Asia/Calcutta': [330, 0, 'GMT+5:30', 'GMT+5:30'], 'Asia/Dhaka': [360, 0, 'GMT+6', 'GMT+6'], 'Asia/Bangkok': [420, 0, 'GMT+7', 'GMT+7'], 'Asia/Jakarta': [420, 0, 'GMT+7', 'GMT+7'], 'Asia/Shanghai': [480, 0, 'GMT+8', 'GMT+8'], 'Asia/Hong_Kong': [480, 0, 'GMT+8', 'GMT+8'], 'Asia/Singapore': [480, 0, 'GMT+8', 'GMT+8'], 'Asia/Taipei': [480, 0, 'GMT+8', 'GMT+8'], 'Asia/Seoul': [540, 0, 'GMT+9', 'GMT+9'], 'Asia/Tokyo': [540, 0, 'GMT+9', 'GMT+9'], 'Australia/Perth': [480, 0, 'GMT+8', 'GMT+8'], 'Australia/Brisbane': [600, 0, 'GMT+10', 'GMT+10'], 'Australia/Sydney': [600, 'au', 'GMT+10', 'GMT+11'], 'Australia/Melbourne': [600, 'au', 'GMT+10', 'GMT+11'], 'Pacific/Auckland': [720, 'nz', 'GMT+12', 'GMT+13'],
  'Africa/Cairo': [120, 0, 'GMT+2', 'GMT+2'], 'Africa/Johannesburg': [120, 0, 'GMT+2', 'GMT+2'], 'Africa/Lagos': [60, 0, 'GMT+1', 'GMT+1'], 'Africa/Nairobi': [180, 0, 'GMT+3', 'GMT+3']
};
var TZLC = {}; Object.keys(TZ).forEach(function(k){ TZLC[k.toLowerCase()] = k; });
function nthSun(y, m, n){ // n>0: nth Sunday of month, n<0: last Sunday; returns day of month
  if (n > 0) { var f = new Date(Date.UTC(y, m, 1)).getUTCDay(); return 1 + (7 - f) % 7 + (n - 1) * 7; } var l = new Date(Date.UTC(y, m + 1, 0)); return l.getUTCDate() - l.getUTCDay(); }
function isDst(z, ms){ var rule = z[1]; if (!rule) return false; var y = new Date(ms + z[0] * 60000).getUTCFullYear(), std = z[0] * 60000, a, b;
  if (rule === 'us') { a = Date.UTC(y, 2, nthSun(y, 2, 2), 2) - std; b = Date.UTC(y, 10, nthSun(y, 10, 1), 2) - (std + 3600000); return ms >= a && ms < b; }
  if (rule === 'eu') { a = Date.UTC(y, 2, nthSun(y, 2, -1), 1); b = Date.UTC(y, 9, nthSun(y, 9, -1), 1); return ms >= a && ms < b; }
  if (rule === 'au') { b = Date.UTC(y, 3, nthSun(y, 3, 1), 3) - (std + 3600000); a = Date.UTC(y, 9, nthSun(y, 9, 1), 2) - std; return ms < b || ms >= a; }
  if (rule === 'nz') { b = Date.UTC(y, 3, nthSun(y, 3, 1), 3) - (std + 3600000); a = Date.UTC(y, 8, nthSun(y, 8, -1), 2) - std; return ms < b || ms >= a; }
  return false; }
function resolveTz(t){ if (t === undefined) return 'UTC'; t = String(t); var k = TZLC[t.toLowerCase()]; if (k) return k; var m = /^([+-])(\d\d)(?::?(\d\d))?$/.exec(t); if (m) return t; throw new RangeError('Invalid time zone specified: ' + t); }
function tzOffset(tz, ms){ var m = /^([+-])(\d\d)(?::?(\d\d))?$/.exec(tz); if (m) return (m[1] === '-' ? -1 : 1) * (+m[2] * 60 + +(m[3] || 0)); var z = TZ[tz]; return z[0] + (isDst(z, ms) ? 60 : 0); }
function fields(ms, tz){ var off = tzOffset(tz, ms), d = new Date(ms + off * 60000); return { y: d.getUTCFullYear(), mo: d.getUTCMonth(), d: d.getUTCDate(), wd: d.getUTCDay(), h: d.getUTCHours(), mi: d.getUTCMinutes(), s: d.getUTCSeconds(), ms: d.getUTCMilliseconds(), off: off, dst: !/^[+-]/.test(tz) && isDst(TZ[tz], ms) }; }
function canon(l){ if (l === undefined) return 'en-US'; if (Array.isArray(l)) l = l[0]; if (l === undefined) return 'en-US'; l = String(l); if (!/^[A-Za-z]{2,3}([-_][A-Za-z0-9]+)*$/.test(l)) throw new RangeError('Incorrect locale information provided'); var p = l.replace(/_/g, '-').split('-'); p[0] = p[0].toLowerCase(); if (p[1] && p[1].length === 2) p[1] = p[1].toUpperCase(); return p.join('-'); }
function p2(x){ return (x < 10 ? '0' : '') + x; }
var STY = { full: 'full', long: 'long', medium: 'medium', short: 'short' };
function DateTimeFormat(l, o){ if (!(this instanceof DateTimeFormat)) return new DateTimeFormat(l, o); o = o === undefined ? {} : Object(o); this._l = canon(l); var lang = this._l.split('-')[0]; this._lang = NAMES[lang] ? lang : 'en';
  var r = {}; ['weekday', 'era', 'year', 'month', 'day', 'dayPeriod', 'hour', 'minute', 'second', 'fractionalSecondDigits', 'timeZoneName', 'hour12', 'hourCycle', 'dateStyle', 'timeStyle', 'calendar', 'numberingSystem'].forEach(function(k){ if (o[k] !== undefined) r[k] = o[k]; });
  this._tz = resolveTz(o.timeZone); var ds = r.dateStyle, ts = r.timeStyle;
  if ((ds || ts) && (r.weekday || r.year || r.month || r.day || r.hour || r.minute || r.second || r.timeZoneName)) throw new TypeError("Can't set option " + (r.weekday ? 'weekday' : r.year ? 'year' : r.month ? 'month' : r.day ? 'day' : r.hour ? 'hour' : r.minute ? 'minute' : 'second') + ' when ' + (ds ? 'dateStyle' : 'timeStyle') + ' is used');
  var f = {};
  if (ds) { if (ds === 'full') { f.weekday = 'long'; f.month = 'long'; f.day = 'numeric'; f.year = 'numeric'; } else if (ds === 'long') { f.month = 'long'; f.day = 'numeric'; f.year = 'numeric'; } else if (ds === 'medium') { f.month = 'short'; f.day = 'numeric'; f.year = 'numeric'; } else { f.month = 'numeric'; f.day = 'numeric'; f.year = '2-digit'; } }
  if (ts) { f.hour = 'numeric'; f.minute = '2-digit'; if (ts !== 'short') f.second = '2-digit'; if (ts === 'full') f.timeZoneName = 'long'; else if (ts === 'long') f.timeZoneName = 'short'; }
  if (!ds && !ts) { ['weekday', 'era', 'year', 'month', 'day', 'hour', 'minute', 'second', 'fractionalSecondDigits', 'timeZoneName', 'dayPeriod'].forEach(function(k){ if (r[k] !== undefined) f[k] = r[k]; }); if (!f.weekday && !f.year && !f.month && !f.day && !f.hour && !f.minute && !f.second && !f.fractionalSecondDigits && !f.dayPeriod) { f.year = 'numeric'; f.month = 'numeric'; f.day = 'numeric'; } if (f.hour && f.minute === undefined && false) {} }
  if (f.hour !== undefined && f.minute !== undefined && f.minute === 'numeric') f.minute = '2-digit'; if (f.second !== undefined && f.minute !== undefined && f.second === 'numeric') f.second = '2-digit';
  this._f = f; var h12 = r.hour12; var hc = r.hourCycle; if (h12 === undefined && hc === undefined) h12 = (this._lang === 'en' && !/-GB|-IE|-AU/.test(this._l) ? true : (/-AU/.test(this._l) ? true : false)); else if (h12 !== undefined) h12 = !!h12; else h12 = hc === 'h12' || hc === 'h11'; this._h12 = h12; this._hc = hc || (h12 ? 'h12' : 'h23'); this._cal = 'gregory'; this._ds = ds; this._ts = ts; }
function tzName(tz, fl, style, loc){ if (/^[+-]/.test(tz)) return 'GMT' + tz; var z = TZ[tz]; if (style === 'long') { var L = { 'UTC': 'Coordinated Universal Time', 'GMT': 'Greenwich Mean Time', 'America/New_York': ['Eastern Standard Time', 'Eastern Daylight Time'], 'America/Chicago': ['Central Standard Time', 'Central Daylight Time'], 'America/Denver': ['Mountain Standard Time', 'Mountain Daylight Time'], 'America/Los_Angeles': ['Pacific Standard Time', 'Pacific Daylight Time'], 'Europe/London': ['Greenwich Mean Time', 'British Summer Time'], 'Europe/Paris': ['Central European Standard Time', 'Central European Summer Time'], 'Europe/Berlin': ['Central European Standard Time', 'Central European Summer Time'], 'Asia/Tokyo': 'Japan Standard Time', 'Europe/Istanbul': 'GMT+03:00' }[tz]; if (L) return typeof L === 'string' ? L : L[fl.dst ? 1 : 0]; } var a = fl.dst ? z[3] : z[2]; if (loc !== 'en-US' && /^(EST|EDT|CST|CDT|MST|MDT|PST|PDT|AKST|AKDT|HST|AST|ADT)$/.test(a)) a = 'GMT' + (fl.off < 0 ? '-' : '+') + Math.floor(Math.abs(fl.off) / 60) + (fl.off % 60 ? ':' + p2(Math.abs(fl.off) % 60) : ''); return a; }
DateTimeFormat.prototype._parts = function(ms){ var f = this._f, fl = fields(ms, this._tz), N = NAMES[this._lang], lang = this._lang, loc = this._l, P = [];
  function lit(v){ if (P.length && P[P.length - 1].type === 'literal') P[P.length - 1].value += v; else P.push({ type: 'literal', value: v }); }
  function add(t, v){ P.push({ type: t, value: String(v) }); }
  var y = f.year ? (f.year === '2-digit' ? p2(fl.y % 100) : String(fl.y)) : null, m = null, mt = null, d = f.day ? (f.day === '2-digit' ? p2(fl.d) : String(fl.d)) : null;
  if (f.month) { if (f.month === 'long') mt = N.mon[fl.mo]; else if (f.month === 'short') mt = lang === 'en' ? N.mon[fl.mo].slice(0, 3) : (lang === 'ja' ? N.mon[fl.mo] : N.mon[fl.mo].slice(0, lang === 'de' && fl.mo > 1 && fl.mo !== 2 ? 3 : 3) + (lang === 'fr' || lang === 'de' ? '.' : '')); else if (f.month === 'narrow') mt = N.mon[fl.mo].charAt(0).toUpperCase(); else m = f.month === '2-digit' ? p2(fl.mo + 1) : String(fl.mo + 1); }
  var wd = f.weekday ? (f.weekday === 'long' ? N.day[fl.wd] : (f.weekday === 'short' ? (lang === 'ja' ? N.day[fl.wd].charAt(0) : N.day[fl.wd].slice(0, 3) + (lang === 'fr' || lang === 'de' ? '.' : '')) : N.day[fl.wd].charAt(0).toUpperCase())) : null;
  var hasDate = y || m || mt || d || wd;
  if (hasDate) {
    if (mt) { // textual month
      if (lang === 'en' && !/-GB|-AU|-IE|-NZ|-IN/.test(loc)) { if (wd) { add('weekday', wd); lit(', '); } add('month', mt); if (d) { lit(' '); add('day', d); } if (y) { lit(d ? ', ' : ' '); add('year', y); } }
      else if (lang === 'en') { if (wd) { add('weekday', wd); lit(f.month === 'long' && /-GB/.test(loc) ? ' ' : ', '); } if (d) { add('day', d); lit(' '); } add('month', mt); if (y) { lit(' '); add('year', y); } }
      else if (lang === 'de') { if (wd) { add('weekday', wd); lit(', '); } if (d) { add('day', d); lit('. '); } add('month', mt); if (y) { lit(' '); add('year', y); } }
      else if (lang === 'es' || lang === 'pt') { if (wd) { add('weekday', wd); lit(', '); } if (d) { add('day', d); lit(' de '); } add('month', mt); if (y) { lit(' de '); add('year', y); } }
      else if (lang === 'tr') { if (d) { add('day', d); lit(' '); } add('month', mt); if (y) { lit(' '); add('year', y); } if (wd) { lit(' '); add('weekday', wd); } }
      else if (lang === 'ja') { if (y) { add('year', y); lit('年'); } add('month', mt); if (d) { add('day', d); lit('日'); } if (wd) add('weekday', wd); }
      else { if (wd) { add('weekday', wd); lit(' '); } if (d) { add('day', d); lit(' '); } add('month', mt); if (y) { lit(' '); add('year', y); } }
    } else { // numeric
      var seq, sep = '/';
      if (lang === 'en' && !/-GB|-AU|-IE|-NZ|-IN/.test(loc)) seq = ['m', 'd', 'y']; else if (lang === 'ja') seq = ['y', 'm', 'd']; else seq = ['d', 'm', 'y'];
      if (lang === 'de' || lang === 'tr' || lang === 'ru') sep = '.'; else if (lang === 'nl') sep = '-';
      if (/^(en-GB|fr|es|it|pt|tr|en-AU|en-IE|en-NZ|en-IN)/.test(loc) || lang === 'fr' || lang === 'tr') { if (m && f.month === 'numeric') m = p2(fl.mo + 1); if (d && f.day === 'numeric') d = p2(fl.d); if (lang === 'es' || lang === 'it' && false) { m = String(fl.mo + 1); d = String(fl.d); } }
      if (wd) { add('weekday', wd); lit(', '); }
      var first = true; seq.forEach(function(k){ var v = k === 'm' ? m : k === 'd' ? d : y; if (v === null) return; if (!first) lit(sep); first = false; add(k === 'm' ? 'month' : k === 'd' ? 'day' : 'year', v); });
    }
  }
  var hasTime = f.hour || f.minute || f.second || f.fractionalSecondDigits || f.dayPeriod;
  if (hasTime) {
    if (hasDate) lit(lang === 'en' || lang === 'de' || lang === 'es' || lang === 'pt' ? (f.month === 'long' && !this._ds && lang === 'en' ? ' at ' : ', ') : ' ');
    if (this._ds && (this._ds === 'full' || this._ds === 'long') && lang === 'en' && hasDate) { P[P.length - 1].value = ' at '; }
    var h = fl.h, ap = null, hs = null, h12 = this._h12;
    if (f.hour) { if (h12) { ap = h < 12 ? 'AM' : 'PM'; if (lang !== 'en') ap = h < 12 ? 'AM' : 'PM'; h = this._hc === 'h11' ? h % 12 : (h % 12 || 12); hs = f.hour === '2-digit' ? p2(h) : String(h); } else hs = (f.hour === '2-digit' || f.minute || lang !== 'en' && false) ? p2(h) : String(h); if (!h12 && f.hour === 'numeric' && !f.minute) hs = p2(h); }
    var any = false; if (hs !== null) { add('hour', hs); any = true; }
    if (f.minute) { if (any) lit(':'); add('minute', f.hour || f.minute === '2-digit' ? p2(fl.mi) : String(fl.mi)); any = true; }
    if (f.second) { if (any) lit(':'); add('second', f.minute || f.second === '2-digit' ? p2(fl.s) : String(fl.s)); any = true; }
    if (f.fractionalSecondDigits) { if (any) lit('.'); var fs = String(fl.ms); while (fs.length < 3) fs = '0' + fs; add('fractionalSecond', fs.slice(0, f.fractionalSecondDigits)); }
    if (ap) { lit(' '); add('dayPeriod', ap); }
  }
  if (f.timeZoneName) { lit(' '); add('timeZoneName', tzName(this._tz, fl, f.timeZoneName === 'long' ? 'long' : 'short', loc)); }
  return P; };
function toMs(dt){ var ms = dt === undefined ? Date.now() : (dt instanceof Date ? dt.getTime() : +dt); if (!isFinite(ms)) throw new RangeError('Invalid time value'); return ms; }
def(DateTimeFormat.prototype, 'formatToParts', function(dt){ return this._parts(toMs(dt)); });
Object.defineProperty(DateTimeFormat.prototype, 'format', { configurable: true, get: function(){ var self = this; if (!this._bf) this._bf = function(dt){ return self._parts(toMs(dt)).map(function(p){ return p.value; }).join(''); }; return this._bf; } });
def(DateTimeFormat.prototype, 'formatRange', function(a, b){ var s = this.format(a), e = this.format(b); return s === e ? s : s + ' – ' + e; });
def(DateTimeFormat.prototype, 'formatRangeToParts', function(a, b){ var r = this._parts(toMs(a)).map(function(p){ p.source = 'startRange'; return p; }); r.push({ type: 'literal', value: ' – ', source: 'shared' }); return r.concat(this._parts(toMs(b)).map(function(p){ p.source = 'endRange'; return p; })); });
def(DateTimeFormat.prototype, 'resolvedOptions', function(){ var o = { locale: this._l, calendar: 'gregory', numberingSystem: 'latn', timeZone: this._tz }; var f = this._f; if (f.hour || f.minute || f.second) { o.hourCycle = this._hc; o.hour12 = this._h12; } ['weekday', 'era', 'year', 'month', 'day', 'hour', 'minute', 'second', 'timeZoneName', 'fractionalSecondDigits'].forEach(function(k){ if (f[k] !== undefined) o[k] = f[k]; }); if (this._ds) o.dateStyle = this._ds; if (this._ts) o.timeStyle = this._ts; return o; });
Object.defineProperty(DateTimeFormat.prototype, Symbol.toStringTag, { value: 'Intl.DateTimeFormat', configurable: true });
DateTimeFormat.supportedLocalesOf = function(l){ return Array.isArray(l) ? l.map(canon) : (l === undefined ? [] : [canon(l)]); };
g.Intl.DateTimeFormat = DateTimeFormat;
g.Intl.supportedValuesOf = function(k){ if (k === 'timeZone') return Object.keys(TZ).filter(function(z){ return z.indexOf('/') > 0 && z.indexOf('Etc') !== 0; }).sort(); if (k === 'calendar') return ['gregory']; if (k === 'numberingSystem') return ['latn']; if (k === 'currency') return ['AUD', 'BRL', 'CAD', 'CHF', 'CNY', 'EUR', 'GBP', 'INR', 'JPY', 'KRW', 'MXN', 'RUB', 'TRY', 'USD']; if (k === 'unit') return ['byte', 'kilobyte', 'megabyte', 'gigabyte', 'second', 'minute', 'hour', 'day', 'meter', 'kilometer', 'percent']; throw new RangeError('Invalid key : ' + k); };
// Date.prototype.toLocale*String rebuilt on the new formatter (defaults per spec)
function needs(o, date, time){ var hasD = o.weekday || o.year || o.month || o.day || o.dateStyle, hasT = o.hour || o.minute || o.second || o.timeStyle || o.dayPeriod || o.fractionalSecondDigits; return { d: date && !hasD && !(time === 'only' ? false : hasT && date === 'only'), t: time && !hasT }; }
function dflt(o, mode){ o = Object.assign({}, o || {}); var hasD = o.weekday || o.year || o.month || o.day || o.dateStyle, hasT = o.hour || o.minute || o.second || o.timeStyle || o.dayPeriod || o.fractionalSecondDigits; if (mode === 'date') { if (!hasD && !o.dateStyle) { if (hasT && !o.dateStyle && false) {} o.year = 'numeric'; o.month = 'numeric'; o.day = 'numeric'; } } else if (mode === 'time') { if (!hasT) { o.hour = 'numeric'; o.minute = '2-digit'; o.second = '2-digit'; } } else if (!hasD && !hasT) { o.year = 'numeric'; o.month = 'numeric'; o.day = 'numeric'; o.hour = 'numeric'; o.minute = '2-digit'; o.second = '2-digit'; } return o; }
function dt(mode){ return function(l, o){ var t = +this; if (isNaN(t)) return 'Invalid Date'; return new DateTimeFormat(l, dflt(o, mode)).format(t); }; }
def(Date.prototype, 'toLocaleDateString', dt('date')); def(Date.prototype, 'toLocaleTimeString', dt('time')); def(Date.prototype, 'toLocaleString', dt('both'));
// Temporal-free helpers commonly feature-tested
if (!g.queueMicrotask) g.queueMicrotask = function(f){ Promise.resolve().then(f); };
})();
