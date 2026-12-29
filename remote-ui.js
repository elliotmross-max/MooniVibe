/* MOONIVIBE remote screen for Schwung.
 * A small panel engine followed by this module's formats and graphics. */
(function () {
'use strict';

/* Panel engine: an OLED-style screen, eight encoders and page keys over
 * Schwung's remote UI bridge. The module section below it supplies formats and
 * screen graphics; remote-ui-schema.json supplies the pages. */

var SW = 256, SH = 128;

/* 5x7 font, one byte per column, bit 0 at the top. */
var FONT = (function () {
  var g = ' 0000000000 !00005f0000 "0007000700 #147f147f14 $242a7f2a12 %2313086462' +
    ' &3649552250 \'0005030000 (001c224100 )0041221c00 *082a1c2a08 +08083e0808' +
    ' ,0050300000 -0808080808 .0060600000 /2010080402 03e5149453e 100427f4000' +
    ' 24261514946 32141454b31 41814127f10 52745454539 63c4a494930 70171090503' +
    ' 83649494936 9064949291e :0036360000 ;0056360000 <0008142241 =1414141414' +
    ' >4122140800 ?0201510906 A7e1111117e B7f49494936 C3e41414122 D7f4141221c' +
    ' E7f49494941 F7f09090101 G3e41415132 H7f0808087f I00417f4100 J2040413f01' +
    ' K7f08142241 L7f40404040 M7f0204027f N7f0408107f O3e4141413e P7f09090906' +
    ' Q3e4151215e R7f09192946 S4649494931 T01017f0101 U3f4040403f V1f2040201f' +
    ' W7f2018207f X6314081463 Y0304780403 Z6151494543 _4040404040';
  var map = {};
  var re = /(.)([0-9a-f]{10})(?: |$)/g, m;
  while ((m = re.exec(g))) {
    var cols = [];
    for (var i = 0; i < 10; i += 2) cols.push(parseInt(m[2].substr(i, 2), 16));
    map[m[1]] = cols;
  }
  return map;
})();

/* 3x5 face for dense screens: five rows of three bits, left bit first. */
var TINY = (function () {
  var g = '075557 126227 271747 371717 455711 574717 674757 771111 875757 975717 ' +
    'A25755 B65656 C34443 D65556 E74647 F74644 G34553 H55755 I72227 J11152 K55655 ' +
    'L44447 M57755 N65555 O25552 P65644 Q25573 R65655 S34216 T72222 U55557 V55552 ' +
    'W55775 X55255 Y55222 Z71247 &25253 +02720 -00700 .00002 %51245 /11244 :02020';
  var map = {};
  g.split(' ').forEach(function (s) { map[s[0]] = s.slice(1); });
  return map;
})();

function clamp(v, lo, hi) { return v < lo ? lo : v > hi ? hi : v; }

/* A 1-bit framebuffer drawn to a canvas. */
function makeScreen(canvas) {
  var buf = new Uint8Array(SW * SH);
  var off = document.createElement('canvas');
  off.width = SW; off.height = SH;
  var octx = off.getContext('2d');
  var img = octx.createImageData(SW, SH);
  var ctx = canvas.getContext('2d');

  function px(x, y, on) {
    x = Math.round(x); y = Math.round(y);
    if (x >= 0 && x < SW && y >= 0 && y < SH) buf[y * SW + x] = on === 0 ? 0 : 1;
  }
  var s = {
    W: SW, H: SH, px: px,
    clear: function () { buf.fill(0); },
    fill: function (x, y, w, h, on) {
      for (var j = 0; j < h; j++) for (var i = 0; i < w; i++) px(x + i, y + j, on);
    },
    frame: function (x, y, w, h, on) {
      s.fill(x, y, w, 1, on); s.fill(x, y + h - 1, w, 1, on);
      s.fill(x, y, 1, h, on); s.fill(x + w - 1, y, 1, h, on);
    },
    /* dash: 0 solid, n draws every n-th pixel */
    line: function (x0, y0, x1, y1, dash, phase) {
      x0 = Math.round(x0); y0 = Math.round(y0); x1 = Math.round(x1); y1 = Math.round(y1);
      var dx = Math.abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
      var dy = -Math.abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
      var err = dx + dy, n = phase || 0;
      for (;;) {
        if (!dash || n % dash === 0) px(x0, y0, 1);
        n++;
        if (x0 === x1 && y0 === y1) break;
        var e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
      }
      return n;
    },
    curve: function (pts, dash) {
      var n = 0;
      for (var i = 1; i < pts.length; i++) {
        n = s.line(pts[i - 1][0], pts[i - 1][1], pts[i][0], pts[i][1], dash, n);
      }
    },
    width: function (str, k, gap) {
      str = String(str); k = k || 1; gap = gap === undefined ? k : gap;
      return str.length ? str.length * (5 * k + gap) - gap : 0;
    },
    tiny: function (x, y, str, on) {
      str = String(str).toUpperCase();
      for (var c = 0; c < str.length; c++) {
        var rows = TINY[str[c]];
        if (!rows) continue;
        for (var row = 0; row < 5; row++) {
          for (var col = 0; col < 3; col++) if (+rows[row] & (4 >> col)) px(x + c * 4 + col, y + row, on);
        }
      }
    },
    text: function (x, y, str, o) {
      o = o || {};
      var k = o.k || 1, on = o.on === 0 ? 0 : 1, gap = o.gap === undefined ? k : o.gap;
      str = String(str).toUpperCase();
      if (o.align === 'right') x -= s.width(str, k, gap);
      if (o.align === 'center') x -= Math.floor(s.width(str, k, gap) / 2);
      for (var c = 0; c < str.length; c++) {
        var glyph = FONT[str[c]] || FONT['?'];
        for (var col = 0; col < 5; col++) {
          for (var row = 0; row < 7; row++) {
            if (glyph[col] & (1 << row)) s.fill(x + c * (5 * k + gap) + col * k, y + row * k, k, k, on);
          }
        }
      }
    },
    present: function (ink, paper) {
      var d = img.data;
      for (var i = 0; i < buf.length; i++) {
        var c = buf[i] ? ink : paper, j = i * 4;
        d[j] = c[0]; d[j + 1] = c[1]; d[j + 2] = c[2]; d[j + 3] = 255;
      }
      octx.putImageData(img, 0, 0);
      var dpr = window.devicePixelRatio || 1;
      var k = Math.max(1, Math.ceil((canvas.clientWidth || SW) * dpr / SW));
      if (canvas.width !== SW * k) { canvas.width = SW * k; canvas.height = SH * k; }
      ctx.imageSmoothingEnabled = false;
      ctx.drawImage(off, 0, 0, canvas.width, canvas.height);
    }
  };
  return s;
}

/* Parameter metadata as the module publishes it in chain_params. */
function readMeta(list, into) {
  (Array.isArray(list) ? list : []).forEach(function (p) {
    if (!p || !p.key) return;
    var isEnum = p.type === 'enum' || Array.isArray(p.options);
    into[p.key] = {
      key: p.key,
      name: p.name || p.label || p.key,
      type: isEnum ? 'enum' : p.type === 'int' ? 'int' : 'float',
      options: isEnum ? (p.options || []).map(String) : null,
      min: isEnum ? 0 : Number(p.min !== undefined ? p.min : 0),
      max: isEnum ? (p.options || []).length - 1 : Number(p.max !== undefined ? p.max : 1),
      def: p.default !== undefined ? p.default : p.min !== undefined ? p.min : 0
    };
  });
  return into;
}

function decodeValue(meta, raw) {
  if (raw === undefined || raw === null || raw === '') return null;
  if (meta.type === 'enum') {
    /* A number is an index; anything else (or a number too big to be one) is a name. */
    var n = Number(raw);
    if (isFinite(n)) {
      n = Math.round(n);
      if (n >= 0 && n < meta.options.length) return n;
    }
    var i = meta.options.indexOf(String(raw));
    return i >= 0 ? i : null;
  }
  var v = Number(raw);
  return isFinite(v) ? clamp(v, meta.min, meta.max) : null;
}

function encodeValue(meta, v, enumWrite) {
  if (meta.type === 'enum') return enumWrite === 'name' ? meta.options[v] : String(v);
  if (meta.type === 'int') return String(Math.round(v));
  return String(Math.round(v * 10000) / 10000);
}

function el(tag, cls, text) {
  var e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text !== undefined) e.textContent = text;
  return e;
}

function svgEl(tag, attrs) {
  var e = document.createElementNS('http://www.w3.org/2000/svg', tag);
  for (var k in attrs) e.setAttribute(k, attrs[k]);
  return e;
}

/* Point on the knob ring; 0 degrees is twelve o'clock. */
function polar(deg, r) {
  var a = (deg - 90) * Math.PI / 180;
  return [32 + r * Math.cos(a), 32 + r * Math.sin(a)];
}

function arcPath(from, to, r) {
  if (Math.abs(to - from) < 0.5) return '';
  var a = polar(Math.min(from, to), r), b = polar(Math.max(from, to), r);
  var large = Math.abs(to - from) > 180 ? 1 : 0;
  return 'M' + a[0].toFixed(2) + ' ' + a[1].toFixed(2) + ' A' + r + ' ' + r + ' 0 ' +
    large + ' 1 ' + b[0].toFixed(2) + ' ' + b[1].toFixed(2);
}

function startPanel(MODULE, schema) {
  var api = window.schwungRemote;
  var component = (api && api.component) || 'synth';
  var meta = readMeta(schema.params, {});
  var values = {};
  var pending = new Map(), timers = new Map(), lastSent = new Map();
  var pages = schema.pages;
  var pageIndex = 0, subIndex = pages.map(function () { return 0; });
  var focusKey = null, peek = null, renderQueued = false, gotValues = false;
  var store = 'panel:' + schema.id;

  try {
    var saved = JSON.parse(localStorage.getItem(store) || '{}');
    if (saved.page >= 0 && saved.page < pages.length) pageIndex = saved.page;
    (saved.sub || []).forEach(function (s, i) {
      if (pages[i] && s >= 0 && s < pages[i].sub.length) subIndex[i] = s;
    });
  } catch (e) { /* storage is a convenience only */ }

  /* ---- DOM ------------------------------------------------------------- */
  var root = document.getElementById('app');
  root.textContent = '';
  document.documentElement.style.setProperty('--accent', schema.accent);

  var head = el('header', 'strip');
  head.appendChild(el('h1', '', schema.title));
  var statusEl = el('p', 'status');
  statusEl.setAttribute('role', 'status');
  head.appendChild(statusEl);
  head.appendChild(el('span', 'maker', schema.maker));

  var stage = el('div', 'stage');
  var canvas = el('canvas', 'oled');
  canvas.setAttribute('aria-hidden', 'true');
  var list = el('div', 'list');
  list.hidden = true;
  stage.appendChild(canvas);
  stage.appendChild(list);

  var keys = el('nav', 'pagekeys');
  keys.setAttribute('aria-label', 'Parameter pages');
  keys.style.setProperty('--keycols', pages.length > 5 ? Math.ceil(pages.length / 2) : pages.length);
  var keyEls = pages.map(function (p, i) {
    var b = el('button', 'pagekey');
    b.type = 'button';
    b.appendChild(el('span', 'cap', p.label));
    var leds = el('span', 'leds');
    p.sub.forEach(function () { leds.appendChild(el('i')); });
    b.appendChild(leds);
    b.addEventListener('click', function () { selectPage(i); });
    keys.appendChild(b);
    return b;
  });

  var encoders = el('div', 'encoders');
  var knobs = [];
  for (var i = 0; i < 8; i++) knobs.push(makeKnob(i));
  knobs.forEach(function (k) { encoders.appendChild(k.el); });

  root.appendChild(head);
  root.appendChild(stage);
  root.appendChild(encoders);
  root.appendChild(keys);

  var screen = makeScreen(canvas);

  /* ---- helpers --------------------------------------------------------- */
  function page() { return pages[pageIndex]; }
  function sub() { return page().sub[subIndex[pageIndex]]; }
  function cellKey(i) {
    var k = sub().cells[i];
    return k && meta[k] ? k : null;
  }
  function value(k) { return values[k] === undefined ? null : values[k]; }
  function shortName(k) { return (schema.short && schema.short[k]) || meta[k].name; }
  function longName(k) { return (schema.names && schema.names[k]) || meta[k].name; }

  function format(k, v) {
    var m = meta[k];
    if (v === null || v === undefined) return '--';
    var own = MODULE.format && MODULE.format(k, v, m, value);
    if (typeof own === 'string') return own;
    if (m.type === 'enum') {
      var s = MODULE.options && MODULE.options[k];
      return (s && s[v]) || m.options[v] || '--';
    }
    if (m.type === 'int') return String(Math.round(v));
    if (m.min < 0) {
      var b = Math.round(v / Math.max(-m.min, m.max) * 64);
      b = clamp(b, -64, 63);
      return (b > 0 ? '+' : '') + b;
    }
    return String(Math.round((v - m.min) / (m.max - m.min) * 127));
  }

  function stepOf(k) {
    var m = meta[k];
    if (m.type !== 'float') return 1;
    if (MODULE.steps && MODULE.steps[k]) return MODULE.steps[k];
    if (m.min < 0 && m.max === -m.min) return m.max / 64;
    return (m.max - m.min) / 127;
  }

  function snap(k, v, step) {
    var m = meta[k];
    if (m.type !== 'float') return clamp(Math.round(v), m.min, m.max);
    var base = m.min < 0 && m.max > 0 ? 0 : m.min;
    return clamp(base + Math.round((v - base) / step) * step, m.min, m.max);
  }

  /* ---- writing and reading values -------------------------------------- */
  function write(k, v) {
    if (values[k] === v) return;
    values[k] = v;
    pending.set(k, { v: v, until: Date.now() + 800 });
    queueSend(k);
    if (meta[k].type === 'enum') {
      peek = { key: k, until: Date.now() + 900 };
      setTimeout(requestRender, 950);
    }
    requestRender();
  }

  function queueSend(k) {
    if (timers.has(k)) return;
    var wait = Math.max(0, 30 - (Date.now() - (lastSent.get(k) || 0)));
    timers.set(k, setTimeout(function () {
      timers.delete(k);
      lastSent.set(k, Date.now());
      if (api) api.setParam(component + ':' + k, encodeValue(meta[k], values[k], schema.enumWrite));
    }, wait));
  }

  function receive(params) {
    var changed = false, prefix = component + ':';
    Object.keys(params || {}).forEach(function (full) {
      if (full.indexOf(prefix) !== 0) return;
      var k = full.slice(prefix.length);
      if (!meta[k]) return;
      var own = MODULE.decode && MODULE.decode(k, params[full], meta[k]);
      var v = own === null || own === undefined ? decodeValue(meta[k], params[full]) : own;
      if (v === null) return;
      gotValues = true;
      var p = pending.get(k);
      if (p) {
        /* Ignore echoes of earlier detents while the hand is still moving. */
        if (Date.now() < p.until && Math.abs(v - p.v) > 1e-3) return;
        pending.delete(k);
      }
      if (values[k] !== v) { values[k] = v; changed = true; }
    });
    if (gotValues) setStatus('');
    if (changed) requestRender();
  }

  function setStatus(t) { if (statusEl.textContent !== t) statusEl.textContent = t; }

  /* ---- pages ------------------------------------------------------------ */
  function selectPage(i) {
    if (i === pageIndex) subIndex[i] = (subIndex[i] + 1) % pages[i].sub.length;
    pageIndex = i;
    peek = null;
    focusKey = null;
    closeList();
    try { localStorage.setItem(store, JSON.stringify({ page: pageIndex, sub: subIndex })); } catch (e) { /* ignore */ }
    requestRender();
  }

  /* ---- the value list (tap on an enum) ---------------------------------- */
  var listOwner = null;
  function openList(k, owner) {
    var m = meta[k];
    list.textContent = '';
    list.setAttribute('role', 'listbox');
    list.setAttribute('aria-label', longName(k));
    var title = el('p', 'listtitle', longName(k));
    list.appendChild(title);
    var current = value(k);
    m.options.forEach(function (name, idx) {
      var b = el('button', 'option', name);
      b.type = 'button';
      b.setAttribute('role', 'option');
      b.setAttribute('aria-selected', String(idx === current));
      b.addEventListener('click', function () { write(k, idx); peek = null; closeList(true); });
      list.appendChild(b);
    });
    listOwner = owner;
    list.hidden = false;
    var sel = list.querySelector('[aria-selected="true"]') || list.querySelector('.option');
    if (sel) sel.focus();
  }
  function closeList(refocus) {
    if (list.hidden) return;
    list.hidden = true;
    if (refocus && listOwner) listOwner.focus();
    listOwner = null;
  }
  list.addEventListener('keydown', function (e) {
    var opts = Array.prototype.slice.call(list.querySelectorAll('.option'));
    var at = opts.indexOf(document.activeElement);
    if (e.key === 'Escape') { closeList(true); e.preventDefault(); }
    if (e.key === 'ArrowDown' || e.key === 'ArrowRight') { opts[(at + 1) % opts.length].focus(); e.preventDefault(); }
    if (e.key === 'ArrowUp' || e.key === 'ArrowLeft') { opts[(at - 1 + opts.length) % opts.length].focus(); e.preventDefault(); }
  });
  document.addEventListener('pointerdown', function (e) {
    if (!list.hidden && !list.contains(e.target)) closeList(false);
  });

  /* ---- encoders -------------------------------------------------------- */
  function makeKnob(index) {
    var box = el('div', 'encoder');
    var dial = el('div', 'dial');
    var svg = svgEl('svg', { viewBox: '0 0 64 64', 'aria-hidden': 'true' });
    var track = svgEl('path', { d: arcPath(-135, 135, 28), 'class': 'track' });
    var arc = svgEl('path', { d: '', 'class': 'arc' });
    var cap = svgEl('circle', { cx: 32, cy: 32, r: 21, 'class': 'knobcap' });
    var mark = svgEl('line', { x1: 32, y1: 32, x2: 32, y2: 14, 'class': 'mark' });
    svg.appendChild(track); svg.appendChild(arc); svg.appendChild(cap); svg.appendChild(mark);
    dial.appendChild(svg);
    box.appendChild(el('span', 'letter', 'ABCDEFGH'[index]));
    box.appendChild(dial);
    var label = el('span', 'name');
    box.appendChild(label);

    var drag = null, wheelAcc = 0;
    var knob = { el: box, dial: dial, arc: arc, mark: mark, label: label };

    function key() { return cellKey(index); }
    function focusCell(k) { if (focusKey !== k) { focusKey = k; requestRender(); } }
    function nudge(k, dir, coarse) {
      var m = meta[k], v = value(k);
      if (v === null) return;
      var step = stepOf(k);
      var count = coarse ? (m.type === 'float' ? 10 : 2) : 1;
      write(k, snap(k, v + dir * step * count, step));
    }
    function reset(k) {
      var d = decodeValue(meta[k], meta[k].def);
      if (d !== null && value(k) !== null) write(k, d);
    }

    dial.addEventListener('pointerdown', function (e) {
      var k = key();
      if (!k || value(k) === null || e.button > 0) return;
      e.preventDefault();
      dial.focus({ preventScroll: true });
      dial.setPointerCapture(e.pointerId);
      drag = { k: k, y: e.clientY, x: e.clientX, v: value(k), moved: false, t: Date.now(),
        fine: e.shiftKey, wasOpen: listOwner === dial };
      box.classList.add('turning');
      focusCell(k);
    });
    dial.addEventListener('pointermove', function (e) {
      if (!drag) return;
      var up = (drag.y - e.clientY) + (e.clientX - drag.x);
      if (Math.abs(up) > 3) drag.moved = true;
      if (!drag.moved) return;
      var m = meta[drag.k];
      if (e.shiftKey !== drag.fine) {
        drag.fine = e.shiftKey; drag.y = e.clientY; drag.x = e.clientX; drag.v = value(drag.k); return;
      }
      if (m.type !== 'float') {
        var per = m.options && m.options.length > 2 ? 22 : 32;
        write(drag.k, snap(drag.k, drag.v + Math.trunc(up / per), 1));
        return;
      }
      var travel = drag.fine ? 1400 : 180;
      var step = stepOf(drag.k) / (drag.fine ? 10 : 1);
      write(drag.k, snap(drag.k, drag.v + up / travel * (m.max - m.min), step));
    });
    function release(e) {
      if (!drag) return;
      var d = drag;
      drag = null;
      box.classList.remove('turning');
      var m = meta[d.k];
      if (e.type === 'pointerup' && !d.moved && !d.wasOpen && m.type === 'enum' && Date.now() - d.t < 600) {
        if (m.options.length === 2) write(d.k, value(d.k) ? 0 : 1);
        else openList(d.k, dial);
      }
    }
    dial.addEventListener('pointerup', release);
    dial.addEventListener('pointercancel', release);
    dial.addEventListener('dblclick', function () {
      var k = key();
      if (k && meta[k].type !== 'enum') reset(k);
    });
    /* The wheel turns only a focused encoder, so scrolling past does nothing. */
    dial.addEventListener('wheel', function (e) {
      var k = key();
      if (!k || document.activeElement !== dial) return;
      e.preventDefault();
      wheelAcc += e.deltaY * (e.deltaMode === 1 ? 33 : 1);
      var ticks = Math.trunc(wheelAcc / 50);
      if (!ticks) return;
      wheelAcc -= ticks * 50;
      for (var t = 0; t < Math.min(Math.abs(ticks), 4); t++) nudge(k, ticks < 0 ? 1 : -1, false);
    }, { passive: false });
    dial.addEventListener('keydown', function (e) {
      var k = key();
      if (!k) return;
      var m = meta[k];
      var dir = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 1, PageDown: -1 }[e.key];
      if (dir) nudge(k, dir, e.key.indexOf('Page') === 0);
      else if (e.key === 'Home' && value(k) !== null) write(k, m.min);
      else if (e.key === 'End' && value(k) !== null) write(k, m.max);
      else if (e.key === 'Delete' || e.key === 'Backspace') reset(k);
      else if ((e.key === 'Enter' || e.key === ' ') && m.type === 'enum' && value(k) !== null) {
        if (m.options.length === 2) write(k, value(k) ? 0 : 1);
        else openList(k, dial);
      } else return;
      e.preventDefault();
    });
    dial.addEventListener('focus', function () { var k = key(); if (k) focusCell(k); });
    dial.addEventListener('blur', function () { if (focusKey === key()) { focusKey = null; requestRender(); } });
    return knob;
  }

  function paintKnobs() {
    knobs.forEach(function (knob, i) {
      var k = cellKey(i), dial = knob.dial;
      knob.el.classList.toggle('empty', !k);
      if (!k) {
        dial.removeAttribute('tabindex');
        dial.removeAttribute('role');
        dial.removeAttribute('aria-label');
        dial.setAttribute('aria-hidden', 'true');
        knob.label.textContent = '';
        knob.arc.setAttribute('d', '');
        knob.mark.setAttribute('transform', 'rotate(-135 32 32)');
        return;
      }
      var m = meta[k], v = value(k);
      knob.label.textContent = longName(k);
      dial.tabIndex = 0;
      dial.removeAttribute('aria-hidden');
      dial.setAttribute('role', 'slider');
      dial.setAttribute('aria-label', longName(k));
      dial.setAttribute('aria-valuemin', m.min);
      dial.setAttribute('aria-valuemax', m.max);
      if (v === null) {
        dial.removeAttribute('aria-valuenow');
        dial.setAttribute('aria-valuetext', 'waiting');
      } else {
        dial.setAttribute('aria-valuenow', v);
        dial.setAttribute('aria-valuetext', m.type === 'enum' ? m.options[v] : format(k, v));
      }
      knob.el.classList.toggle('waiting', v === null);
      var t = v === null || m.max === m.min ? 0 : (v - m.min) / (m.max - m.min);
      var angle = -135 + 270 * t;
      var from = m.min < 0 && m.max > 0 ? -135 + 270 * (-m.min / (m.max - m.min)) : -135;
      knob.arc.setAttribute('d', v === null ? '' : arcPath(from, angle, 28));
      knob.mark.setAttribute('transform', 'rotate(' + angle + ' 32 32)');
    });
  }

  /* ---- screen ---------------------------------------------------------- */
  function paintScreen() {
    var p = page(), s = sub(), n = p.sub.length;
    screen.clear();
    var title = s.title || p.label;
    screen.fill(0, 0, screen.width(title) + 8, 11);
    screen.text(4, 2, title, { on: 0 });
    var right = (n > 1 ? (subIndex[pageIndex] + 1) + '/' + n + '  ' : '') + schema.badge;
    screen.text(SW - 1, 2, right, { align: 'right' });

    var g = s.graphic && MODULE.graphics[s.graphic];
    if (g) {
      g(screen, {
        value: value,
        num: function (k, d) { return value(k) === null ? d : value(k); },
        meta: meta, sub: s, format: format
      });
    }
    screen.line(0, 72, SW - 1, 72, 3);

    for (var i = 0; i < 8; i++) {
      var k = cellKey(i);
      if (!k) continue;
      var x = (i % 4) * 64, y = 75 + Math.floor(i / 4) * 27;
      var on = 1;
      if (k === focusKey) { screen.fill(x + 1, y, 62, 25); on = 0; }
      var label = shortName(k).slice(0, 10);
      screen.text(x + 4, y + 3, label, { on: on });
      var text = format(k, value(k));
      if (text.length <= 5) screen.text(x + 4, y + 12, text, { k: 2, gap: 1, on: on });
      else screen.text(x + 4, y + 16, text.slice(0, 10), { on: on });
    }

    if (peek && Date.now() < peek.until && meta[peek.key].options.length > 2) paintPeek(peek.key);
    screen.present([233, 244, 251], [4, 5, 6]);
  }

  /* Elektron-style: turning a list value shows the list over the graphic. */
  function paintPeek(k) {
    var m = meta[k], v = value(k), rows = Math.min(5, m.options.length);
    var first = clamp(v - 2, 0, m.options.length - rows);
    var w = 150, h = rows * 10 + 16, x = (SW - w) >> 1, y = 13;
    screen.fill(x - 2, y - 2, w + 4, h + 4, 0);
    screen.frame(x, y, w, h);
    screen.text(x + 4, y + 3, shortName(k));
    screen.line(x, y + 12, x + w - 1, y + 12);
    for (var r = 0; r < rows; r++) {
      var idx = first + r, ry = y + 14 + r * 10;
      var on = 1;
      if (idx === v) { screen.fill(x + 2, ry, w - 4, 9); on = 0; }
      screen.text(x + 6, ry + 1, m.options[idx].slice(0, 23), { on: on });
    }
  }

  function render() {
    renderQueued = false;
    keyEls.forEach(function (b, i) {
      b.setAttribute('aria-pressed', String(i === pageIndex));
      Array.prototype.forEach.call(b.querySelectorAll('i'), function (led, j) {
        led.className = i === pageIndex && j === subIndex[i] ? 'on' : '';
      });
    });
    paintKnobs();
    paintScreen();
  }
  function requestRender() {
    if (renderQueued) return;
    renderQueued = true;
    window.requestAnimationFrame(render);
  }
  window.addEventListener('resize', requestRender);

  /* ---- connect --------------------------------------------------------- */
  render();
  if (!api) {
    setStatus('Open this from Schwung Manager to control the module');
    return;
  }
  setStatus('Connecting');
  api.onParamChange(receive);

  /* The module's own metadata wins over the copy shipped in the schema. */
  var tries = 0;
  (function askMeta() {
    Promise.resolve(api.getChainParams()).then(function (data) {
      if (Array.isArray(data) && data.length) {
        readMeta(data, meta);
        requestRender();
      } else if (++tries < 4) {
        setTimeout(askMeta, 1500);
      }
    });
  })();

  setTimeout(function () {
    if (gotValues) return;
    setStatus('Waiting for values');
    api.resubscribe();
  }, 3000);
}

