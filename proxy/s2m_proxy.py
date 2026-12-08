#!/usr/bin/env python3
"""S2M smart PS2-adaptive HTTP/HTTPS forward proxy.

Zero-dependency Python 3.8+ standard library core so it runs immediately on
Linux and Windows. Optional enhancements are auto-detected at runtime:
  - Pillow (PIL): resizes oversized images and transcodes WebP/AVIF to
    JPEG/PNG compatible with S2M's stb_image decoder.
  - certifi: fallback CA bundle if OS certificates are missing.
  - Chromium / Chrome / Edge: only invoked when --js auto|always is enabled.

Defaults (matched with S2M Browser preconfiguration):
  - TCP 8080: HTTP forward proxy (terminates TLS for https:// URLs)
  - UDP 8081: LAN auto-discovery beacon ("S2M_PROXY_DISCOVER_V1")
  - Output adapted to PS2 limits (<=448 KB HTML, <=48 <img>, <=8 <style>)

Run:
  Linux:   ./proxy/start_proxy_linux.sh
  Windows: proxy\\start_proxy_windows.bat
  Manual:  python3 proxy/s2m_proxy.py --port 8080
  Test:    python3 proxy/s2m_proxy.py --selftest
"""

import argparse
import collections
import gzip
import html as html_mod
import http.client
import os
import re
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import zlib
from html.parser import HTMLParser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import base64
import json
import hashlib

try:
    import io
    from PIL import Image  # type: ignore
    HAS_PIL = True
except Exception:
    Image = None
    io = None
    HAS_PIL = False

try:
    import brotli  # type: ignore
    HAS_BROTLI = True
except Exception:
    brotli = None
    HAS_BROTLI = False

try:
    import certifi  # type: ignore
    HAS_CERTIFI = True
except Exception:
    certifi = None
    HAS_CERTIFI = False


sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from s2m_config import (  # noqa: E402
    DEFAULTS, ProxyConfig, RefererStore, UA_PROFILES,
    profile_headers, dest_for, normalize_html_text, expand_css_vars,
)
from s2m_browser import CdpBrowser  # noqa: E402


DEFAULT_PORT = DEFAULTS["port"]
DEFAULT_DISCOVER_PORT = DEFAULTS["discover_port"]
DISCOVER_MAGIC = b"S2M_PROXY_DISCOVER"
USER_AGENT = UA_PROFILES["chrome-desktop"]["ua"]

# Conservative defaults safely below S2M Browser hard limits:
#   HTML abort = 512 KB, H5_MAX_NODES = 20000, img tags = 64,
#   S2M_MAX_CSS_BLOCKS = 8, S2M_NET_MAX = 1 MB.
DEFAULT_CAPS = ProxyConfig().caps()

VOID_TAGS = frozenset({
    "area", "base", "br", "col", "embed", "hr", "img", "input",
    "link", "meta", "param", "source", "track", "wbr",
})

DROP_SUBTREE_TAGS = frozenset({
    "script", "svg", "template", "canvas", "video", "audio",
    "object", "embed", "math", "noscript",
})

KEEP_ATTRS = frozenset({
    "href", "src", "alt", "title", "id", "class", "style", "name", "value",
    "type", "action", "method", "checked", "selected", "disabled", "readonly",
    "rows", "cols", "size", "maxlength", "placeholder", "bgcolor", "background",
    "color", "border", "cellspacing", "cellpadding", "width", "height",
    "align", "valign", "colspan", "rowspan", "rel", "charset", "http-equiv",
    "content", "for", "multiple",
})

PRE_TAGS = frozenset({"pre", "textarea", "code", "style"})


def find_browser(preferred=None):
    if preferred:
        if os.path.isfile(preferred):
            return preferred
        found = shutil.which(preferred)
        if found:
            return found
    env = os.environ.get("S2M_BROWSER")
    if env:
        return env
    candidates = [
        "chromium", "chromium-browser", "google-chrome", "msedge",
        r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
        r"C:\Program Files\Google\Chrome\Application\chrome.exe",
    ]
    for name in candidates:
        found = shutil.which(name)
        if found:
            return found
        if os.path.isfile(name):
            return name
    return None


def get_lan_ips():
    ips = []
    # UDP connect trick does not transmit packets; it asks OS routing table.
    for target in (("1.1.1.1", 80), ("192.168.1.1", 80), ("10.0.0.1", 80)):
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.connect(target)
            ip = s.getsockname()[0]
            s.close()
            if ip and not ip.startswith("127.") and ip not in ips:
                ips.append(ip)
        except Exception:
            pass
    try:
        host = socket.gethostname()
        for info in socket.getaddrinfo(host, None, socket.AF_INET):
            ip = info[4][0]
            if ip and not ip.startswith("127.") and ip not in ips:
                ips.append(ip)
    except Exception:
        pass
    return ips


def parse_size_val(val: str, default: int) -> int:
    m = re.match(r"^(\d+)([km]?)$", val.strip().lower())
    if not m:
        return default
    n = int(m.group(1))
    if m.group(2) == "k":
        return n * 1024
    if m.group(2) == "m":
        return n * 1024 * 1024
    return n


def parse_caps(header_val: str, base=None) -> dict:
    caps = dict(base or DEFAULT_CAPS)
    if not header_val:
        return caps
    for part in header_val.split(";"):
        if "=" not in part:
            continue
        k, v = part.split("=", 1)
        k = k.strip().lower()
        v = v.strip()
        if k == "vw":
            vw = parse_size_val(v, caps["vw"])
            if 160 <= vw <= 1280:
                caps["vw"] = vw
        elif k == "html":
            hm = parse_size_val(v, 512 * 1024)
            # Leave safety headroom for proxy truncation banner and parsing.
            caps["html_max"] = max(32 * 1024, min(hm - 32 * 1024, 480 * 1024))
        elif k == "imgmax":
            im = parse_size_val(v, 64)
            caps["img_tags_max"] = max(4, min(im - 8, 56))
        elif k == "netmax":
            nm = parse_size_val(v, 1024 * 1024)
            caps["net_max"] = max(64 * 1024, min(nm - 32 * 1024, 992 * 1024))
    return caps


def clean_css(css_text: str, max_bytes: int) -> str:
    if not css_text:
        return ""
    # Strip comments, font-face/keyframes, and huge embedded data URIs.
    out = re.sub(r"/\*.*?\*/", "", css_text, flags=re.S)
    out = re.sub(r"@font-face\s*\{[^{}]*\}", "", out, flags=re.I | re.S)
    out = re.sub(r"@keyframes\s+[^{]+\{(?:[^{}]*\{[^{}]*\})*[^{}]*\}",
                 "", out, flags=re.I | re.S)
    out = re.sub(r"url\(\s*['\"]?data:[^)]+\)", "none", out, flags=re.I)
    out = expand_css_vars(out)
    out = re.sub(r"\s+", " ", out).strip()
    if len(out.encode("utf-8", "replace")) > max_bytes:
        out = out.encode("utf-8", "replace")[:max_bytes].decode("utf-8", "ignore")
    return out


def detect_charset(raw: bytes, content_type: str) -> str:
    if content_type:
        m = re.search(r"charset\s*=\s*['\"]?([A-Za-z0-9._-]+)", content_type, re.I)
        if m:
            return m.group(1).strip()
    head = raw[:4096].decode("latin-1", "ignore")
    m = re.search(r"<meta[^>]+charset\s*=\s*['\"]?\s*([A-Za-z0-9._-]+)", head, re.I)
    if m:
        return m.group(1).strip()
    return "utf-8"


def decode_html_bytes(raw: bytes, content_type: str) -> str:
    cs = detect_charset(raw, content_type)
    for enc in (cs, "utf-8", "cp1252", "latin-1"):
        try:
            return raw.decode(enc)
        except Exception:
            continue
    return raw.decode("utf-8", "replace")


