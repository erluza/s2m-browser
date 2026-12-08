"""Shared configuration for the S2M proxy and its control panel.

Zero dependencies: Python 3.8+ standard library only.

This module owns the single source of truth for every tunable option, the
browser-fidelity header profiles, the image compression levels and the
Latin-1/emoji text normalisation used by the proxy.
"""

import re
import unicodedata

# ---------------------------------------------------------------------------
# Defaults (factory settings)
# ---------------------------------------------------------------------------

DEFAULTS = {
    # Network
    "bind": "0.0.0.0",
    "port": 8080,
    "discover_port": 8081,
    "upstream_timeout": 20,
    "upstream_max": 6 * 1024 * 1024,
    "insecure": False,

    # PS2 budgets (kept below S2M hard limits)
    "viewport": 720,
    "html_max": 448 * 1024,
    "nodes_max": 15000,
    "img_tags_max": 48,
    "css_blocks_max": 8,
    "css_bytes_max": 48 * 1024,
    "net_max": 960 * 1024,

    # Images
    "image_level": "medium",   # off | low | medium | high | ultra
    "image_quality": 0,        # 0 = use the level default
    "img_max_w": 0,            # 0 = viewport
    "img_max_h": 0,            # 0 = level default
    "img_skip_kb": 0,          # 0 = adapt every image
    "keep_png": False,

    # Text
    "text_mode": "latin1",     # utf8 | latin1 | ascii
    "emoji_entities": True,
    "strip_chrome": False,

    # Stealth / anti-bot
    "ua_profile": "chrome-desktop",
    "custom_ua": "",
    "accept_language": "en-US,en;q=0.9",
    "referer_chain": True,
    "retry_blocked": True,
    "block_hosts": "",

    # JavaScript
    "js": "auto",              # off | auto | always
    "browser_path": "",
    "js_timeout": 25,
    "js_virtual_time": 5000,

    # Cache
    "cache_mb": 32,
    "cache_ttl": 180,

    # Logging
    "quiet": False,
    "log_lines": 300,
}

# Hard boundaries used by validate(). Values are clamped, never rejected.
LIMITS = {
    "port": (1, 65535),
    "discover_port": (0, 65535),
    "upstream_timeout": (3, 120),
    "upstream_max": (64 * 1024, 64 * 1024 * 1024),
    "viewport": (320, 1280),
    "html_max": (32 * 1024, 480 * 1024),
    "nodes_max": (500, 20000),
    "img_tags_max": (4, 64),
    "css_blocks_max": (0, 8),
    "css_bytes_max": (0, 256 * 1024),
    "net_max": (64 * 1024, 1024 * 1024),
    "image_quality": (0, 95),
    "img_max_w": (0, 1280),
    "img_max_h": (0, 1024),
    "img_skip_kb": (0, 512),
    "js_timeout": (3, 120),
    "js_virtual_time": (0, 30000),
    "cache_mb": (0, 512),
    "cache_ttl": (5, 86400),
    "log_lines": (50, 2000),
}

CHOICES = {
    "image_level": ("off", "low", "medium", "high", "ultra"),
    "text_mode": ("utf8", "latin1", "ascii"),
    "ua_profile": ("chrome-desktop", "chrome-mobile", "firefox-desktop",
                   "safari-mac", "custom"),
    "js": ("off", "auto", "always"),
}

# ---------------------------------------------------------------------------
# Image compression levels
# ---------------------------------------------------------------------------
# Each level sets a default JPEG quality and a maximum height. `max_bytes`
# keeps very large files from reaching the PS2 even when dimensions fit.
IMAGE_LEVELS = {
    "off":    {"quality": 0,  "max_h": 0,   "max_bytes": 0,           "label": "Off"},
    "low":    {"quality": 90, "max_h": 380, "max_bytes": 220 * 1024,  "label": "Low"},
    "medium": {"quality": 80, "max_h": 320, "max_bytes": 140 * 1024,  "label": "Medium"},
    "high":   {"quality": 70, "max_h": 256, "max_bytes": 90 * 1024,   "label": "High"},
    "ultra":  {"quality": 58, "max_h": 200, "max_bytes": 60 * 1024,   "label": "Ultra"},
}