function boot(MODULE) {
  var app = document.getElementById('app');
  fetch('./remote-ui-schema.json')
    .then(function (r) { if (!r.ok) throw new Error(r.status); return r.json(); })
    .then(function (schema) { startPanel(MODULE, schema); })
    .catch(function (err) {
      app.textContent = 'The panel could not load its page list (remote-ui-schema.json). Reinstall the module.';
      if (window.console) console.error(err);
    });
}

/* MooniVibe: value formats and screen graphics. The filters, lamp and diodes
 * use the same constants and arithmetic as src/moonivibe.c. */

var SR = 44100;
var POLES = [220, 600, 1200, 3000, 6800, 14000];
var CAP_SCALE = [1, 220 / 100, 220 / 47, 220 / 22];
var LAMPS = [
  { rise: 0.22, fall: 0.11, spread: 0, shape: 0 },
  { rise: 0.22, fall: 0.11, spread: 0.18, shape: 0.8 },
  { rise: 0.24, fall: 0.09, spread: 0.40, shape: 1.6 },
  { rise: 0.16, fall: 0.06, spread: 0.62, shape: 2.2 }
];
var LAG_REF = 128;
var OHMS = [100e3, 47e3, 22e3, 10e3];
var DIODES = [
  { thr: 4.0, knee: 4.0, asym: 0 },
  { thr: 0.7, knee: 1.6, asym: 0 },
  { thr: 0.5, knee: 3.2, asym: 0.35 },
  { thr: 0.9, knee: 0.5, asym: 0 }
];