class PS2Distiller(HTMLParser):
    """Stream-friendly HTML/CSS simplifier bounded by PS2 memory & engine limits."""

    def __init__(self, base_url: str, caps: dict, cfg=None):
        super().__init__(convert_charrefs=True)
        self.base_url = base_url
        self.caps = caps
        self.cfg = cfg
        self.strip_chrome = bool(cfg.get("strip_chrome")) if cfg else False
        self.out = []
        self.out_bytes = 0
        self.node_count = 0
        self.img_count = 0
        self.css_count = 0
        self.css_bytes = 0
        self.drop_stack = []
        self.open_stack = []
        self.in_style = False
        self.style_buf = []
        self.in_head = False
        self.saw_charset_meta = False
        self.truncated = False
        self.base_href = base_url

    def _emit(self, text: str):
        if not text:
            return
        b = len(text.encode("utf-8", "replace"))
        if self.out_bytes + b > self.caps["html_max"]:
            self.truncated = True
            return
        self.out.append(text)
        self.out_bytes += b

    def _check_budget(self) -> bool:
        if self.truncated:
            return False
        if self.node_count >= self.caps["nodes_max"] or \
                self.out_bytes >= self.caps["html_max"] - 512:
            self.truncated = True
            return False
        return True

    def _resolve_maybe(self, url: str) -> str:
        if url.startswith("//"):
            return urllib.parse.urlsplit(self.base_url).scheme + ":" + url
        if self.base_href and self.base_href != self.base_url and url:
            if not url.startswith(("http://", "https://", "#", "mailto:", "javascript:", "data:")):
                return urllib.parse.urljoin(self.base_href, url)
        return url

    def handle_decl(self, decl: str):
        if not self.truncated:
            self._emit("<!" + decl + ">\n")

    def handle_starttag(self, tag: str, attrs):
        t = tag.lower()
        if t == "noscript":
            # Unwrap <noscript> content since PS2 does not run JavaScript.
            return
        if self.drop_stack:
            if t not in VOID_TAGS:
                self.drop_stack.append(t)
            return
        if t == "details":
            amap0 = dict((k.lower(), v or "") for k, v in attrs)
            if "open" not in amap0:
                if t not in VOID_TAGS:
                    self.drop_stack.append(t)
                return
        if t not in VOID_TAGS:
            amap0 = dict((k.lower(), v or "") for k, v in attrs)
            if "hidden" in amap0 or amap0.get("aria-hidden", "").lower() == "true":
                self.drop_stack.append(t)
                return
        if t in ("script", "svg", "template", "canvas", "video", "audio",
                 "object", "embed", "math"):
            if t not in VOID_TAGS:
                self.drop_stack.append(t)
            if t in ("video", "audio"):
                self._emit(f"[{t}]")
            return
        if self.strip_chrome and t in ("nav", "aside", "footer"):
            if t not in VOID_TAGS:
                self.drop_stack.append(t)
            return
        if t == "iframe":
            if t not in VOID_TAGS:
                self.drop_stack.append(t)
            amap = dict((k.lower(), v or "") for k, v in attrs)
            src = amap.get("src", "").strip()
            if src.startswith(("http://", "https://")):
                esc = html_mod.escape(src, quote=True)
                self._emit(f'<p><a href="{esc}">[iframe: {html_mod.escape(src[:60])}]</a></p>')
            return
        if not self._check_budget():
            return
        if t == "style":
            self.in_style = True
            self.style_buf = []
            return

        amap = {}
        for k, v in attrs:
            if not k:
                continue
            kl = k.lower()
            if kl in amap:
                continue
            amap[kl] = v if v is not None else ""

        if t == "head":
            self.in_head = True
        if t == "base" and "href" in amap and amap["href"].strip():
            self.base_href = urllib.parse.urljoin(self.base_url, amap["href"].strip())
            return

        if t == "meta":
            he = amap.get("http-equiv", "").lower()
            if "charset" in amap or he == "content-type":
                if not self.saw_charset_meta:
                    self._emit('<meta charset="utf-8">')
                    self.saw_charset_meta = True
                return
            return

        if t == "link":
            rel = amap.get("rel", "").lower()
            if "stylesheet" not in rel.split():
                return

        if t == "img":
            src = amap.get("src", "").strip()
            if (not src or src.startswith("data:")) and amap.get("data-src"):
                src = amap["data-src"].strip()
            if (not src or src.startswith("data:")) and amap.get("data-lazy-src"):
                src = amap["data-lazy-src"].strip()
            alt = amap.get("alt", "").strip()
            if not src or src.startswith(("data:", "javascript:")):
                if alt:
                    self._emit(f"[{html_mod.escape(alt)}]")
                return
            # Drop 1x1 / 2x2 tracking pixels.
            try:
                w = int(re.sub(r"\D.*", "", amap.get("width", "")) or "0")
                h = int(re.sub(r"\D.*", "", amap.get("height", "")) or "0")
                if (0 < w <= 2) or (0 < h <= 2):
                    return
            except Exception:
                pass
            if self.img_count >= self.caps["img_tags_max"]:
                if alt:
                    self._emit(f"[{html_mod.escape(alt)}]")
                return
            self.img_count += 1
            amap["src"] = self._resolve_maybe(src)

        if t in ("a", "link") and "href" in amap:
            href = amap["href"].strip()
            if href.lower().startswith("javascript:"):
                amap["href"] = "#"
            else:
                amap["href"] = self._resolve_maybe(href)
        if t == "form" and "action" in amap:
            amap["action"] = self._resolve_maybe(amap["action"].strip())

        if "style" in amap and len(amap["style"]) > 256:
            amap["style"] = amap["style"][:256]

        parts = ["<", t]
        for k, v in amap.items():
            if k not in KEEP_ATTRS:
                continue
            if k in ("checked", "selected", "disabled", "readonly", "multiple") and v == "":
                parts.append(" " + k)
            else:
                parts.append(f' {k}="{html_mod.escape(v, quote=True)}"')
        parts.append(">")
        self.node_count += 1
        self._emit("".join(parts))
        if t == "head" and not self.saw_charset_meta:
            self._emit('<meta charset="utf-8">')
            self.saw_charset_meta = True
        if t not in VOID_TAGS:
            self.open_stack.append(t)

    def handle_endtag(self, tag: str):
        t = tag.lower()
        if t == "noscript":
            return
        if self.drop_stack:
            for i in range(len(self.drop_stack) - 1, -1, -1):
                if self.drop_stack[i] == t:
                    del self.drop_stack[i:]
                    break
            return
        if t == "style" and self.in_style:
            self.in_style = False
            raw_css = "".join(self.style_buf)
            self.style_buf = []
            if self.css_count < self.caps["css_blocks_max"] and \
                    self.css_bytes < self.caps["css_bytes_max"]:
                rem = self.caps["css_bytes_max"] - self.css_bytes
                cleaned = clean_css(raw_css, rem)
                if cleaned:
                    self.css_count += 1
                    self.css_bytes += len(cleaned.encode("utf-8", "replace"))
                    self._emit(f"<style>{cleaned}</style>")
            return
        if t in VOID_TAGS or self.truncated:
            return
        if t == "head":
            self.in_head = False
        if t in self.open_stack:
            while self.open_stack:
                top = self.open_stack.pop()
                self._emit(f"</{top}>")
                if top == t:
                    break

    def handle_data(self, data: str):
        if self.drop_stack:
            return
        if self.in_style:
            self.style_buf.append(data)
            return
        if self.truncated or not data:
            return
        if not any(tag in PRE_TAGS for tag in self.open_stack):
            # Collapse long runs of whitespace without dropping single spaces.
            if data.isspace():
                data = " "
            else:
                data = re.sub(r"[ \t\r\n]+", " ", data)
        self.node_count += 1
        self._emit(html_mod.escape(data, quote=False))

    def finish(self) -> bytes:
        was_truncated = self.truncated
        # Allow closing tags + notice even when html_max hit.
        self.caps = dict(self.caps)
        self.caps["html_max"] = self.caps["html_max"] + 4096
        self.truncated = False
        while self.open_stack:
            top = self.open_stack[-1]
            if top in ("body", "html") and was_truncated:
                self._emit("<hr><p><small>[S2M Proxy: page truncated for PS2 memory]</small></p>")
                was_truncated = False
            self.open_stack.pop()
            self._emit(f"</{top}>")
        if was_truncated:
            self._emit("<hr><p><small>[S2M Proxy: page truncated for PS2 memory]</small></p>")
        text = "".join(self.out)
        if not self.saw_charset_meta:
            text = '<meta charset="utf-8">\n' + text
        return text.encode("utf-8", "replace")


