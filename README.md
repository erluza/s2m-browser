<h1 align="center">S2M Browser</h1>

<p align="center">
  A web browser for <strong>PlayStation 2</strong>, written in C.<br>
  A self-contained HTML5 and CSS engine on top of gsKit and ps2sdk, with HTTP networking, USB keyboard and mouse.
</p>

<p align="center">
  <a href="https://github.com/erluza/s2m-browser/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/erluza/s2m-browser/actions/workflows/ci.yml/badge.svg"></a>
  <img alt="Release" src="https://img.shields.io/badge/release-0.6.2-blue">
  <img alt="Platform" src="https://img.shields.io/badge/platform-PlayStation%202-003791">
  <img alt="Language" src="https://img.shields.io/badge/language-C11-555">
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-green"></a>
</p>

<p align="center">
  <a href="#what-it-is">What it is</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#features">Features</a> ·
  <a href="#building">Building</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#architecture">Architecture</a> ·
  <a href="#limits">Limits</a> ·
  <a href="#documentation">Documentation</a>
</p>

---

<p align="center">
  <img src="docs/screenshot-ps2.png" alt="S2M Browser running in PCSX2 at 720x480" width="80%">
</p>

---

S2M Browser is an independent browser for PlayStation 2: it is not a port of
UC Browser or NetSurf. The same engine builds for Linux (UI preview, layout
dump and PPM output) and for the console as a standalone ELF at 720x480, with
a switchable 4:3 viewport.

The current release is **0.6.2**. GET forms navigate, POST forms submit for
real, and buttons without a form do nothing instead of blocking the page.

## Contents