function fmtHz(f) {
  if (f < 1000) return Math.round(f) + 'HZ';
  return (f / 1000).toFixed(f < 9950 ? 1 : 0) + 'K';
}
function fmtSpeed(v) { return (v < 1 ? v.toFixed(2) : v.toFixed(1)) + 'HZ'; }

/* The engine's integer hash, in 32-bit arithmetic. */
function hash(x) {
  x = (x ^ (x >>> 16)) >>> 0;
  x = Math.imul(x, 0x7feb352d) >>> 0;
  x = (x ^ (x >>> 15)) >>> 0;
  x = Math.imul(x, 0x846ca68b) >>> 0;
  return (x ^ (x >>> 16)) >>> 0;
}

/* Each cell's fixed offsets for this lamp grade and mismatch amount. */
function cellTable(env) {
  var seed = 0x5eed1234, lamp = LAMPS[env.num('lamp', 1)];
  var spread = lamp.spread * env.num('mismatch', 1);
  var out = [{ pole: 1, rise: 1, fall: 1 }];
  function dev(h) { return (h & 0xffff) / 32767.5 - 1; }
  for (var s = 1; s < 6; s++) {
    var d1 = dev(hash((seed + Math.imul(s, 2654435761 | 0)) >>> 0));
    var d2 = dev(hash((seed + Math.imul(s, 40503) + 12345) >>> 0));
    var d3 = dev(hash((seed + Math.imul(s, 2246822519 | 0) + 777) >>> 0));
    out.push({
      rise: Math.max(0.05, 1 + d1 * spread),
      fall: Math.max(0.05, 1 + d2 * spread * 1.35),
      pole: clamp(1 + d3 * spread * 0.55, 0.5, 1.6)
    });
  }
  return out;
}