def distill_html(raw: bytes, content_type: str, base_url: str, caps: dict,
                 cfg=None) -> bytes:
    text = decode_html_bytes(raw, content_type)
    parser = PS2Distiller(base_url, caps, cfg)
    parser.feed(text)
    parser.close()
    out = parser.finish()
    if cfg is not None:
        out = normalize_html_text(out, cfg).encode("utf-8", "replace")
    return out


def looks_like_js_shell(html_bytes: bytes) -> bool:
    """Heuristic: is the useful content produced by JavaScript at runtime?

    Covers empty SPA roots, hydration markers and small scripted pages whose
    visible text is too short to be the final document (lists, cards, search
    results rendered by fetch()).
    """
    if len(html_bytes) > 256 * 1024:
        return False
    s = html_bytes.decode("utf-8", "ignore").lower()
    if "<script" not in s:
        return False
    stripped = re.sub(r"<(script|style)[^>]*>.*?</\1>", " ", s, flags=re.S)
    stripped = re.sub(r"<[^>]+>", " ", stripped)
    stripped = re.sub(r"\s+", " ", stripped).strip()
    has_root = ('id="root"' in s or "id='root'" in s or
                'id="app"' in s or "id='app'" in s or "__next" in s or
                "data-reactroot" in s or "ng-app" in s or "svelte-" in s)
    if has_root and len(stripped) < 400:
        return True
    if len(stripped) < 1200:
        return True
    # JS-only navigation: handlers instead of links, or javascript: hrefs.
    if len(stripped) < 4000 and ("onclick=" in s or "javascript:" in s):
        return True
    return False


def render_with_browser(browser_bin: str, url: str, timeout: int = 25,
                        virtual_time: int = 5000) -> bytes:
    profile = tempfile.mkdtemp(prefix="s2m-proxy-")
    cmd = [
        browser_bin, "--headless=new", "--no-sandbox", "--disable-gpu",
        "--disable-dev-shm-usage", "--hide-scrollbars",
        f"--virtual-time-budget={int(virtual_time)}", "--timeout=20000",
        f"--user-data-dir={profile}", "--dump-dom", url,
    ]
    try:
        p = subprocess.run(cmd, capture_output=True, timeout=timeout)
        if p.returncode != 0 and not p.stdout:
            raise RuntimeError(p.stderr.decode("utf-8", "replace")[-300:])
        return p.stdout
    except subprocess.TimeoutExpired:
        raise RuntimeError("Browser JS timeout")
    finally:
        shutil.rmtree(profile, ignore_errors=True)


def adapt_image(data: bytes, ctype: str, caps: dict, cfg=None):
    """Resize/transcode images so stb_image on PS2 decodes them within budget.

    The compression ``level`` (off/low/medium/high/ultra) controls the target
    height, JPEG quality and byte budget. Images already small enough are
    passed through untouched, so quality is only traded when it is needed.
    """
    ct_low = (ctype or "").split(";")[0].strip().lower()
    supported = ("image/jpeg", "image/jpg", "image/png", "image/gif", "image/bmp")

    level = cfg.get("image_level") if cfg else "medium"
    if cfg is None:
        max_w, max_h, quality, max_bytes = caps.get("vw", 720), caps.get("img_max_h", 360), 80, 0
        skip_kb, keep_png = 0, False
    else:
        max_w, max_h = cfg.image_max_w(), cfg.image_max_h()
        quality, max_bytes = cfg.image_quality(), cfg.image_max_bytes()
        skip_kb, keep_png = cfg.get("img_skip_kb"), cfg.get("keep_png")

    if not HAS_PIL:
        if ct_low and ct_low not in supported and not ct_low.startswith("application/octet-stream"):
            return None, ct_low
        if len(data) > caps["net_max"]:
            return None, ct_low
        return data, (ct_low or "image/jpeg")

    if ct_low == "image/svg+xml" or data.lstrip()[:64].lower().startswith((b"<svg", b"<?xml")):
        return None, "image/svg+xml"

    # Tiny images are not worth a re-encode.
    if skip_kb and len(data) <= skip_kb * 1024 and ct_low in supported:
        return data, ct_low

    try:
        img = Image.open(io.BytesIO(data))
        w, h = img.size
        if level == "off":
            needs_resize = False
            budget_hit = False
            needs_transcode = ct_low not in supported or len(data) > caps["net_max"]
        else:
            needs_resize = (max_w and w > max_w) or (max_h and h > max_h)
            budget_hit = bool(max_bytes and len(data) > max_bytes)
            needs_transcode = ct_low not in supported or len(data) > 320 * 1024 or budget_hit
        if not needs_resize and not needs_transcode:
            return data, (ct_low or "image/png")

        if needs_resize:
            scale = 1.0
            if max_w:
                scale = min(scale, max_w / float(w))
            if max_h:
                scale = min(scale, max_h / float(h))
            scale = min(scale, 1.0)
            nw = max(1, int(round(w * scale)))
            nh = max(1, int(round(h * scale)))
            img = img.resize((nw, nh), Image.Resampling.LANCZOS)

        has_alpha = (img.mode in ("RGBA", "LA", "PA")) or (
            img.mode == "P" and "transparency" in img.info
        )
        buf = io.BytesIO()
        if has_alpha or keep_png:
            if has_alpha:
                img = img.convert("RGBA")
            else:
                img = img.convert("RGB")
            img.save(buf, format="PNG", optimize=True)
            out_ct = "image/png"
        else:
            img.convert("RGB").save(buf, format="JPEG", quality=quality,
                                    optimize=True, progressive=False)
            out_ct = "image/jpeg"
        adapted = buf.getvalue()
        # Never return something bigger than the original.
        if len(adapted) >= len(data) and ct_low in supported:
            return data, ct_low
        return adapted, out_ct
    except Exception:
        if ct_low in supported and len(data) <= caps["net_max"]:
            return data, ct_low
        return None, ct_low


class AssetCache:
    """Thread-safe bounded LRU cache for distilled pages and adapted assets."""

    def __init__(self, max_bytes: int = 32 * 1024 * 1024, ttl_sec: int = 180):
        self.max_bytes = max_bytes
        self.ttl_sec = ttl_sec
        self.total_bytes = 0
        self.entries = collections.OrderedDict()
        self.lock = threading.Lock()

    def get(self, key):
        now = time.time()
        with self.lock:
            item = self.entries.get(key)
            if item is None:
                return None
            ts, val = item
            if now - ts > self.ttl_sec:
                self.total_bytes -= len(val[2])
                del self.entries[key]
                return None
            self.entries.move_to_end(key)
            return val

    def put(self, key, status: int, headers: list, body: bytes):
        if len(body) > self.max_bytes // 4:
            return
        with self.lock:
            if key in self.entries:
                _, old = self.entries.pop(key)
                self.total_bytes -= len(old[2])
            while self.total_bytes + len(body) > self.max_bytes and self.entries:
                _, (_, old) = self.entries.popitem(last=False)
                self.total_bytes -= len(old[2])
            self.entries[key] = (time.time(), (status, headers, body))
            self.total_bytes += len(body)


def _b64(text):
    return base64.urlsafe_b64encode(text.encode("utf-8")).decode().rstrip("=")


