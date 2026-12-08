"""Minimal Chrome DevTools Protocol driver (stdlib only).

Keeps one headless Chromium process and one page, renders the real page
(JavaScript included) and can click elements on it. This is what lets the
PS2 follow JS-only navigation without any site-specific code.
"""

import base64
import json
import os
import shutil
import socket
import struct
import subprocess
import tempfile
import time
import urllib.request


class WsError(Exception):
    pass


class WebSocket:
    """Tiny RFC6455 client: text frames, no extensions."""

    def __init__(self, url, timeout=30):
        # ws://host:port/path
        rest = url.split("://", 1)[1]
        hostport, _, path = rest.partition("/")
        host, _, port = hostport.partition(":")
        self.sock = socket.create_connection((host, int(port or 80)), timeout=timeout)
        key = base64.b64encode(os.urandom(16)).decode()
        req = (
            "GET /%s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\n"
            "Connection: Upgrade\r\nSec-WebSocket-Key: %s\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n" % (path, hostport, key)
        )
        self.sock.sendall(req.encode())
        head = b""
        while b"\r\n\r\n" not in head:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise WsError("websocket handshake failed")
            head += chunk
        if b" 101 " not in head.split(b"\r\n", 1)[0]:
            raise WsError("websocket upgrade rejected: %r" % head[:120])
        self.buf = head.split(b"\r\n\r\n", 1)[1]

    def _read(self, n):
        while len(self.buf) < n:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise WsError("websocket closed")
            self.buf += chunk
        out, self.buf = self.buf[:n], self.buf[n:]
        return out

    def send(self, text):
        data = text.encode("utf-8")
        header = bytearray([0x81])
        n = len(data)
        if n < 126:
            header.append(0x80 | n)
        elif n < 65536:
            header.append(0x80 | 126)
            header += struct.pack(">H", n)
        else:
            header.append(0x80 | 127)
            header += struct.pack(">Q", n)
        mask = os.urandom(4)
        header += mask
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(data))
        self.sock.sendall(bytes(header) + masked)

    def recv(self):
        while True:
            b1, b2 = self._read(2)
            opcode = b1 & 0x0F
            fin = b1 & 0x80
            masked = b2 & 0x80
            length = b2 & 0x7F
            if length == 126:
                length = struct.unpack(">H", self._read(2))[0]
            elif length == 127:
                length = struct.unpack(">Q", self._read(8))[0]
            mask = self._read(4) if masked else None
            payload = self._read(length)
            if mask:
                payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
            if opcode == 0x8:
                raise WsError("websocket closed by peer")
            if opcode == 0x9:
                self._send_pong(payload)
                continue
            if opcode in (0x1, 0x0):
                if fin:
                    return payload.decode("utf-8", "replace")
                # Reassemble fragmented text.
                chunks = [payload]
                while True:
                    b1, b2 = self._read(2)
                    n = b2 & 0x7F
                    if n == 126:
                        n = struct.unpack(">H", self._read(2))[0]
                    elif n == 127:
                        n = struct.unpack(">Q", self._read(8))[0]
                    if b2 & 0x80:
                        m = self._read(4)
                        part = self._read(n)
                        part = bytes(b ^ m[i % 4] for i, b in enumerate(part))
                    else:
                        part = self._read(n)
                    chunks.append(part)
                    if b1 & 0x80:
                        return b"".join(chunks).decode("utf-8", "replace")

    def _send_pong(self, payload):
        header = bytearray([0x8A])
        header.append(0x80 | len(payload))
        mask = os.urandom(4)
        header += mask
        self.sock.sendall(bytes(header) + bytes(
            b ^ mask[i % 4] for i, b in enumerate(payload)))

    def close(self):
        try:
            self.sock.close()
        except Exception:
            pass