/* All-pass coefficient for a pole frequency. */
function gFor(hz) {
  var w = clamp(2 * Math.PI * hz / SR, 1e-6, 0.98 * Math.PI);
  var t = Math.tan(w / 2);
  return (1 - t) / (1 + t);
}
function hzFor(g) { return Math.atan((1 - g) / (1 + g)) * SR / Math.PI; }

/* Pole frequency of stage s with the lamp at pos (0 dark .. 1 bright). */
function poleHz(env, cells, s, pos) {
  return POLES[s] * (1 + 3 * pos) * cells[s].pole * CAP_SCALE[env.num('cap', 0)];
}

/* The coefficient a cell is heading for: the lamp curve bends the travel. */
function target(env, cells, s, pos, lfo) {
  var rest = gFor(poleHz(env, cells, s, env.num('lamp_bias', 0.5)));
  var t = gFor(poleHz(env, cells, s, pos));
  var bend = 1 - 0.25 * LAMPS[env.num('lamp', 1)].shape * (1 - Math.abs(lfo));
  return rest + (t - rest) * bend;
}

function stageCount(env) { return env.num('stages', 0) ? 6 : 4; }

/* Phase (radians) and magnitude of the whole effect at one frequency, with
 * the cells held at the given coefficients. */
function transfer(env, gs, hz) {
  var w = 2 * Math.PI * hz / SR, cw = Math.cos(w), sw = -Math.sin(w), phase = 0;
  for (var s = 0; s < gs.length; s++) {
    var g = gs[s];
    /* (-g + z^-1) / (1 - g z^-1) has unit size; only the angle matters */
    var p = Math.atan2(sw, cw - g) - Math.atan2(-g * sw, 1 - g * cw);
    while (p > 0) p -= 2 * Math.PI;
    while (p <= -2 * Math.PI) p += 2 * Math.PI;
    phase += p;
  }
  var mix = env.num('mix', 0.75), wet = env.num('mode', 1) ? 0.5 * mix : 1;
  var re = wet * Math.cos(phase) + (1 - wet), im = wet * Math.sin(phase);
  return { phase: phase, mag: Math.hypot(re, im) };
}