def _unb64(text):
    pad = "=" * (-len(text) % 4)
    return base64.urlsafe_b64decode(text + pad).decode("utf-8", "replace")


def build_actions_html(actions, fields, base, url, history=None):
    """Turn JS-only controls into plain links/forms the PS2 can activate."""
    if not actions:
        return ""
    import html as _h
    enc = _b64(url)
    hist = list(history or [])
    enc_hist = _b64(json.dumps(hist, separators=(",", ":"))) if hist else ""
    seen = set()
    picked = []
    for a in actions:
        text = (a.get("t") or "").strip()
        if not text or text in seen:
            continue
        seen.add(text)
        picked.append(a)
        if len(picked) >= (8 if fields else 24):
            break
    if not picked:
        return ""
    out = ["<hr><h3>Acciones de la página</h3>"]
    if fields:
        out.append("<p>Completá los campos y elegí una acción:</p>")
        for a in picked:
            out.append('<form method="get" action="%s/__s2m/click">' % base)
            out.append('<input type="hidden" name="u" value="%s">' % enc)
            out.append('<input type="hidden" name="i" value="%d">' % a["i"])
            out.append('<input type="hidden" name="t" value="%s">'
                       % _h.escape(a["t"], quote=True))
            if enc_hist:
                out.append('<input type="hidden" name="p" value="%s">'
                           % enc_hist)
            for k, v in list(fields.items())[:8]:
                v = str(v)[:200]
                out.append('<p><label>%s</label> '
                           '<input type="text" name="f_%s" value="%s"></p>'
                           % (_h.escape(k), _h.escape(k), _h.escape(v, quote=True)))
            out.append('<p><button type="submit">%s</button></p>'
                       % _h.escape(a["t"]))
            out.append("</form>")
    else:
        out.append("<ul>")
        for a in picked:
            href = ('%s/__s2m/click?u=%s&amp;i=%d&amp;t=%s'
                    % (base, enc, a["i"],
                       urllib.parse.quote(a["t"], safe="")))
            if enc_hist:
                href += '&amp;p=%s' % enc_hist
            out.append('<li><a href="%s">%s</a></li>'
                       % (href, _h.escape(a["t"])))
        out.append("</ul>")
    return "".join(out)


def inject_actions(html, actions, fields, base, url, history=None, cfg=None):
    extra = build_actions_html(actions, fields, base, url, history)
    if extra and cfg is not None:
        extra = normalize_html_text(extra, cfg)
    if not extra:
        return html
    if isinstance(html, bytes):
        html = html.decode("utf-8", "replace")
    if "</body>" in html:
        return html.replace("</body>", extra + "</body>", 1)
    return html + extra


class ProxyState:
    def __init__(self, args, ssl_ctx, cfg=None):
        self.args = args
        self.cfg = cfg or ProxyConfig()
        self.ssl_ctx = ssl_ctx
        self.browser = find_browser(self.cfg.get("browser_path"))
        self.cdp = None
        self.cdp_lock = threading.Lock()
        self.cache = AssetCache(
            max_bytes=max(0, self.cfg.get("cache_mb")) * 1024 * 1024,
            ttl_sec=self.cfg.get("cache_ttl"),
        )
        self.referers = RefererStore()
        self.icons = {}
        self.logs = collections.deque(maxlen=max(20, self.cfg.get("log_lines")))
        self.lock = threading.Lock()
        self.stats = {
            "requests": 0,
            "https": 0,
            "cache_hits": 0,
            "bytes_in": 0,
            "bytes_out": 0,
            "images": 0,
            "images_in": 0,
            "images_out": 0,
            "blocked": 0,
            "retries": 0,
            "errors": 0,
            "js_pages": 0,
            "actions": 0,
        }
        self.started = time.time()

    def inc(self, **kw):
        with self.lock:
            for k, v in kw.items():
                self.stats[k] = self.stats.get(k, 0) + v

    def log(self, message):
        line = time.strftime("%H:%M:%S ") + message
        self.logs.append(line)
        if not self.cfg.get("quiet"):
            sys.stderr.write("[s2m] %s\n" % message)

    # -- JavaScript rendering through a real browser ----------------------
    def _ensure_cdp(self):
        if self.cdp is not None:
            return self.cdp
        if not self.browser:
            return None
        self.cdp = CdpBrowser(self.browser).start()
        return self.cdp

    def _collect(self, cdp):
        actions = cdp.eval(
            "Array.prototype.slice.call(document.querySelectorAll("
            "'[onclick], button, [role=\"button\"], summary'))"
            ".map(function(e,i){var t=(e.innerText||e.textContent||'')"
            ".replace(/\\s+/g,' ').trim();return {i:i,t:t};})"
            ".filter(function(a){return a.t.length>0;})") or []
        fields = cdp.eval(
            "(function(){var out={};var els=document.querySelectorAll("
            "'input, textarea, select');for(var i=0;i<els.length;i++){"
            "var e=els[i];var k=e.id||e.name;if(!k)continue;"
            "var t=(e.type||'').toLowerCase();"
            "if(t==='hidden'||t==='submit'||t==='button'||t==='image')continue;"
            "out[k]=e.value;}return out;})()") or {}
        return actions, fields

    def js_render(self, url, base=""):
        with self.cdp_lock:
            cdp = self._ensure_cdp()
            if cdp is None:
                return None
            try:
                cdp.navigate(url, wait=2.5)
                cdp.prune()
                cdp.inject_styles()
                icons = cdp.rasterize_icons(base) if base else []
                html = cdp.html()
                html = self._store_icons(html, icons, base)
                final = cdp.url() or url
                actions, fields = self._collect(cdp)
            except Exception as e:
                self.log("CDP render failed: %s" % e)
                try:
                    cdp.stop()
                except Exception:
                    pass
                self.cdp = None
                return None
        self.inc(js_pages=1, actions=len(actions))
        return html, final, actions, fields

    def js_click(self, url, index, fields, text=None, history=None, base=""):
        with self.cdp_lock:
            cdp = self._ensure_cdp()
            if cdp is None:
                return None
            try:
                cdp.navigate(url, wait=4.0)
                for step in (history or []):
                    if not isinstance(step, dict):
                        continue
                    cdp.click(int(step.get("i", 0)),
                              fields=step.get("f") or {},
                              wait=1.6,
                              text=step.get("t") or None)
                cdp.click(index, fields=fields, wait=3.0, text=text)
                final = cdp.url() or url
                if final != url:
                    cdp.navigate(final, wait=3.0)
                cdp.prune()
                cdp.inject_styles()
                icons = cdp.rasterize_icons(base) if base else []
                html = cdp.html()
                html = self._store_icons(html, icons, base)
                final = cdp.url() or final
                actions, page_fields = self._collect(cdp)
            except Exception as e:
                self.log("CDP click failed: %s" % e)
                return None
        self.inc(js_pages=1, actions=len(actions))
        return html, final, actions, page_fields

    def _store_icons(self, html, data_urls, base):
        if not data_urls:
            return html
        if len(self.icons) > 300:
            self.icons.clear()
        for i, data in enumerate(data_urls):
            if not data or "," not in data:
                continue
            try:
                raw = base64.b64decode(data.split(",", 1)[1])
            except Exception:
                continue
            h = hashlib.sha1(raw).hexdigest()[:16]
            self.icons[h] = raw
            html = html.replace("__S2M_ICON_%d__" % i,
                                "%s/__s2m/icon/%s.png" % (base, h))
        return html

    def close(self):
        if self.cdp is not None:
            try:
                self.cdp.stop()
            except Exception:
                pass
            self.cdp = None

    def snapshot(self):
        with self.lock:
            st = dict(self.stats)
        st["uptime"] = int(time.time() - self.started)
        st["saved"] = max(0, st["bytes_in"] - st["bytes_out"])
        st["log"] = list(self.logs)
        return st