class CdpBrowser:
    """One Chromium, one page, synchronous CDP calls."""

    def __init__(self, binary, port=None, timeout=30):
        self.binary = binary
        self.timeout = timeout
        self.port = port or 0
        self.proc = None
        self.ws = None
        self.page_id = None
        self.profile = None
        self._msg_id = 0

    # -- lifecycle --------------------------------------------------------
    def start(self):
        if self.ws is not None:
            return self
        self.profile = tempfile.mkdtemp(prefix="s2m-cdp-")
        exe_tail = ["--headless=new", "--no-sandbox", "--disable-gpu",
                    "--disable-dev-shm-usage", "--hide-scrollbars",
                    "--mute-audio", "--no-first-run",
                    "--disable-background-networking",
                    "--disable-features=Translate,MediaRouter",
                    "--user-data-dir=%s" % self.profile,
                    "--remote-debugging-port=0", "about:blank"]
        self.proc = subprocess.Popen(
            [self.binary] + exe_tail,
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        # Chromium prints the DevTools endpoint on stderr.
        deadline = time.time() + self.timeout
        ws_url = None
        while time.time() < deadline:
            line = self.proc.stderr.readline()
            if not line:
                break
            text = line.decode("utf-8", "replace").strip()
            if "DevTools listening on" in text:
                ws_url = text.split("on", 1)[1].strip()
                break
        if not ws_url:
            raise WsError("Chromium did not expose DevTools")
        # Reuse the initial about:blank page target.
        hostport = ws_url.split("://", 1)[1].split("/", 1)[0]
        base = "http://%s" % hostport
        page = None
        for _ in range(20):
            try:
                with urllib.request.urlopen(base + "/json/list", timeout=2) as r:
                    targets = json.loads(r.read().decode())
                for t in targets:
                    if t.get("type") == "page" and t.get("webSocketDebuggerUrl"):
                        page = t
                        break
            except Exception:
                pass
            if page:
                break
            time.sleep(0.25)
        if page is None:
            raise WsError("Chromium has no page target")
        self.page_id = page["id"]
        self.ws = WebSocket(page["webSocketDebuggerUrl"], timeout=self.timeout)
        self._call("Page.enable", {})
        self._call("Runtime.enable", {})
        try:
            self._call("Emulation.setDeviceMetricsOverride", {
                "width": 720, "height": 480,
                "deviceScaleFactor": 1, "mobile": False})
        except Exception:
            pass
        return self

    def stop(self):
        try:
            if self.ws:
                self.ws.close()
        except Exception:
            pass
        self.ws = None
        if self.proc:
            try:
                self.proc.terminate()
                self.proc.wait(timeout=5)
            except Exception:
                try:
                    self.proc.kill()
                except Exception:
                    pass
        self.proc = None
        if self.profile:
            shutil.rmtree(self.profile, ignore_errors=True)
            self.profile = None

    # -- protocol ---------------------------------------------------------
    def _call(self, method, params=None, timeout=None):
        ws = getattr(self, "ws", None) or getattr(self, "_ws", None)
        if ws is None:
            raise WsError("browser not started")
        self._msg_id += 1
        mid = self._msg_id
        ws.send(json.dumps({"id": mid, "method": method,
                            "params": params or {}}))
        deadline = time.time() + (timeout or self.timeout)
        while time.time() < deadline:
            msg = json.loads(ws.recv())
            if msg.get("id") == mid:
                if "error" in msg:
                    raise WsError("%s: %s" % (method, msg["error"]))
                return msg.get("result", {})
        raise WsError("timeout on %s" % method)

    def eval(self, expression, await_promise=False, timeout=None):
        res = self._call("Runtime.evaluate", {
            "expression": expression,
            "returnByValue": True,
            "awaitPromise": bool(await_promise),
        }, timeout=timeout)
        if res.get("exceptionDetails"):
            return None
        return res.get("result", {}).get("value")

    # -- page -------------------------------------------------------------
    def navigate(self, url, wait=2.0):
        self._call("Page.navigate", {"url": url})
        deadline = time.time() + self.timeout
        while time.time() < deadline:
            state = self.eval("document.readyState")
            if state == "complete":
                break
            time.sleep(0.25)
        if wait:
            time.sleep(wait)
        return self

    def prune(self):
        """Remove elements the real browser hides (menus, dialogs, popovers)."""
        return self.eval("""
(function(){
  var removed = 0;
  var all = document.querySelectorAll('body *');
  for (var i = all.length - 1; i >= 0; i--) {
    var el = all[i];
    if (!el.isConnected) continue;
    var cs = getComputedStyle(el);
    var r = el.getBoundingClientRect();
    var tiny = r.width <= 1 && r.height <= 1;
    var off = (cs.position === 'fixed' || cs.position === 'absolute') &&
              (r.right <= 0 || r.bottom <= 0 ||
               r.left >= window.innerWidth || r.top >= window.innerHeight);
    if (cs.display === 'none' || cs.visibility === 'hidden' ||
        parseFloat(cs.opacity) === 0 || tiny || off) {
      el.remove();
      removed++;
    }
  }
  return removed;
})()
""")

    def inject_styles(self):
        """Copy browser-computed extras into inline style attributes.

        libcss does not expose border-radius, box-shadow, filter, gap or grid
        columns, so the real browser writes them as inline declarations that
        the PS2 engine parses.
        """
        return self.eval("""
(function(){
  var count = 0;
  var all = document.querySelectorAll('body *');
  for (var i = 0; i < all.length; i++) {
    var el = all[i];
    var cs = getComputedStyle(el);
    var extra = [];
    if (cs.borderTopLeftRadius && cs.borderTopLeftRadius !== '0px')
      extra.push('border-radius:' + cs.borderTopLeftRadius);
    if (cs.boxShadow && cs.boxShadow !== 'none')
      extra.push('box-shadow:' + cs.boxShadow);
    if (cs.filter && cs.filter !== 'none')
      extra.push('filter:' + cs.filter);
    if (cs.gap && cs.gap !== 'normal' && cs.gap !== '0px')
      extra.push('gap:' + cs.gap);
    var disp = cs.display || '';
    if (disp.indexOf('flex') >= 0 || disp.indexOf('grid') >= 0) {
      if (cs.gridTemplateColumns && cs.gridTemplateColumns !== 'none')
        extra.push('grid-template-columns:' + cs.gridTemplateColumns);
      var kids = el.children;
      var inject = kids.length >= 2 && !el.closest('table');
      for (var k = 0; inject && k < kids.length && k < 8; k++) {
        var kw = getComputedStyle(kids[k]).width;
        if (kw && kw !== 'auto' && parseFloat(kw) > 0) {
          kids[k].setAttribute('style',
            (kids[k].getAttribute('style') || '') + ';width:' + kw);
        }
      }
    }
    if (extra.length) {
      el.setAttribute('style',
        (el.getAttribute('style') || '') + ';' + extra.join(';'));
      count++;
    }
  }
  return count;
})()
""")

    def rasterize_icons(self, base):
        """Replace small inline SVGs with PNG data URLs the PS2 can decode."""
        script = """
(function(){
  var svgs = Array.prototype.slice.call(document.querySelectorAll('svg')).slice(0, 16);
  var out = [];
  function done(i, data){ out[i] = data; }
  return Promise.all(svgs.map(function(el, idx){
    return new Promise(function(resolve){
      var r = el.getBoundingClientRect();
      if (r.width < 6 || r.height < 6 || r.width > 96 || r.height > 96) {
        return resolve(null);
      }
      var w = Math.round(r.width), h = Math.round(r.height);
      var clone = el.cloneNode(true);
      clone.setAttribute('xmlns', 'http://www.w3.org/2000/svg');
      var cs = getComputedStyle(el);
      clone.style.color = cs.color;
      clone.style.fill = cs.fill && cs.fill !== 'none' ? cs.fill : cs.color;
      clone.setAttribute('width', w);
      clone.setAttribute('height', h);
      var xml = new XMLSerializer().serializeToString(clone);
      var url = URL.createObjectURL(new Blob([xml], {type: 'image/svg+xml'}));
      var img = new Image();
      img.onload = function(){
        try {
          var c = document.createElement('canvas');
          c.width = w * 2; c.height = h * 2;
          var ctx = c.getContext('2d');
          ctx.drawImage(img, 0, 0, c.width, c.height);
          var data = c.toDataURL('image/png');
          var repl = document.createElement('img');
          repl.setAttribute('src', '__S2M_ICON_' + idx + '__');
          repl.setAttribute('width', String(w));
          repl.setAttribute('height', String(h));
          repl.setAttribute('alt', '');
          el.parentNode.replaceChild(repl, el);
          resolve(data);
        } catch (e) { resolve(null); }
      };
      img.onerror = function(){ resolve(null); };
      img.src = url;
    });
  })).then(function(list){ return list; });
})()
"""
        try:
            data = self.eval(script, await_promise=True, timeout=40)
        except Exception:
            return []
        return data or []

    def html(self):
        return self.eval("document.documentElement.outerHTML") or ""

    def url(self):
        return self.eval("location.href") or ""

    def click(self, index, fields=None, wait=3.0, text=None):
        payload = json.dumps(fields or {})
        wanted = json.dumps(text or "")
        script = """
(function(){
  var fields = %s;
  for (var k in fields) {
    var el = document.getElementById(k) ||
             document.querySelector('[name="'+k+'"]');
    if (el) {
      el.value = fields[k];
      if (el.tagName === 'SELECT') {
        el.dispatchEvent(new Event('change', {bubbles:true}));
      }
    }
  }
  var nodes = Array.prototype.slice.call(document.querySelectorAll(
    '[onclick], button, [role="button"], summary'));
  var el = null;
  if (%s) {
    for (var i = 0; i < nodes.length; i++) {
      var t = (nodes[i].innerText || nodes[i].textContent || '')
        .replace(/\\s+/g, ' ').trim();
      if (t === %s) { el = nodes[i]; break; }
    }
  }
  if (!el) el = nodes[%d];
  if (!el) return null;
  el.scrollIntoView({block:'center'});
  var r = el.getBoundingClientRect();
  return {x: r.left + r.width / 2, y: r.top + r.height / 2};
})()
""" % (payload, wanted, wanted, int(index))
        point = self.eval(script)
        if not point:
            return "missing"
        # A real (trusted) mouse click: some sites ignore synthetic .click().
        for kind in ("mouseMoved", "mousePressed", "mouseReleased"):
            params = {"type": kind, "x": point["x"], "y": point["y"],
                      "button": "left", "clickCount": 1}
            self._call("Input.dispatchMouseEvent", params)
        if wait:
            time.sleep(wait)
        return "clicked"