function coeffsAt(env, cells, pos) {
  var gs = [];
  for (var s = 0; s < stageCount(env); s++) gs.push(gFor(poleHz(env, cells, s, pos)));
  return gs;
}

function logX(hz, x0, w) { return x0 + Math.log(hz / 30) / Math.log(18000 / 30) * w; }
function hzAt(x, w) { return 30 * Math.pow(18000 / 30, x / w); }

function lampRange(env) {
  var bias = env.num('lamp_bias', 0.5), swing = 0.5 * env.num('intensity', 0.65) *
    (env.num('lamp_lfo', 0.17) > 0 ? 0.95 : 1);
  return { lo: clamp(bias - swing, 0, 1), mid: bias, hi: clamp(bias + swing, 0, 1) };
}

/* The notches: solid where the lamp rests, dashed at the sweep's ends. In
 * Vibrato there are no notches, so it shows how far the phase turns. */
function response(scr, env) {
  var cells = cellTable(env), r = lampRange(env), chorus = env.num('mode', 1) === 1;
  var x0 = 4, w = 248, top = 24, bot = 68;
  var yOf = chorus
    ? function (t) { var db = 20 * Math.log(t.mag + 1e-6) / Math.LN10; return top + clamp(2 - db, 0, 24) / 24 * (bot - top); }
    : function (t) { return top + clamp(-t.phase / (2 * Math.PI) / 3, 0, 1) * (bot - top); };
  [100, 1000, 10000].forEach(function (f) {
    var x = Math.round(logX(f, x0, w));
    scr.line(x, top, x, bot, 4);
    scr.tiny(x + 2, bot - 4, fmtHz(f));
  });
  function curve(pos, dash) {
    var gs = coeffsAt(env, cells, pos), pts = [];
    for (var x = 0; x <= w; x++) pts.push([x0 + x, yOf(transfer(env, gs, hzAt(x, w)))]);
    scr.curve(pts, dash);
  }
  curve(r.lo, 3);
  curve(r.hi, 3);
  curve(r.mid);
  scr.text(2, 14, chorus ? 'CHORUS' : 'VIBRATO: PHASE TURNED');
  scr.text(SW - 2, 14, stageCount(env) + ' STAGES', { align: 'right' });
}