def make_ssl_context(insecure: bool = False):
    if insecure:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        ctx.check_hostname = False
        ctx.verify_mode = ssl.CERT_NONE
        return ctx
    if HAS_CERTIFI:
        try:
            return ssl.create_default_context(cafile=certifi.where())
        except Exception:
            pass
    return ssl.create_default_context()


def decompress_body(raw: bytes, encoding: str) -> bytes:
    enc = (encoding or "").strip().lower()
    if enc == "gzip":
        return gzip.decompress(raw)
    if enc == "deflate":
        try:
            return zlib.decompress(raw)
        except Exception:
            return zlib.decompress(raw, -zlib.MAX_WBITS)
    if enc == "br" and HAS_BROTLI:
        return brotli.decompress(raw)
    return raw


def _decode_mojibake(text):
    """Undo latin-1/UTF-8 double decoding from the client request line."""
    try:
        return text.encode("latin-1").decode("utf-8")
    except (UnicodeEncodeError, UnicodeDecodeError):
        return text


def _quote_target(path, query=""):
    """Percent-encode a request target so http.client never sees raw UTF-8."""
    safe_path = "/%:@!$&'()*+,;=~[]-._"
    safe_query = "=&%:@!$'()*+,;~[]-._"
    out = urllib.parse.quote(_decode_mojibake(path or "/"), safe=safe_path)
    if query:
        out += "?" + urllib.parse.quote(_decode_mojibake(query), safe=safe_query)
    return out


def fetch_upstream(method: str, url: str, req_headers: dict, req_body: bytes,
                   ssl_ctx, timeout: int = 20, max_bytes: int = 6 * 1024 * 1024,
                   base_headers=None):
    u = urllib.parse.urlsplit(url)
    scheme = u.scheme.lower()
    host = u.hostname or ""
    try:
        host = host.encode("idna").decode("ascii")
    except Exception:
        pass
    port = u.port or (443 if scheme == "https" else 80)
    path = _quote_target(u.path or "/", u.query)

    if scheme == "https":
        conn = http.client.HTTPSConnection(host, port, timeout=timeout, context=ssl_ctx)
    elif scheme == "http":
        conn = http.client.HTTPConnection(host, port, timeout=timeout)
    else:
        raise ValueError(f"Unsupported scheme: {scheme}")

    default_port = 443 if scheme == "https" else 80
    host_hdr = host if port == default_port else "%s:%d" % (host, port)

    out_headers = dict(base_headers or profile_headers(
        ProxyConfig(), referer=req_headers.get("Referer") or None,
        dest=dest_for(req_headers.get("Content-Type", ""), url)))
    out_headers["Host"] = host_hdr
    for k in ("Cookie", "Content-Type", "Referer", "Origin"):
        if req_headers.get(k):
            out_headers[k] = req_headers[k]
    if req_body is not None:
        out_headers["Content-Length"] = str(len(req_body))

    try:
        conn.request(method, path, body=req_body, headers=out_headers)
        resp = conn.getresponse()
        chunks = []
        total = 0
        while True:
            chunk = resp.read(65536)
            if not chunk:
                break
            total += len(chunk)
            if total > max_bytes:
                chunks.append(chunk[:max(0, max_bytes - (total - len(chunk)))])
                break
            chunks.append(chunk)
        raw = b"".join(chunks)
        cenc = resp.getheader("Content-Encoding", "")
        if cenc:
            try:
                raw = decompress_body(raw, cenc)
            except Exception:
                pass
        hdrs = []
        for k, v in resp.getheaders():
            kl = k.lower()
            if kl in ("content-length", "content-encoding", "transfer-encoding",
                      "connection", "keep-alive", "upgrade", "alt-svc"):
                continue
            hdrs.append((k, v))
        return resp.status, hdrs, raw
    finally:
        conn.close()


def render_status_page(state: ProxyState, port: int, dport: int) -> bytes:
    ips = get_lan_ips()
    ip_list = ", ".join(f"{ip}:{port}" for ip in ips) if ips else f"127.0.0.1:{port}"
    with state.lock:
        st = dict(state.stats)
    cfg = state.cfg
    saved = max(0, st["bytes_in"] - st["bytes_out"])
    html_text = f"""<!doctype html>
<html><head><meta charset="utf-8"><title>S2M Proxy Ready</title>
<style>
body{{font-family:sans-serif;background:#202124;color:#e8eaed;margin:16px}}
h1{{color:#8ab4f8}} table{{border-collapse:collapse}}
td,th{{border:1px solid #3c4043;padding:6px 10px;text-align:left}}
a{{color:#8ab4f8}}
</style></head>
<body>
<h1>S2M Smart Proxy</h1>
<p>PS2-adaptive HTTP &amp; HTTPS forward proxy running.</p>
<table>
<tr><th>LAN Endpoint</th><td>{html_mod.escape(ip_list)}</td></tr>
<tr><th>UDP Discovery</th><td>0.0.0.0:{dport}</td></tr>
<tr><th>Image level</th><td>{html_mod.escape(str(cfg.get("image_level")))} (Pillow: {"yes" if HAS_PIL else "no"})</td></tr>
<tr><th>Browser profile</th><td>{html_mod.escape(str(cfg.get("ua_profile")))}</td></tr>
<tr><th>Text mode</th><td>{html_mod.escape(str(cfg.get("text_mode")))}</td></tr>
<tr><th>JS Mode</th><td>{html_mod.escape(str(cfg.get("js")))} ({html_mod.escape(state.browser or "no browser")})</td></tr>
<tr><th>Requests / HTTPS / Cache</th><td>{st["requests"]} / {st["https"]} / {st["cache_hits"]}</td></tr>
<tr><th>Images adapted</th><td>{st.get("images", 0)}</td></tr>
<tr><th>Blocked / retried</th><td>{st.get("blocked", 0)} / {st.get("retries", 0)}</td></tr>
<tr><th>PS2 Bandwidth Saved</th><td>{saved // 1024} KB</td></tr>
</table>
<h2>Quick Test Links</h2>
<ul>
<li><a href="http://info.cern.ch/">HTTP: info.cern.ch</a></li>
<li><a href="http://theoldnet.com/lite">HTTP: theoldnet.com/lite</a></li>
<li><a href="https://example.com/">HTTPS: example.com</a></li>
</ul>
</body></html>"""
    return html_text.encode("utf-8")