# ---------------------------------------------------------------------------
# Browser header profiles
# ---------------------------------------------------------------------------

UA_PROFILES = {
    "chrome-desktop": {
        "ua": ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
               "(KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36"),
        "sec_ch_ua": '"Chromium";v="126", "Google Chrome";v="126", "Not-A.Brand";v="99"',
        "platform": '"Windows"',
        "mobile": "?0",
    },
    "chrome-mobile": {
        "ua": ("Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 "
               "(KHTML, like Gecko) Chrome/126.0.0.0 Mobile Safari/537.36"),
        "sec_ch_ua": '"Chromium";v="126", "Google Chrome";v="126", "Not-A.Brand";v="99"',
        "platform": '"Android"',
        "mobile": "?1",
    },
    "firefox-desktop": {
        "ua": ("Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:128.0) "
               "Gecko/20100101 Firefox/128.0"),
        "sec_ch_ua": "",
        "platform": "",
        "mobile": "",
    },
    "safari-mac": {
        "ua": ("Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) "
               "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.5 Safari/605.1.15"),
        "sec_ch_ua": "",
        "platform": "",
        "mobile": "",
    },
}

ACCEPT_DOCUMENT = ("text/html,application/xhtml+xml,application/xml;q=0.9,"
                   "image/avif,image/webp,image/apng,*/*;q=0.8")
ACCEPT_IMAGE = "image/avif,image/webp,image/apng,image/svg+xml,image/*,*/*;q=0.8"
ACCEPT_OTHER = "*/*"

# ---------------------------------------------------------------------------
# Emoji supported by the S2M renderer (assets/emoji16.h, 76 code points)
# ---------------------------------------------------------------------------

S2M_EMOJI = frozenset((
    0x1F600, 0x1F603, 0x1F604, 0x1F601, 0x1F606, 0x1F605, 0x1F602, 0x1F923,
    0x1F60A, 0x1F607, 0x1F642, 0x1F643, 0x1F609, 0x1F60C, 0x1F60D, 0x1F970,
    0x1F618, 0x1F617, 0x1F619, 0x1F61A, 0x1F60B, 0x1F61B, 0x1F61D, 0x1F61C,
    0x1F92A, 0x1F928, 0x1F9D0, 0x1F913, 0x1F60E, 0x1F929, 0x1F973, 0x1F60F,
    0x1F612, 0x1F61E, 0x1F614, 0x1F61F, 0x1F615, 0x1F641, 0x2639, 0x1F623,
    0x1F616, 0x1F62B, 0x1F629, 0x1F97A, 0x1F622, 0x1F62D, 0x1F624, 0x1F620,
    0x1F621, 0x1F92C, 0x1F92F, 0x1F631, 0x1F975, 0x1F976, 0x1F630, 0x1F628,
    0x1F627, 0x1F613, 0x1F917, 0x1F914, 0x1F92D, 0x1F92B, 0x1F925, 0x1F610,
    0x1F680, 0x2764, 0x1F3AE, 0x1F44D, 0x1F525, 0x2B50, 0x1F4A1, 0x1F389,
    0x1F4BB, 0x1F4BE, 0x1F3B5, 0x1F4F1,
))

# Characters with a close Latin-1 equivalent (typographic punctuation).
TEXT_MAP = {
    0x00A0: " ", 0x00AD: "-", 0x2010: "-", 0x2011: "-", 0x2012: "-",
    0x2013: "-", 0x2014: "--", 0x2015: "--", 0x2018: "'", 0x2019: "'",
    0x201A: ",", 0x201B: "'", 0x201C: '"', 0x201D: '"', 0x201E: '"',
    0x2022: "*", 0x2026: "...", 0x2032: "'", 0x2033: '"', 0x2039: "<",
    0x203A: ">", 0x20AC: "EUR", 0x2122: "(TM)", 0x2190: "<-", 0x2192: "->",
    0x2191: "^", 0x2193: "v", 0x2212: "-", 0x00B7: "*", 0x2500: "-",
    0x2502: "|", 0x25CF: "*", 0x2605: "*", 0x2606: "*",
}