function lfoShape(shape, ph) {
  if (shape === 1) { var t = ph / (2 * Math.PI); t -= Math.floor(t); return 4 * Math.abs(t - 0.5) - 1; }
  if (shape === 2) return Math.tanh(3 * Math.sin(ph));
  return Math.sin(ph);
}

/* The first cell's notch moving over time, left solid and right dashed, with
 * the lamp's lag and wander included. */
function sweep(scr, env) {
  var cells = cellTable(env), lamp = LAMPS[env.num('lamp', 1)], shape = env.num('lfo_shape', 0);
  var speed = env.num('speed', 0.6), depth = env.num('intensity', 0.65), bias = env.num('lamp_bias', 0.5);
  var wanderHz = env.num('lamp_lfo', 0.17), spread = env.num('spread', 0.25);
  var span = clamp(3 / speed, 0.5, 6), x0 = 26, w = 226, top = 23, bot = 68;
  var hop = 64, steps = Math.ceil(span * SR / hop);
  var coef = 1 - Math.pow(1 - lamp.rise, hop / LAG_REF), coefFall = 1 - Math.pow(1 - lamp.fall, hop / LAG_REF);
  var loHz = poleHz(env, cells, 0, 0) * 0.9, hiHz = poleHz(env, cells, 0, 1) * 1.1;
  function y(hz) { return bot - clamp(Math.log(hz / loHz) / Math.log(hiHz / loHz), 0, 1) * (bot - top); }
  scr.text(2, 14, 'NOTCH 1 POLE');
  scr.text(SW - 2, 14, (span < 1 ? span.toFixed(1) : Math.round(span * 10) / 10) + ' S  L SOLID  R DASHED', { align: 'right' });
  scr.tiny(2, y(poleHz(env, cells, 0, 1)) - 2, fmtHz(poleHz(env, cells, 0, 1)));
  scr.tiny(2, y(poleHz(env, cells, 0, 0)) - 2, fmtHz(poleHz(env, cells, 0, 0)));
  scr.line(x0, y(poleHz(env, cells, 0, bias)), x0 + w, y(poleHz(env, cells, 0, bias)), 6);
  [0, spread * Math.PI].forEach(function (offset, ch) {
    var g = gFor(poleHz(env, cells, 0, bias)), pts = [], lampPhase = 0, last = -1;
    /* run one span first so the lag is settled when the picture starts */
    for (var i = -steps; i < steps; i++) {
      var t = (i + steps) * hop / SR, ph = 2 * Math.PI * speed * t + offset;
      var wander = wanderHz > 0 ? 0.65 + 0.30 * Math.sin(2 * Math.PI * wanderHz * t) : 1;
      var lfo = lfoShape(shape, ph);
      var pos = clamp(bias + 0.5 * lfo * depth * wander, 0, 1);
      var goal = target(env, cells, 0, pos, lfo);
      g += (goal - g) * (goal < g ? coef : coefFall);
      if (i < 0) continue;
      var x = x0 + Math.floor(i / steps * w);
      if (x !== last) { pts.push([x, y(hzFor(g))]); last = x; }
    }
    scr.curve(pts, ch ? 3 : 0);
  });
}