class S2MProxyHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    state: ProxyState = None

    def log_message(self, fmt, *args):
        if not self.state.cfg.get("quiet"):
            sys.stderr.write("[s2m] %s\n" % (fmt % args))

    def _is_origin_status(self) -> bool:
        return not self.path.startswith(("http://", "https://"))

    def _send_bytes(self, status: int, hdrs: list, body: bytes):
        self.send_response(status)
        has_ct = False
        for k, v in hdrs:
            if k.lower() == "content-type":
                has_ct = True
            if k.lower() == "location":
                self.send_header("Location", v)
            elif k.lower() == "set-cookie":
                self.send_header("Set-Cookie", v)
            elif k.lower() == "content-type":
                self.send_header("Content-Type", v)
        if not has_ct:
            self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("X-S2M-Proxy", "ps2-adaptive/1.0")
        self.send_header("Connection", "close")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def _self_base(self):
        try:
            ip, port = self.connection.getsockname()[:2]
        except Exception:
            ip, port = "127.0.0.1", self.server.server_port
        if ip in ("0.0.0.0", "::"):
            ips = get_lan_ips()
            ip = ips[0] if ips else "127.0.0.1"
        return "http://%s:%d" % (ip, port)

    def _click_query(self):
        split = urllib.parse.urlsplit(self.path)
        if split.scheme in ("http", "https"):
            return split.query
        return self.path.split("?", 1)[1] if "?" in self.path else ""

    def _handle_click(self):
        qs = urllib.parse.parse_qs(self._click_query())
        url = _unb64(qs.get("u", [""])[0]) if qs.get("u") else ""
        try:
            index = int(qs.get("i", ["0"])[0] or 0)
        except ValueError:
            index = 0
        text = qs.get("t", [""])[0] or None
        history = []
        if qs.get("p"):
            try:
                history = json.loads(_unb64(qs.get("p", [""])[0]))
                if not isinstance(history, list):
                    history = []
            except Exception:
                history = []
        fields = {}
        for key, values in qs.items():
            if key.startswith("f_") and values:
                fields[key[2:]] = values[0]
        if not url.startswith(("http://", "https://")):
            self._send_bytes(400, [("Content-Type", "text/plain")],
                             b"bad click target")
            return
        out = self.state.js_click(url, index, fields, text, history,
                                  self._self_base())
        if out is None:
            body = ("<html><body><h1>No se pudo ejecutar la acción</h1>"
                    "<p>Revisá que Chromium esté disponible.</p></body></html>")
            self._send_bytes(502, [("Content-Type", "text/html; charset=utf-8")],
                             body.encode("utf-8"))
            return
        html, final, actions, page_fields = out
        caps = parse_caps(self.headers.get("X-S2M-Caps", ""), self.state.cfg.caps())
        body = distill_html(html.encode("utf-8", "replace"),
                            "text/html; charset=utf-8", final, caps,
                            self.state.cfg)
        new_hist = list(history)[:6] + [({"i": index, "t": text, "f": fields}
                                         if text or fields else {"i": index})]
        body = inject_actions(body, actions, page_fields,
                              self._self_base(), final, new_hist[-6:],
                              self.state.cfg)
        self.state.log("CLICK %s -> %s" % (url[:70], final[:70]))
        self._send_bytes(200, [("Content-Type", "text/html; charset=utf-8")],
                         body if isinstance(body, bytes) else body.encode("utf-8"))

    def _handle_proxy(self, method: str):
        split_path = urllib.parse.urlsplit(self.path)
        click_path = (split_path.path if split_path.scheme else
                      self.path.split("?", 1)[0])
        if click_path.startswith("/__s2m/icon/"):
            name = click_path.rsplit("/", 1)[-1]
            if name.endswith(".png"):
                name = name[:-4]
            data = self.state.icons.get(name)
            if data:
                self._send_bytes(200, [("Content-Type", "image/png"),
                                       ("Cache-Control", "max-age=3600")], data)
            else:
                self.send_error(404, "icon not found")
            return
        if click_path == "/__s2m/click":
            self._handle_click()
            return
        if self._is_origin_status():
            if self.path in ("/", "/status", "/health"):
                body = render_status_page(
                    self.state, self.server.server_port,
                    self.state.cfg.get("discover_port")
                )
                self._send_bytes(200, [("Content-Type", "text/html; charset=utf-8")], body)
            else:
                self.send_error(400, "S2M forward proxy requires an absolute http:// or https:// URL")
            return

        target = self.path
        cfg = self.state.cfg
        parts = urllib.parse.urlsplit(target)
        host = (parts.hostname or "").lower()
        netloc = (parts.netloc or "").lower()

        if cfg.is_blocked(host) or cfg.is_blocked(netloc):
            self.state.inc(blocked=1, requests=1)
            self.state.log("BLOCK %s" % target[:120])
            body = ("<html><body><h1>Blocked by S2M proxy</h1>"
                    "<p>%s is on the local block list.</p></body></html>"
                    % html_mod.escape(netloc or host)).encode("utf-8")
            self._send_bytes(403, [("Content-Type", "text/html; charset=utf-8")], body)
            return

        caps = parse_caps(self.headers.get("X-S2M-Caps", ""), cfg.caps())
        self.state.inc(requests=1, https=1 if target.startswith("https://") else 0)

        req_body = None
        if method in ("POST", "PUT"):
            try:
                clen = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                clen = 0
            clen = max(0, min(clen, 512 * 1024))
            req_body = self.rfile.read(clen) if clen > 0 else b""

        cache_key = None
        if method == "GET" and not self.headers.get("Cookie"):
            cache_key = (target, caps["vw"], cfg.get("js"),
                         cfg.get("image_level"), cfg.get("image_quality"),
                         cfg.get("text_mode"), bool(cfg.get("strip_chrome")),
                         cfg.get("ua_profile"), cfg.get("custom_ua"))
            cached = self.state.cache.get(cache_key)
            if cached is not None:
                self.state.inc(cache_hits=1)
                self._send_bytes(*cached)
                return

        dest = dest_for("", target)
        referer = None
        if cfg.get("referer_chain"):
            referer = self.headers.get("Referer") or self.state.referers.get(target)
        base_headers = profile_headers(cfg, referer=referer, dest=dest)
        if HAS_BROTLI:
            base_headers["Accept-Encoding"] = "gzip, deflate, br"

        try:
            req_hdrs = {
                "Cookie": self.headers.get("Cookie", ""),
                "Content-Type": self.headers.get("Content-Type", ""),
                "Referer": referer or "",
            }
            status, hdrs, raw = fetch_upstream(
                method, target, req_hdrs, req_body, self.state.ssl_ctx,
                timeout=cfg.get("upstream_timeout"),
                max_bytes=cfg.get("upstream_max"),
                base_headers=base_headers,
            )
            # Bot walls often reject a single fingerprint: retry once with a
            # different browser profile before giving up.
            if (status in (403, 405, 429, 503) and cfg.get("retry_blocked")
                    and method in ("GET", "HEAD")):
                alt = profile_headers(cfg, referer=referer, dest=dest)
                alt_name = ("firefox-desktop"
                            if cfg.get("ua_profile") != "firefox-desktop"
                            else "chrome-desktop")
                alt["User-Agent"] = UA_PROFILES[alt_name]["ua"]
                for k in ("sec-ch-ua", "sec-ch-ua-mobile", "sec-ch-ua-platform"):
                    alt.pop(k, None)
                status, hdrs, raw = fetch_upstream(
                    method, target, req_hdrs, req_body, self.state.ssl_ctx,
                    timeout=cfg.get("upstream_timeout"),
                    max_bytes=cfg.get("upstream_max"),
                    base_headers=alt,
                )
                self.state.inc(retries=1)
                self.state.log("RETRY %s -> %s (%s)" % (status, target[:90], alt_name))
            self.state.inc(bytes_in=len(raw))
        except Exception as e:
            self.state.inc(errors=1)
            self.state.log("ERROR %s (%s)" % (target[:90], e))
            msg = f"<html><body><h1>Proxy Error</h1><p>{html_mod.escape(str(e))}</p></body></html>"
            self._send_bytes(502, [("Content-Type", "text/html; charset=utf-8")],
                             msg.encode("utf-8"))
            return

        # Pass 3xx redirects straight to S2M so client keeps final_url & cookies.
        if 300 <= status < 400:
            self.state.inc(bytes_out=len(raw))
            self._send_bytes(status, hdrs, raw)
            return

        ctype = ""
        for k, v in hdrs:
            if k.lower() == "content-type":
                ctype = v
                break
        ct_main = ctype.split(";")[0].strip().lower()
        out_hdrs = [(k, v) for k, v in hdrs if k.lower() != "content-type"]

        if ct_main.startswith("image/"):
            adapted, new_ct = adapt_image(raw, ctype, caps, cfg)
            if adapted is None:
                self.state.inc(bytes_out=len(raw))
                self._send_bytes(415, [("Content-Type", "text/plain")], b"unsupported image")
                return
            out_hdrs.append(("Content-Type", new_ct))
            out_body = adapted
            self.state.inc(images=1, images_in=len(raw), images_out=len(out_body))
        elif ct_main in ("text/css",):
            cleaned = clean_css(decode_html_bytes(raw, ctype), caps["css_bytes_max"])
            out_hdrs.append(("Content-Type", "text/css; charset=utf-8"))
            out_body = cleaned.encode("utf-8")
        elif ("html" in ct_main or
              (ct_main == "" and raw.lstrip()[:1] == b"<")):
            js_mode = cfg.get("js")
            js_actions = None
            final_url = target
            if method == "GET" and self.state.browser and js_mode in ("auto", "always"):
                rendered = self.state.js_render(target, self._self_base())
                if rendered is not None:
                    html, final_url, actions, page_fields = rendered
                    raw = html.encode("utf-8", "replace")
                    ctype = "text/html; charset=utf-8"
                    js_actions = (actions, page_fields, final_url)
                else:
                    try:
                        raw = render_with_browser(
                            self.state.browser, target,
                            timeout=cfg.get("js_timeout"),
                            virtual_time=cfg.get("js_virtual_time"),
                        )
                        ctype = "text/html; charset=utf-8"
                    except Exception:
                        pass
            out_body = distill_html(raw, ctype, final_url, caps, cfg)
            if js_actions is not None:
                out_body = inject_actions(out_body, js_actions[0], js_actions[1],
                                          self._self_base(), final_url, [],
                                          self.state.cfg)
                if isinstance(out_body, str):
                    out_body = out_body.encode("utf-8", "replace")
            out_hdrs.append(("Content-Type", "text/html; charset=utf-8"))
            if cfg.get("referer_chain"):
                self.state.referers.remember(final_url)
        else:
            out_hdrs.append(("Content-Type", ctype or "application/octet-stream"))
            out_body = raw[:caps["net_max"]]

        self.state.inc(bytes_out=len(out_body))
        self.state.log("%s %s %d->%d %s" % (
            method, status, len(raw), len(out_body), target[:100]))
        if cache_key is not None and status == 200 and not any(
            k.lower() == "set-cookie" for k, _ in out_hdrs
        ):
            self.state.cache.put(cache_key, status, out_hdrs, out_body)
        self._send_bytes(status, out_hdrs, out_body)

    def do_GET(self):
        self._handle_proxy("GET")

    def do_POST(self):
        self._handle_proxy("POST")

    def do_HEAD(self):
        self._handle_proxy("HEAD")

    def do_CONNECT(self):
        self.send_error(
            501,
            "S2M proxy terminates TLS directly: send GET https://... without CONNECT"
        )