# Common UI pictographs mapped to short ASCII labels. Sites use them as
# icons; showing a readable label beats dropping the character or a "?".
EMOJI_TEXT = {
    0x1F5FA: "[mapa]", 0x1F5F3: "[mapa]", 0x1F4CD: "(o)", 0x1F4CC: "[pin]",
    0x1F4F2: "[app]", 0x1F4F1: "[tel]", 0x1F4DE: "[tel]", 0x1F68F: "[bus]",
    0x1F68C: "[bus]", 0x1F697: "[auto]", 0x1F6A9: "[!]", 0x2709: "@",
    0x1F4E7: "@", 0x1F4E2: "[aviso]", 0x1F50D: "[?]", 0x1F4C5: "[fecha]",
    0x1F4C4: "[doc]", 0x1F4C1: "[dir]", 0x1F517: "[link]", 0x26A0: "!",
    0x2139: "i", 0x2714: "v", 0x2716: "x", 0x1F4B0: "$", 0x1F512: "[lock]",
    0x1F513: "[open]", 0x1F6E0: "[tools]", 0x23F1: "[tiempo]", 0x1F552: "[hora]",
}


# ---------------------------------------------------------------------------
# Configuration object
# ---------------------------------------------------------------------------

class ProxyConfig:
    """Validated settings with dict/JSON round-tripping."""

    def __init__(self, values=None):
        self.values = dict(DEFAULTS)
        if values:
            self.update(values)

    def update(self, values):
        for k, v in (values or {}).items():
            if k in DEFAULTS:
                self.values[k] = v
        self.values = validate(self.values)

    def get(self, key, default=None):
        return self.values.get(key, DEFAULTS.get(key, default))

    def __getitem__(self, key):
        return self.values[key]

    def __setitem__(self, key, value):
        self.values[key] = value
        self.values = validate(self.values)

    def to_dict(self):
        return dict(self.values)

    def factory(self):
        self.values = dict(DEFAULTS)
        return self

    # Convenience views used by the proxy core
    def caps(self):
        return {
            "vw": self.get("viewport"),
            "html_max": self.get("html_max"),
            "nodes_max": self.get("nodes_max"),
            "img_tags_max": self.get("img_tags_max"),
            "css_blocks_max": self.get("css_blocks_max"),
            "css_bytes_max": self.get("css_bytes_max"),
            "net_max": self.get("net_max"),
            "img_max_h": self.image_max_h(),
        }

    def image_max_h(self):
        level = IMAGE_LEVELS.get(self.get("image_level"), IMAGE_LEVELS["medium"])
        if self.get("img_max_h"):
            return self.get("img_max_h")
        return level["max_h"] or 360

    def image_max_w(self):
        if self.get("img_max_w"):
            return self.get("img_max_w")
        return self.get("viewport")

    def image_quality(self):
        if self.get("image_quality"):
            return self.get("image_quality")
        level = IMAGE_LEVELS.get(self.get("image_level"), IMAGE_LEVELS["medium"])
        return level["quality"] or 80

    def image_max_bytes(self):
        level = IMAGE_LEVELS.get(self.get("image_level"), IMAGE_LEVELS["medium"])
        return level["max_bytes"]

    def blocked_hosts(self):
        raw = self.get("block_hosts") or ""
        return [x.strip().lower() for x in re.split(r"[\s,]+", raw) if x.strip()]

    def is_blocked(self, host):
        host = (host or "").lower()
        for pat in self.blocked_hosts():
            if pat in host:
                return True
        return False


def _clamp(value, bounds):
    lo, hi = bounds
    try:
        n = int(value)
    except (TypeError, ValueError):
        return lo
    return max(lo, min(hi, n))


def _as_bool(value):
    if isinstance(value, bool):
        return value
    if isinstance(value, (int, float)):
        return value != 0
    if isinstance(value, str):
        return value.strip().lower() in ("1", "true", "yes", "on", "si", "sí")
    return False


def validate(values):
    out = {}
    for k, default in DEFAULTS.items():
        v = values.get(k, default)
        if isinstance(default, bool):
            out[k] = _as_bool(v)
        elif isinstance(default, int):
            out[k] = _clamp(v, LIMITS.get(k, (0, 10 ** 9)))
        elif isinstance(default, str):
            if k in CHOICES and v not in CHOICES[k]:
                v = default
            out[k] = str(v)
        else:
            out[k] = v
    # Cross-field sanity
    if out["discover_port"] and out["discover_port"] == out["port"]:
        out["discover_port"] = 0
    if out["image_level"] == "off":
        out["img_max_h"] = 0
    return out