/* Every cell's travel on one frequency axis: the mismatch is the wonk. */
function cells(scr, env) {
  var table = cellTable(env), n = stageCount(env), r = lampRange(env);
  var lamp = LAMPS[env.num('lamp', 1)];
  var x0 = 16, w = 184, top = 23, rowH = n === 6 ? 7 : 10;
  [100, 1000, 10000].forEach(function (f) {
    var x = Math.round(logX(f, x0, w));
    scr.line(x, top, x, top + n * rowH, 4);
    scr.tiny(x - 5, top + n * rowH + 2, fmtHz(f));
  });
  scr.text(2, 14, 'CELL TRAVEL');
  scr.text(SW - 2, 14, 'RISE FALL', { align: 'right' });
  for (var s = 0; s < n; s++) {
    var y = top + s * rowH + (rowH >> 1);
    var a = logX(clamp(poleHz(env, table, s, r.lo), 30, 18000), x0, w);
    var b = logX(clamp(poleHz(env, table, s, r.hi), 30, 18000), x0, w);
    var m = logX(clamp(poleHz(env, table, s, r.mid), 30, 18000), x0, w);
    scr.tiny(4, y - 2, String(s + 1));
    scr.fill(a, y - 1, Math.max(1, b - a), 3);
    scr.line(m, y - 3, m, y + 3);
    /* time to get about two thirds of the way, rising and falling */
    var ms = function (rate) { return Math.round(-LAG_REF / Math.log(1 - Math.min(rate, 0.999)) / SR * 1000); };
    scr.tiny(216, y - 2, String(ms(lamp.rise * table[s].rise)));
    scr.tiny(238, y - 2, String(ms(lamp.fall * table[s].fall)) + 'MS');
  }
}