def start_discovery_server(listen_host: str, discover_port: int, tcp_port: int, stop_ev: threading.Event):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    except Exception:
        pass
    sock.settimeout(0.5)
    try:
        sock.bind((listen_host, discover_port))
    except OSError as e:
        sys.stderr.write(f"[s2m] UDP discovery disabled on {discover_port}: {e}\n")
        sock.close()
        return None

    def loop():
        reply = f"S2M_PROXY_HERE port={tcp_port} ver=1\n".encode("ascii")
        while not stop_ev.is_set():
            try:
                data, addr = sock.recvfrom(256)
                if data.startswith(DISCOVER_MAGIC):
                    sock.sendto(reply, addr)
            except socket.timeout:
                continue
            except OSError:
                break
        sock.close()

    t = threading.Thread(target=loop, daemon=True)
    t.start()
    return t


def selftest():
    import http.server
    import socketserver
    import urllib.request

    big_imgs = "".join(f'<img src="http://127.0.0.1/p{i}.png" alt="pic{i}">' for i in range(90))
    big_pad = "A" * (620 * 1024)

    class Origin(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def do_GET(self):
            if self.path == "/heavy":
                raw = (f"<html><head><style>@font-face{{src:url(a.woff2)}} body{{color:#111}}</style>"
                       f"<script>evil()</script></head><body>"
                       f"<noscript><p>NOSCRIPT OK</p></noscript>"
                       f"{big_imgs}<p>{big_pad}</p></body></html>").encode("utf-8")
                gz = gzip.compress(raw)
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Encoding", "gzip")
                self.send_header("Content-Length", str(len(gz)))
                self.end_headers()
                self.wfile.write(gz)
            elif self.path == "/redir":
                self.send_response(302)
                self.send_header("Location", "/final")
                self.send_header("Set-Cookie", "s2m=ok; Path=/")
                self.send_header("Content-Length", "0")
                self.end_headers()
            elif self.path == "/final":
                ck = self.headers.get("Cookie", "")
                body = f"<html><body>COOKIE={ck}</body></html>".encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "text/html")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif self.path == "/img" and HAS_PIL:
                img = Image.new("RGB", (1200, 900), (20, 90, 200))
                b = io.BytesIO()
                img.save(b, format="WEBP")
                raw = b.getvalue()
                self.send_response(200)
                self.send_header("Content-Type", "image/webp")
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)
            else:
                body = b"<html><body><h1>HTTPS OK</h1></body></html>"
                self.send_response(200)
                self.send_header("Content-Type", "text/html")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

        def do_POST(self):
            n = int(self.headers.get("Content-Length", "0"))
            data = self.rfile.read(n).decode("utf-8", "replace")
            body = f"<html><body>POST:{data}</body></html>".encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    http_origin = socketserver.TCPServer(("127.0.0.1", 0), Origin)
    threading.Thread(target=http_origin.serve_forever, daemon=True).start()
    hport = http_origin.server_address[1]

    tls_dir = tempfile.mkdtemp(prefix="s2m-tls-")
    tls_origin = None
    tport = None
    try:
        openssl = shutil.which("openssl")
        if openssl:
            cert_p = os.path.join(tls_dir, "cert.pem")
            key_p = os.path.join(tls_dir, "key.pem")
            subprocess.run([
                openssl, "req", "-x509", "-newkey", "rsa:2048", "-nodes",
                "-keyout", key_p, "-out", cert_p, "-days", "1",
                "-subj", "/CN=127.0.0.1"
            ], capture_output=True, check=True)
            tls_origin = socketserver.TCPServer(("127.0.0.1", 0), Origin)
            sctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            sctx.load_cert_chain(certfile=cert_p, keyfile=key_p)
            tls_origin.socket = sctx.wrap_socket(tls_origin.socket, server_side=True)
            threading.Thread(target=tls_origin.serve_forever, daemon=True).start()
            tport = tls_origin.server_address[1]

        args = argparse.Namespace(port=0, discover_port=0, js="off", quiet=True)
        cfg = ProxyConfig({"js": "off", "quiet": True, "cache_mb": 8})
        state = ProxyState(args, make_ssl_context(insecure=True), cfg)

        class BoundHandler(S2MProxyHandler):
            pass
        BoundHandler.state = state

        prox = ThreadingHTTPServer(("127.0.0.1", 0), BoundHandler)
        threading.Thread(target=prox.serve_forever, daemon=True).start()
        pport = prox.server_address[1]

        # 1. UDP discovery check
        stop_ev = threading.Event()
        dsock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        dsock.bind(("127.0.0.1", 0))
        dport = dsock.getsockname()[1]
        dsock.close()
        start_discovery_server("127.0.0.1", dport, pport, stop_ev)
        cli = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        cli.settimeout(2.0)
        cli.sendto(b"S2M_PROXY_DISCOVER_V1", ("127.0.0.1", dport))
        dreply, _ = cli.recvfrom(128)
        cli.close()
        stop_ev.set()
        assert dreply.startswith(b"S2M_PROXY_HERE port="), dreply

        # 2. Heavy HTML distillation + gzip + script/img/size limit
        c = http.client.HTTPConnection("127.0.0.1", pport, timeout=10)
        c.request("GET", f"http://127.0.0.1:{hport}/heavy", headers={
            "X-S2M-Caps": "vw=640;html=512k;imgmax=64"
        })
        r = c.getresponse()
        body = r.read()
        c.close()
        assert r.status == 200
        assert len(body) <= 480 * 1024, f"too large: {len(body)}"
        text = body.decode("utf-8")
        assert "<script" not in text
        assert "NOSCRIPT OK" in text
        assert text.count("<img ") <= 56

        # 3. POST forwarding
        c = http.client.HTTPConnection("127.0.0.1", pport, timeout=10)
        payload = b"handle=ps2&message=hola"
        c.request("POST", f"http://127.0.0.1:{hport}/post", body=payload, headers={
            "Content-Type": "application/x-www-form-urlencoded",
            "Content-Length": str(len(payload)),
        })
        r = c.getresponse()
        pbody = r.read().decode("utf-8")
        c.close()
        assert r.status == 200 and "POST:handle=ps2&amp;message=hola" in pbody, pbody

        # 4. Redirect & Cookie passthrough
        c = http.client.HTTPConnection("127.0.0.1", pport, timeout=10)
        c.request("GET", f"http://127.0.0.1:{hport}/redir")
        r = c.getresponse()
        r.read()
        sc = r.getheader("Set-Cookie", "")
        c.close()
        assert r.status == 302 and "s2m=ok" in sc

        # 5. Image WebP -> JPEG transcoding & resize (when Pillow installed)
        if HAS_PIL:
            c = http.client.HTTPConnection("127.0.0.1", pport, timeout=10)
            c.request("GET", f"http://127.0.0.1:{hport}/img", headers={"X-S2M-Caps": "vw=640"})
            r = c.getresponse()
            ib = r.read()
            ict = r.getheader("Content-Type", "")
            c.close()
            assert r.status == 200 and ict == "image/jpeg"
            im = Image.open(io.BytesIO(ib))
            assert im.size[0] <= 640 and im.size[1] <= 360

        # 6. Direct HTTPS TLS termination via HTTP forward request
        if tls_origin is not None:
            c = http.client.HTTPConnection("127.0.0.1", pport, timeout=10)
            c.request("GET", f"https://127.0.0.1:{tport}/hello")
            r = c.getresponse()
            tbody = r.read().decode("utf-8")
            c.close()
            assert r.status == 200 and "HTTPS OK" in tbody, tbody

        # 7. Origin status page
        with urllib.request.urlopen(f"http://127.0.0.1:{pport}/", timeout=5) as r:
            st_html = r.read().decode("utf-8")
            assert "S2M Smart Proxy" in st_html

        prox.shutdown()
        prox.server_close()
    finally:
        http_origin.shutdown()
        http_origin.server_close()
        if tls_origin is not None:
            tls_origin.shutdown()
            tls_origin.server_close()
        shutil.rmtree(tls_dir, ignore_errors=True)

    print("selftest OK: HTTP, HTTPS TLS, POST, PS2 distill, image adapt, UDP discovery")
    return 0