# ---------------------------------------------------------------------------
# Headers
# ---------------------------------------------------------------------------

def profile_headers(cfg, referer=None, dest="document"):
    """Return a browser-faithful header dict for an upstream request."""
    name = cfg.get("ua_profile")
    if name == "custom" and cfg.get("custom_ua"):
        prof = {"ua": cfg.get("custom_ua"), "sec_ch_ua": "",
                "platform": "", "mobile": ""}
    else:
        prof = UA_PROFILES.get(name, UA_PROFILES["chrome-desktop"])

    if dest == "image":
        accept = ACCEPT_IMAGE
    elif dest == "document":
        accept = ACCEPT_DOCUMENT
    else:
        accept = ACCEPT_OTHER

    headers = {
        "User-Agent": prof["ua"],
        "Accept": accept,
        "Accept-Language": cfg.get("accept_language") or "en-US,en;q=0.9",
        "Accept-Encoding": "gzip, deflate",
        "Connection": "close",
        "Upgrade-Insecure-Requests": "1",
    }
    if prof["sec_ch_ua"]:
        headers["sec-ch-ua"] = prof["sec_ch_ua"]
        headers["sec-ch-ua-mobile"] = prof["mobile"]
        headers["sec-ch-ua-platform"] = prof["platform"]
    if dest == "document":
        headers["Sec-Fetch-Dest"] = "document"
        headers["Sec-Fetch-Mode"] = "navigate"
        headers["Sec-Fetch-Site"] = "none"
        headers["Sec-Fetch-User"] = "?1"
    elif dest == "image":
        headers["Sec-Fetch-Dest"] = "image"
        headers["Sec-Fetch-Mode"] = "no-cors"
        headers["Sec-Fetch-Site"] = "same-origin"
    else:
        headers["Sec-Fetch-Dest"] = dest
        headers["Sec-Fetch-Mode"] = "no-cors"
        headers["Sec-Fetch-Site"] = "same-origin"
    if referer:
        headers["Referer"] = referer
    return headers


def dest_for(content_type, url=""):
    ct = (content_type or "").split(";")[0].strip().lower()
    if ct.startswith("image/"):
        return "image"
    if ct in ("text/css",):
        return "style"
    if "html" in ct or ct == "":
        return "document"
    if "javascript" in ct:
        return "script"
    low = (url or "").lower().split("?", 1)[0]
    for ext, dest in ((".png", "image"), (".jpg", "image"), (".jpeg", "image"),
                      (".gif", "image"), (".webp", "image"), (".avif", "image"),
                      (".css", "style"), (".js", "script")):
        if low.endswith(ext):
            return dest
    return "other"


class RefererStore:
    """Remember the last HTML URL per host to send a believable Referer."""

    def __init__(self, max_entries=128, ttl=300):
        self.max_entries = max_entries
        self.ttl = ttl
        self.items = {}

    def remember(self, url):
        try:
            from urllib.parse import urlsplit
            host = (urlsplit(url).hostname or "").lower()
        except Exception:
            return
        if not host:
            return
        import time
        if len(self.items) >= self.max_entries:
            oldest = min(self.items, key=lambda k: self.items[k][1])
            self.items.pop(oldest, None)
        self.items[host] = (url, time.time())

    def get(self, url):
        try:
            from urllib.parse import urlsplit
            parts = urlsplit(url)
            host = (parts.hostname or "").lower()
        except Exception:
            return None
        item = self.items.get(host)
        if not item:
            return None
        import time
        if time.time() - item[1] > self.ttl:
            self.items.pop(host, None)
            return None
        # Browsers do not send an HTTPS referer to a plain HTTP target.
        ref = item[0]
        if ref.startswith("https://") and url.startswith("http://"):
            return None
        return ref


# ---------------------------------------------------------------------------
# Text normalisation
# ---------------------------------------------------------------------------