- [What it is](#what-it-is)
- [Screenshots](#screenshots)
- [Features](#features)
- [Building](#building)
- [Quick start](#quick-start)
- [Controls](#controls)
- [Architecture](#architecture)
- [Limits](#limits)
- [Documentation](#documentation)
- [Credits](#credits)
- [License](#license)

## What it is

S2M Browser implements its own rendering pipeline on top of the PlayStation 2
Graphics Synthesizer:

```
HTTP → HTML5 (Hubbub) → CSS (libcss) → layout → framebuffer → GS
```

- **Real HTML5** through libhubbub: implied tags, foster-parented tables,
  formatting adoption, entities and custom elements.
- **Real CSS** through libcss: selectors, cascade, specificity, inheritance,
  `!important` and screen media queries.
- **Networking**: HTTP/1.1 over IPv4, DHCP, DNS, session cookies, redirects
  and an optional proxy that runs JavaScript with headless Chromium.
- **Input**: gamepad, USB keyboard, USB mouse, on-screen keyboard and virtual
  mouse.
- **Hull UI**: tabs, omnibox, bookmarks, history and settings.

There is no operating system in between: the ELF runs directly on the PS2
runtime and draws through gsKit.

## Screenshots

<p align="center">
  <img src="docs/screenshot-tabs.png" alt="Two open tabs" width="49%">
  <img src="docs/screenshot-menu.png" alt="Top-bar menu" width="49%">
</p>

<p align="center">
  <img src="docs/screenshot-lite.png" alt="The /lite page served and rendered" width="49%">
  <img src="docs/screenshot-options.png" alt="Settings screen" width="49%">
</p>

| | |
|---|---|
| ![On-screen keyboard](docs/screenshot-vk.png) | ![Virtual keyboard action row](docs/screenshot-vk-actions.png) |
| ![Virtual mouse](docs/screenshot-vm.png) | ![4:3 viewport](docs/screenshot-43.png) |
| ![HTML5 with Hubbub](docs/screenshot-html5.png) | ![CSS with libcss](docs/screenshot-css.png) |
| ![Guestbook](docs/screenshot-guestbook.png) | ![Guestbook form](docs/screenshot-guestbook-form.png) |

<p align="center">
  <img src="docs/screenshot-emoji.png" alt="Color emoji and antialiased fonts" width="60%">
</p>

## Features

### Engine and rendering

- HTML5 parser built on **Hubbub** (MIT, from NetSurf), with a fallback to the
  legacy parser.
- **libcss** for `<style>` and `<link rel="stylesheet">`, including cascade,
  specificity, inheritance and unit conversion (`px`, `em`, `rem`, `%`, `pt`).
- HTML5 semantic blocks (`header`, `nav`, `main`, `section`, `article`, `aside`,
  `footer`, `figure`) participate in layout, with CSS margins, padding,
  `max-width` centring, block backgrounds and top/bottom borders.
- Flex/grid containers with 2–4 block children are laid out in equal columns,
  which is enough for card grids, file lists and toolbars.
- `list-style: none` removes breadcrumb numbering, and light text over light
  blocks is darkened to keep contrast.
- Images honour the `width`/`height` attributes, so logos and thumbnails keep
  their intended size.
- Box shadows, rounded corners, `filter: invert/grayscale` and opacity are
  applied to blocks and images.
- Absolute positioning (`top/left/right/bottom`, `z-index`) is honoured, and
  `line-height`/`text-transform` affect text metrics.
- Inline SVG icons are rasterised to PNG by the proxy browser and drawn by the
  PS2 as images.
- Paragraphs, headings, lists, tables, `pre`, `blockquote`, links, forms,
  images and entities.
- PNG/JPEG/GIF/BMP images with alpha and scaling (`stb_image`).
- Page font **Noto Sans Mono 8x16** with 4-bit antialiasing, regular and bold;
  UI font **Noto Sans 13 px**.
- **76 color emoji** from Noto Color Emoji, 16x16.
- Light/dark theme, scrollbar and link selection.
- **Freeze protection:** 512 KB per page, 20,000 nodes, 4 content images and
  64 `<img>` tags. If a site exceeds the budget, the browser shows a modal and
  returns to the start page.
- **Cursor independent from rendering:** moving the mouse never re-lays out
  the page.

### Hull and navigation

- Dark top bar with tabs, toolbar, omnibox, star button, menu and Font Awesome
  icons.
- Up to **four tabs**, each with its own title, URL, scroll position,
  selection and history.
- Editable omnibox with cursor, selection, `Ctrl+A/C/V/X`, Home/End and mouse
  clicks.
- `domain.tld` and `domain.tld:port` are normalized to `http://...`.
- Native index page with logo, address field and bookmarks.
- Menu with New tab, Reload, Bookmark, Home, Bookmarks, History, Settings,
  About, Close tab and Exit.

### Forms

| HTML control | Behavior |
|---|---|
| `<a href>` (text or image) | Navigates to the resolved URL; `[alt]` placeholders too |
| GET form submit | Navigates with the full query string (hidden, select, check/radio) |
| Enter in a text input | Activates the first submit button of the form |
| Guestbook submit | **Real POST** with `application/x-www-form-urlencoded` |
| Any other POST or a `<textarea>` | Demo modal; nothing is sent |
| Reset | Restores the initial values |
| `button type=button` | No action; shows "This button has no action" |
| Select | Shows the `selected` option and cycles on activation |
| Checkbox / radio | Toggles; radios in the same group are exclusive |

### On-screen keyboard and virtual mouse

- 4×11 keyboard plus Shift, Space, Del, Enter and Close.
- Opens when any text field is focused; Select toggles it manually.
- Live preview of the active field inside the panel.
- The D-pad also walks the action row.
- Optional virtual mouse: left stick moves the cursor, **Cross** clicks.

### Networking

- HTTP/1.1 over IPv4, DHCP and DNS with a `1.1.1.1` fallback.
- `Content-Length`, `Transfer-Encoding: chunked`, timeouts and a 1 MB cap.
- **Session cookies** in RAM (max 64), with domain, path and `Max-Age=0`.
- **Redirects** 301/302/303/307/308, up to five hops.
- Optional HTTP proxy with an absolute URL in the request line.

### JavaScript via proxy

`proxy/s2m_proxy.py` drives a real headless Chromium over the DevTools
protocol: it navigates, waits, removes every element the browser hides
(`display:none`, zero size, off-screen menus) and returns the final DOM. The
default mode is `auto`, so every HTML page gets a real browser render.

For controls that only work through JavaScript (buttons with `onclick`,
JS-only rows), the proxy appends an **Actions** section with links and forms
that point back to `/__s2m/click`. Activating one reopens the page, restores
the field values, performs a trusted mouse click and returns the resulting
page with its new actions. This lets the PS2 follow multi-step flows without a
JS engine on the console. It ships with a self-test:

```sh
python3 proxy/s2m_proxy.py --selftest
```

The proxy also ships a dependency-free control panel: a local web UI on
`127.0.0.1:8090` to start and stop it, pick image compression levels, choose a
browser fingerprint, tune the PS2 budgets, block hosts and run a connectivity
diagnosis.

```sh
python3 proxy/s2m_proxy_gui.py       # or start_proxy_gui_linux.sh / .bat
```

It saves settings to `proxy/gui-settings.json` and restores factory defaults
with one click. Details: [`docs/PROXY.md`](docs/PROXY.md).

## Building

### Host (Linux)

Requirements: CMake ≥ 3.16 and a C11 compiler.

```sh
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host -j"$(nproc)"
ctest --test-dir build/host --output-on-failure
```

Previews:

```sh
./build/host/s2m-host --ui loading --ppm loading.ppm
./build/host/s2m-host --ui start  --ppm start.ppm
./build/host/s2m-host --hull --ppm page.ppm corpus/index.html
```

### PlayStation 2

Requires [ps2dev](https://github.com/ps2dev/ps2dev) with `ps2sdk` and `gsKit`:

```sh
export PS2DEV="$HOME/ps2dev"
export PS2SDK="$PS2DEV/ps2sdk"
export GSKIT="$PS2DEV/gsKit"
export PATH="$PS2DEV/ee/bin:$PS2DEV/bin:$PATH"

make -f Makefile.ps2 -j"$(nproc)"
```

This produces `s2m.elf` (≈11 MB with symbols; ≈1.6 MB stripped). The network,
keyboard and mouse IRX modules are embedded, so no external files are needed.

### Continuous integration

`.github/workflows/ci.yml` builds and tests on every push and pull request:

- **Host:** CMake + `ctest` on Ubuntu.
- **PS2:** `make -f Makefile.ps2` inside the `ps2dev/ps2dev` image, publishing
  `s2m.elf` as an artifact.

### Regenerating fonts and pages

The atlases are versioned in `assets/` and `src/demo_pages.h`. Regenerating
them requires Pillow and the system Noto fonts:

```sh
python3 tools/gen_fonts.py
python3 tools/gen_emoji.py
python3 tools/gen_pages.py
```

Details and licenses: [`docs/FONTS.md`](docs/FONTS.md).

## Quick start

### PCSX2

For USB keyboard and mouse:

```ini
[USB1]
Type = hidkbd

[USB2]
Type = hidmouse
```

The default pad uses an SDL gamepad; to test with a keyboard, map `[Pad1]` to
keys. Synthetic XTest key presses must be held for about 150–200 ms: PCSX2
does not see an instant `KeyPress`/`KeyRelease` pair.

### Persistence

Settings are tried in this order:

1. `host:settings.ini` (PCSX2 / ps2link)
2. `mc0:/S2M/settings.ini`
3. `mass:/S2M/settings.ini`

Under PCSX2 with hostfs the file is written to the emulator working directory.
On real hardware, if `host:` is unavailable it falls back to the memory card
and then to USB. If none is writable, the app warns and keeps changes in
memory.

## Controls

| Input | Action |
|---|---|
| D-pad up/down | Scroll; in settings/index, move selection |
| D-pad left/right | Select link; in settings, change toggles |
| Cross | Open link / confirm / submit URL / type in the OSK |
| Triangle | Back; in the OSK, Enter |
| Square | Forward; in Bookmarks, delete; in the OSK, backspace |
| Circle | Reload; back in settings; close the OSK |
| L1 / R1 | Page up/down; switch settings tab; Shift/space in the OSK |
| L2 | Focus the omnibox |
| R2 | Add/remove bookmark |
| L3 / R3 | Previous / next tab |
| Select | Open settings; toggle the OSK while editing |
| Start | Exit; in the OSK, close |
| Ctrl+L | Focus omnibox |
| Ctrl+R | Reload |
| Ctrl+D | Bookmark |
| Ctrl+O | Settings |
| Ctrl+P | Cycle proxy mode (Off / Auto HTTPS / All via proxy) |
| Ctrl+H | Home |
| Ctrl+T / Ctrl+W | New tab / close tab |
| Ctrl+M | Open/close the top menu |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous tab |
| Mouse | Click hull, links, bookmarks, settings; wheel = scroll |
| Left stick | Move the virtual cursor; Cross = left click |
| Right stick | Mouse wheel: scroll up/down |
| Tab / R3 | Next form field; Shift+Tab / L3 previous |
| Enter / Cross on a button | GET: navigate; POST: submit; button without a form: no action |

## Architecture

| Path | Contents |
|---|---|
| `src/ps2_main.c` | Boot, tabs, views, events, URL handling, settings |
| `src/ps2_input.c` | USB HID keyboard and mouse input |
| `src/textinput.c` | Text editor |
| `src/settings.c` | Settings, bookmarks, history and persistence |
| `src/ui.c` | Loading screen, index, settings, OSK and cursor |
| `src/ps2_net.c` | DHCP, DNS, HTTP, proxy, cookies and redirects |
| `src/hull.c` | Tabs, toolbar and omnibox |
| `src/emoji.c` | Emoji table and tokens |
| `src/css.c` | libcss adapter → `S2M_Style` |
| `src/html.c` | Legacy parser, `<style>` capture and defaults |
| `src/html5.c` | HTML5 via Hubbub → `S2M_Node` |
| `src/layout.c` | Layout, images and tables |
| `src/render.c` | Framebuffer, text and theme |
| `third_party/netsurf` | libcss, libparserutils, libwapcaplet and libhubbub (MIT) |
| `proxy/s2m_proxy.py` | JavaScript proxy with headless Chromium |

## Limits

<details>
<summary>Show the full list of current limits</summary>

- **HTTPS/CONNECT:** not implemented on the console. The current proxy only
  handles HTTP; HTTPS needs a proxy that terminates TLS.
- **JavaScript:** proxy only. There is no interpreter on the PS2.
- **Proxy under PCSX2:** the `Sockets` NAT cannot always reach the host LAN;
  try a VPS or a reachable IP.
- **USB mouse:** driver, cursor, buttons and wheel are implemented; physical
  testing with a USB mouse is still pending.
- **Text:** Hubbub outputs UTF-8, but the renderer stays on Latin-1 plus 76
  emoji; other code points show as `?`. No web fonts or CJK.
- **HTML5:** Hubbub builds the tree; there are no scripts or DOM sandbox.
  20,000 nodes per page.
- **Forms:** GET forms are sent as a URL and POST forms are submitted with
  `application/x-www-form-urlencoded`. There is no file upload or field
  validation. Buttons without a form (or `type=button`) do nothing because
  there is no JavaScript engine.
- **Backgrounds:** only `body background` and table colors; no general CSS
  `background-image` or gradients.
- **CSS:** libcss resolves selectors, cascade, specificity and inheritance.
  Layout applies colour, typography, alignment, whitespace, `display`,
  `visibility`, margins, padding, `max-width`, explicit widths, block
  backgrounds, top/bottom borders, rounded corners, shadows, filters,
  line-height, text-transform, absolute positioning and a column/wrap
  approximation of flex/grid rows (up to 4 columns).
- **Not supported:** floats, CSS grid line placement, `@import`, web fonts
  (the renderer keeps its bitmap font), and filters other than invert,
  grayscale and opacity.
- **Cookies:** session jar in RAM, without `HttpOnly`, `Secure` or `SameSite`.
- **Tabs:** maximum four, cached in RAM; they are not restored on restart.
- **4:3:** this is a 640 px viewport centered in the 480p output, not a GS mode
  change. On a 16:9 TV it shows side bars.

</details>

## Documentation

| Topic | Document |
|---|---|
| Architecture | [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) |
| Hull UI | [`docs/HULL_UI.md`](docs/HULL_UI.md) |
| Networking | [`docs/NETWORK.md`](docs/NETWORK.md) |
| JavaScript proxy | [`docs/PROXY.md`](docs/PROXY.md) |
| Testing | [`docs/TESTING.md`](docs/TESTING.md) |
| Fonts | [`docs/FONTS.md`](docs/FONTS.md) |
| Plan and roadmap | [`docs/PLAN.md`](docs/PLAN.md) · [`docs/ROADMAP.md`](docs/ROADMAP.md) |
| Licensing | [`docs/LICENSING.md`](docs/LICENSING.md) · [`NOTICES.md`](NOTICES.md) |

## Credits

- **Code:** MIT ([`LICENSE`](LICENSE)). License under review if GPL code from
  NetSurf is absorbed; see [`docs/LICENSING.md`](docs/LICENSING.md).
- **Icons:** Font Awesome Free 6.x, CC BY 4.0.
- **Fonts:** Noto Sans and Noto Sans Mono, OFL-1.1.
- **Emoji:** Noto Color Emoji, OFL-1.1.
- **Images:** `stb_image`, public domain / MIT.
- **Parser and styles:** libhubbub, libcss 0.9.2, libparserutils 0.2.5 and
  libwapcaplet 0.4.3 from NetSurf 3.11, MIT.
- **IRX modules:** ps2sdk, Academic Free License 2.0.
- **USB input and editing semantics:** inspired by OptiCraft Heritage (MIT);
  no game engine code was copied.

## License

[MIT](LICENSE) © 2026 S2M Browser contributors.

---

<p align="center"><sub>Built for a console from 2000 with 32 MB of RAM.</sub></p>