class ProxyRunner:
    """Start/stop lifecycle shared by the CLI and the GUI control panel."""

    def __init__(self, cfg):
        self.cfg = cfg
        self.srv = None
        self.thread = None
        self.stop_ev = threading.Event()
        self.state = None
        self.discovery = None

    def running(self):
        return self.thread is not None and self.thread.is_alive()

    def start(self):
        if self.running():
            return self
        cfg = self.cfg
        args = argparse.Namespace(
            port=cfg.get("port"), discover_port=cfg.get("discover_port"),
            js=cfg.get("js"), quiet=cfg.get("quiet"),
        )
        self.state = ProxyState(args, make_ssl_context(insecure=cfg.get("insecure")), cfg)
        handler = type("BoundHandler", (S2MProxyHandler,), {"state": self.state})
        ThreadingHTTPServer.allow_reuse_address = True
        ThreadingHTTPServer.daemon_threads = True
        self.srv = ThreadingHTTPServer((cfg.get("bind"), cfg.get("port")), handler)
        self.stop_ev = threading.Event()
        if cfg.get("discover_port") > 0:
            self.discovery = start_discovery_server(
                cfg.get("bind"), cfg.get("discover_port"),
                cfg.get("port"), self.stop_ev)
        self.thread = threading.Thread(target=self.srv.serve_forever, daemon=True)
        self.thread.start()
        return self

    def stop(self):
        self.stop_ev.set()
        if self.state is not None:
            self.state.close()
        if self.srv is not None:
            try:
                self.srv.shutdown()
            except Exception:
                pass
            try:
                self.srv.server_close()
            except Exception:
                pass
        self.srv = None
        self.thread = None
        return self


def main():
    ap = argparse.ArgumentParser(description="S2M preconfigured PS2-adaptive proxy")
    ap.add_argument("--config", help="JSON settings file (same keys as the GUI panel)")
    ap.add_argument("--bind", default=None, help="Listen IP (default: 0.0.0.0)")
    ap.add_argument("--port", type=int, default=None, help="TCP proxy port (default: 8080)")
    ap.add_argument("--discover-port", type=int, default=None,
                    help="UDP LAN auto-discovery port (default: 8081, 0 to disable)")
    ap.add_argument("--js", choices=("off", "auto", "always"), default=None,
                    help="Headless browser JS rendering (default: off)")
    ap.add_argument("--ua", choices=tuple(UA_PROFILES) + ("custom",), default=None,
                    help="Browser profile used for upstream requests")
    ap.add_argument("--image-level", choices=("off", "low", "medium", "high", "ultra"),
                    default=None, help="Image compression level (default: medium)")
    ap.add_argument("--text-mode", choices=("utf8", "latin1", "ascii"), default=None,
                    help="Text normalisation for the PS2 renderer (default: latin1)")
    ap.add_argument("--block", default=None, help="Comma-separated host substrings to block")
    ap.add_argument("--strip-chrome", action="store_true", default=None,
                    help="Drop nav/aside/footer elements")
    ap.add_argument("--no-retry", action="store_true", default=False,
                    help="Do not retry 403/429/503 with another browser profile")
    ap.add_argument("--no-referer", action="store_true", default=False,
                    help="Do not send a synthetic Referer chain")
    ap.add_argument("--insecure", action="store_true", default=None,
                    help="Disable upstream TLS certificate verification")
    ap.add_argument("--quiet", action="store_true", default=None, help="Suppress request logs")
    ap.add_argument("--selftest", action="store_true", help="Run built-in test suite")
    args = ap.parse_args()

    if args.selftest:
        return selftest()

    cfg = ProxyConfig()
    if args.config:
        import json
        with open(args.config, "r", encoding="utf-8") as fh:
            cfg.update(json.load(fh))

    overrides = {}
    for key, arg in (("bind", "bind"), ("port", "port"),
                     ("discover_port", "discover_port"), ("js", "js"),
                     ("ua_profile", "ua"), ("image_level", "image_level"),
                     ("text_mode", "text_mode"), ("block_hosts", "block"),
                     ("insecure", "insecure"), ("quiet", "quiet")):
        val = getattr(args, arg)
        if val is not None:
            overrides[key] = val
    if args.strip_chrome:
        overrides["strip_chrome"] = True
    if args.no_retry:
        overrides["retry_blocked"] = False
    if args.no_referer:
        overrides["referer_chain"] = False
    cfg.update(overrides)

    runner = ProxyRunner(cfg).start()
    state = runner.state

    ips = get_lan_ips()
    print(f"S2M Smart Proxy ready on {cfg.get('bind')}:{cfg.get('port')} "
          f"(UDP discovery :{cfg.get('discover_port')})")
    print(f"  Image level: {cfg.get('image_level')} (Pillow: {'yes' if HAS_PIL else 'no'})")
    print(f"  Browser profile: {cfg.get('ua_profile')}   Text: {cfg.get('text_mode')}")
    print(f"  JS mode: {cfg.get('js')} ({state.browser or 'none'})")
    if ips:
        for ip in ips:
            print(f"  LAN address for PS2: {ip}:{cfg.get('port')}  "
                  f"(status: http://{ip}:{cfg.get('port')}/)")
    else:
        print(f"  Local address: 127.0.0.1:{cfg.get('port')}")
    print("  PS2 Browser default: Proxy=auto (auto-discovers LAN proxy automatically)")
    print("  GUI panel: python3 proxy/s2m_proxy_gui.py")
    try:
        while runner.running():
            time.sleep(0.5)
    except KeyboardInterrupt:
        print("\nStopping S2M proxy...")
    finally:
        runner.stop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