function diode(x, d) {
  if (d.thr >= 3.9) return x;
  var lim = d.thr * (1 + d.asym * (x > 0 ? 1 : -1));
  return lim * Math.tanh(d.knee * x / lim) / d.knee;
}

/* Level in against level out, and a test sine through the same curve. */
function circuit(scr, env) {
  var drive = OHMS[1] / OHMS[env.num('drive', 1)], d = DIODES[env.num('diode', 0)];
  var mix = env.num('mix', 0.75), wet = env.num('mode', 1) ? 0.5 * mix : 1;
  var gain = env.num('output', 0.7) * 0.9;
  function out(x) {
    var v = x * drive;
    return clamp((diode(v, d) * wet + v * (1 - wet)) * gain, -1, 1);
  }
  var bx = 4, by = 23, bs = 46, mid = by + bs / 2;
  scr.text(2, 14, 'IN TO OUT');
  scr.frame(bx, by, bs + 1, bs + 1);
  scr.line(bx, mid, bx + bs, mid, 4);
  scr.line(bx + bs / 2, by, bx + bs / 2, by + bs, 4);
  var pts = [];
  for (var i = 0; i <= bs; i++) pts.push([bx + i, mid - out(i / bs * 2 - 1) * bs / 2]);
  scr.curve(pts);
  scr.line(58, 14, 58, 70, 2);
  var wx = 62, ww = 190, clean = [], made = [];
  for (var x = 0; x < ww; x++) {
    var s = 0.5 * Math.sin(x / ww * 4 * Math.PI);
    clean.push([wx + x, mid - s * bs / 2]);
    made.push([wx + x, mid - out(s) * bs / 2]);
  }
  scr.line(wx, mid, wx + ww, mid, 5);
  scr.curve(clean, 3);
  scr.curve(made);
  scr.text(wx, 14, 'TEST SINE -6DB');
  var gainDb = 20 * Math.log(Math.abs(out(0.05) - out(-0.05)) / 0.1 + 1e-6) / Math.LN10;
  scr.text(SW - 2, 14, (gainDb >= 0 ? '+' : '') + gainDb.toFixed(1) + 'DB', { align: 'right' });
}

var MODULE = {
  options: {
    mode: ['VIBRATO', 'CHORUS'],
    cap: ['220N', '100N', '47N', '22N'],
    lamp: ['MATCHED', 'STOCK', 'WIDE', 'DRIFT'],
    drive: ['100K', '47K', '22K', '10K'],
    diode: ['NONE', 'SILICON', 'GERM', 'LED'],
    stages: ['4', '6'],
    lfo_shape: ['SINE', 'TRI', 'SQUARE']
  },
  format: function (k, v) {
    if (k === 'speed') return fmtSpeed(v);
    if (k === 'lamp_lfo') return v > 0 ? fmtSpeed(v) : 'OFF';
    return null;
  },
  graphics: { response: response, sweep: sweep, cells: cells, circuit: circuit }
};

boot(MODULE);
})();