_TAG_SPLIT = re.compile(r"(<[^>]*>)")
_NUM_ENTITY = re.compile(r"&#(x?[0-9A-Fa-f]+);")
_CUSTOM_PROP = re.compile(r"(--[\w-]+)\s*:\s*([^;{}]+);?")
_VAR_USE = re.compile(r"var\(\s*(--[\w-]+)\s*(?:,\s*([^)]*))?\)")
_MEDIA_DARK = re.compile(r"@media([^{]*prefers-color-scheme\s*:\s*dark[^{]*)\{", re.I)


def _block_end(css, start):
    depth = 1
    i = start
    while i < len(css) and depth:
        if css[i] == "{":
            depth += 1
        elif css[i] == "}":
            depth -= 1
        i += 1
    return i - 1


def _collect_vars(body):
    out = {}
    for m in _CUSTOM_PROP.finditer(body):
        out[m.group(1)] = m.group(2).strip()
    return out


def expand_css_vars(css):
    """Inline CSS custom properties (var(--x)) for engines without support.

    When the page defines a dark scheme, those values win: the PS2 browser
    runs a dark UI, so light-theme colours would leave dark text on a dark
    background.
    """
    if not css or "--" not in css:
        return css
    values = _collect_vars(css)
    if not values:
        return css

    for m in _MEDIA_DARK.finditer(css):
        end = _block_end(css, m.end())
        if end > m.end():
            values.update(_collect_vars(css[m.end():end]))

    def repl(match):
        return values.get(match.group(1), (match.group(2) or "").strip())

    for _ in range(10):
        updated = _VAR_USE.sub(repl, css)
        if updated == css:
            break
        css = updated
    return css


def _entity_ok(match):
    token = match.group(1)
    try:
        cp = int(token[1:], 16) if token.lower().startswith("x") else int(token)
    except ValueError:
        return match.group(0)
    if cp in S2M_EMOJI:
        return match.group(0)
    if cp in EMOJI_TEXT:
        return EMOJI_TEXT[cp]
    if _is_pictograph(cp):
        return ""
    return match.group(0)


def _is_pictograph(cp):
    return (0x1F000 <= cp <= 0x1FAFF or 0x2600 <= cp <= 0x27BF or
            0x2B00 <= cp <= 0x2BFF or 0xFE00 <= cp <= 0xFE0F)


def _normalise_chunk(text, mode, emoji_entities):
    out = []
    for ch in text:
        cp = ord(ch)
        if cp < 0x80 or (mode != "ascii" and cp <= 0xFF):
            out.append(ch)
            continue
        if emoji_entities and cp in S2M_EMOJI:
            out.append("&#%d;" % cp)
            continue
        mapped = TEXT_MAP.get(cp) or EMOJI_TEXT.get(cp)
        if mapped is not None:
            out.append(mapped)
            continue
        if _is_pictograph(cp):
            # The PS2 font cannot draw it; dropping it is cleaner than "?".
            continue
        if cp == 0x00A0:
            out.append(" ")
            continue
        if mode == "ascii" or mode == "latin1":
            folded = unicodedata.normalize("NFKD", ch)
            folded = "".join(c for c in folded if not unicodedata.combining(c))
            if folded and all(ord(c) < 0x80 for c in folded):
                out.append(folded)
                continue
            if len(folded) == 1 and ord(folded) <= 0xFF:
                out.append(folded)
                continue
            out.append("?")
            continue
        out.append(ch)
    return "".join(out)


def normalize_html_text(html, cfg):
    """Rewrite visible text for the S2M renderer, leaving tags untouched."""
    mode = cfg.get("text_mode") if cfg else "latin1"
    if mode == "utf8" and not (cfg and cfg.get("emoji_entities")):
        return html
    if isinstance(html, bytes):
        html = html.decode("utf-8", "replace")
    parts = _TAG_SPLIT.split(html)
    emoji = bool(cfg.get("emoji_entities")) if cfg else False
    for i in range(0, len(parts), 2):  # even indexes are text
        if parts[i]:
            chunk = _NUM_ENTITY.sub(_entity_ok, parts[i])
            parts[i] = _normalise_chunk(chunk, mode, emoji)
    return "".join(parts)
