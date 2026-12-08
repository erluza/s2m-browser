#!/usr/bin/env python3
"""S2M Proxy control panel: a local, dependency-free GUI.

The panel is a small HTTP app bound to 127.0.0.1 that opens in the default
browser. It starts/stops the proxy, edits every setting, shows live traffic
and restores factory defaults. No third-party packages, no GUI toolkit.

Run:
  Linux:   ./proxy/start_proxy_gui_linux.sh
  Windows: proxy\\start_proxy_gui_windows.bat
  Manual:  python3 proxy/s2m_proxy_gui.py
  Test:    python3 proxy/s2m_proxy_gui.py --selftest
"""

import argparse
import json
import os
import sys
import threading
import time
import urllib.request
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import s2m_proxy  # noqa: E402
from s2m_config import DEFAULTS, ProxyConfig, IMAGE_LEVELS, UA_PROFILES  # noqa: E402

VERSION = "1.0"
PANEL_PORT = 8090
SETTINGS_NAME = "gui-settings.json"


PANEL_HTML = r"""<!doctype html>
<html lang="es">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>S2M Proxy</title>
<style>
:root{
  --bg:#14171c; --card:#1c2129; --card2:#232a34; --line:#2e3745;
  --text:#e7ecf3; --dim:#9aa7b8; --accent:#4f8cff; --ok:#3ecf8e;
  --warn:#f0b429; --bad:#ef5350;
}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);
  font:14px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{display:flex;align-items:center;gap:12px;padding:14px 20px;
  border-bottom:1px solid var(--line);background:var(--card);position:sticky;top:0;z-index:5}
header h1{font-size:16px;margin:0;font-weight:650;letter-spacing:.2px}
.dot{width:10px;height:10px;border-radius:50%;background:var(--bad);flex:0 0 auto}
.dot.on{background:var(--ok);box-shadow:0 0 8px var(--ok)}
.status{font-size:13px;color:var(--dim)}
header .spacer{flex:1}
button{font:inherit;border:1px solid var(--line);background:var(--card2);
  color:var(--text);padding:8px 14px;border-radius:8px;cursor:pointer}
button:hover{border-color:#3d4a5d}
button.primary{background:var(--accent);border-color:var(--accent);color:#fff;font-weight:600}
button.danger{color:#ffb4b4;border-color:#5a2a2a}
button.small{padding:4px 10px;font-size:12px}
main{max-width:920px;margin:0 auto;padding:20px}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;
  padding:16px 18px;margin-bottom:16px}
.card h2{font-size:14px;margin:0 0 12px;color:var(--dim);font-weight:600;
  text-transform:uppercase;letter-spacing:.6px}
.row{display:flex;gap:12px;align-items:center;flex-wrap:wrap}
.grow{flex:1}
.big{font-size:15px}
.mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace}
.addr{display:flex;gap:8px;align-items:center;flex-wrap:wrap;margin-top:8px}
.addr code{background:#0e1116;border:1px solid var(--line);border-radius:8px;
  padding:8px 12px;font-size:15px}
.stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(120px,1fr));gap:10px}
.stat{background:var(--card2);border:1px solid var(--line);border-radius:10px;padding:10px 12px}
.stat b{display:block;font-size:18px}
.stat span{font-size:11px;color:var(--dim);text-transform:uppercase;letter-spacing:.5px}
label{display:block;font-size:12px;color:var(--dim);margin-bottom:4px}
input,select{width:100%;font:inherit;background:#0e1116;color:var(--text);
  border:1px solid var(--line);border-radius:8px;padding:8px 10px}
input:focus,select:focus{outline:none;border-color:var(--accent)}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(190px,1fr));gap:12px}
.hint{font-size:12px;color:var(--dim);margin-top:6px}
.pill{font-size:12px;padding:3px 9px;border-radius:999px;background:var(--card2);
  border:1px solid var(--line);color:var(--dim)}
.pill.ok{color:var(--ok);border-color:#26503c}
.pill.bad{color:var(--warn);border-color:#5a4a1e}
pre.log{background:#0e1116;border:1px solid var(--line);border-radius:10px;
  padding:10px;height:190px;overflow:auto;font-size:12px;margin:0;color:#b9c6d6}
.tabs{display:flex;gap:8px;margin-bottom:16px}
.tab{padding:8px 16px;border-radius:8px;border:1px solid var(--line);
  background:transparent;color:var(--dim);cursor:pointer}
.tab.active{background:var(--card2);color:var(--text);border-color:#3d4a5d}
.hide{display:none!important}
.toast{position:fixed;bottom:18px;left:50%;transform:translateX(-50%);
  background:#243044;border:1px solid #35507a;color:#dbe7ff;padding:10px 16px;
  border-radius:10px;opacity:0;transition:opacity .2s;pointer-events:none;z-index:20}
.toast.show{opacity:1}
details summary{cursor:pointer;color:var(--dim);font-size:12px;margin-top:10px}
</style>
</head>
<body>
<header>
  <div class="dot" id="dot"></div>
  <h1>S2M Proxy</h1>
  <span class="status" id="statusText">cargando…</span>
  <span class="spacer"></span>
  <span class="pill" id="pilPill">Pillow</span>
  <button class="small" id="langBtn" title="Language">EN</button>
</header>

<main>
  <div class="tabs">
    <button class="tab active" data-tab="basic" id="tabBasic">Básico</button>
    <button class="tab" data-tab="advanced" id="tabAdvanced">Avanzado</button>
  </div>

  <!-- BASIC -->
  <section id="viewBasic">
    <div class="card">
      <div class="row">
        <button class="primary" id="toggleBtn">Iniciar proxy</button>
        <div class="grow"></div>
        <span class="mono" id="endpoint">—</span>
      </div>
      <div class="addr">
        <code id="lanAddr">detectando…</code>
        <button class="small" id="copyBtn">Copiar</button>
        <span class="hint" id="ps2Hint"></span>
      </div>
    </div>

    <div class="card">
      <h2 id="hQuick">Ajustes rápidos</h2>
      <div class="grid">
        <div>
          <label id="lblImage">Compresión de imágenes</label>
          <select id="imageLevel">
            <option value="off">Sin compresión</option>
            <option value="low">Baja</option>
            <option value="medium">Media</option>
            <option value="high">Alta</option>
            <option value="ultra">Máxima</option>
          </select>
        </div>
        <div>
          <label id="lblJs">JavaScript (navegador headless)</label>
          <select id="js">
            <option value="off">Desactivado (rápido)</option>
            <option value="auto">Automático</option>
            <option value="always">Siempre (lento)</option>
          </select>
        </div>
        <div>
          <label id="lblText">Texto para la PS2</label>
          <select id="textMode">
            <option value="latin1">Latín-1 + emoji</option>
            <option value="ascii">ASCII simple</option>
            <option value="utf8">UTF-8 sin cambios</option>
          </select>
        </div>
      </div>
      <div class="hint" id="quickHint"></div>
    </div>

    <div class="card">
      <h2 id="hStats">Tráfico</h2>
      <div class="stats" id="stats"></div>
    </div>
  </section>

  <!-- ADVANCED -->
  <section id="viewAdvanced" class="hide">
    <div class="card">
      <h2>Red</h2>
      <div class="grid">
        <div><label>IP de escucha</label><input id="bind"></div>
        <div><label>Puerto TCP</label><input id="port" type="number"></div>
        <div><label>Puerto UDP (descubrimiento)</label><input id="discover_port" type="number"></div>
        <div><label>Timeout upstream (s)</label><input id="upstream_timeout" type="number"></div>
        <div><label>Máximo por respuesta (MB)</label><input id="upstream_max_mb" type="number" step="0.5"></div>
        <div><label>TLS inseguro</label><select id="insecure"><option value="false">No</option><option value="true">Sí</option></select></div>
      </div>
    </div>

    <div class="card">
      <h2>Límites PS2</h2>
      <div class="grid">
        <div><label>Ancho de viewport</label><input id="viewport" type="number"></div>
        <div><label>HTML máximo (KB)</label><input id="html_max_kb" type="number"></div>
        <div><label>Nodos máximos</label><input id="nodes_max" type="number"></div>
        <div><label>Etiquetas &lt;img&gt;</label><input id="img_tags_max" type="number"></div>
        <div><label>Bloques &lt;style&gt;</label><input id="css_blocks_max" type="number"></div>
        <div><label>CSS máximo (KB)</label><input id="css_bytes_kb" type="number"></div>
        <div><label>Respuesta máxima (KB)</label><input id="net_max_kb" type="number"></div>
      </div>
    </div>

    <div class="card">
      <h2>Imágenes</h2>
      <div class="grid">
        <div><label>Nivel</label><select id="image_level">
          <option value="off">Sin compresión</option><option value="low">Baja</option>
          <option value="medium">Media</option><option value="high">Alta</option>
          <option value="ultra">Máxima</option></select></div>
        <div><label>Calidad JPEG (0 = nivel)</label><input id="image_quality" type="number"></div>
        <div><label>Ancho máximo (0 = viewport)</label><input id="img_max_w" type="number"></div>
        <div><label>Alto máximo (0 = nivel)</label><input id="img_max_h" type="number"></div>
        <div><label>Omitir menores a (KB)</label><input id="img_skip_kb" type="number"></div>
        <div><label>Mantener PNG</label><select id="keep_png"><option value="false">No</option><option value="true">Sí</option></select></div>
      </div>
      <div class="hint">Los niveles fijan alto, calidad y presupuesto de bytes. Las imágenes que ya entran no se re-comprimen.</div>
    </div>

    <div class="card">
      <h2>Texto</h2>
      <div class="grid">
        <div><label>Modo</label><select id="text_mode">
          <option value="latin1">Latín-1 + emoji</option><option value="ascii">ASCII simple</option>
          <option value="utf8">UTF-8 sin cambios</option></select></div>
        <div><label>Emoji como entidades</label><select id="emoji_entities"><option value="true">Sí</option><option value="false">No</option></select></div>
        <div><label>Quitar nav/aside/footer</label><select id="strip_chrome"><option value="false">No</option><option value="true">Sí</option></select></div>
      </div>
      <div class="hint">Latín-1 convierte comillas y guiones tipográficos, pliega acentos y convierte los 76 emoji de S2M en entidades que el navegador dibuja.</div>
    </div>

    <div class="card">
      <h2>Sigilo / anti-bot</h2>
      <div class="grid">
        <div><label>Perfil de navegador</label><select id="ua_profile">
          <option value="chrome-desktop">Chrome escritorio</option>
          <option value="chrome-mobile">Chrome móvil</option>
          <option value="firefox-desktop">Firefox escritorio</option>
          <option value="safari-mac">Safari macOS</option>
          <option value="custom">Personalizado</option></select></div>
        <div><label>User-Agent personalizado</label><input id="custom_ua" placeholder="Mozilla/5.0 …"></div>
        <div><label>Accept-Language</label><input id="accept_language"></div>
        <div><label>Cadena de Referer</label><select id="referer_chain"><option value="true">Sí</option><option value="false">No</option></select></div>
        <div><label>Reintentar si 403/429</label><select id="retry_blocked"><option value="true">Sí</option><option value="false">No</option></select></div>
        <div><label>Dominios bloqueados</label><input id="block_hosts" placeholder="doubleclick.net, ads.example"></div>
      </div>
      <div class="hint">El reintento cambia de perfil de navegador una vez y repite la petición. Los dominios bloqueados se separan por comas.</div>
    </div>

    <div class="card">
      <h2>JavaScript</h2>
      <div class="grid">
        <div><label>Modo</label><select id="js2">
          <option value="off">Desactivado</option><option value="auto">Automático</option>
          <option value="always">Siempre</option></select></div>
        <div><label>Ruta del navegador</label><input id="browser_path" placeholder="automático"></div>
        <div><label>Timeout (s)</label><input id="js_timeout" type="number"></div>
        <div><label>Virtual time (ms)</label><input id="js_virtual_time" type="number"></div>
      </div>
    </div>

    <div class="card">
      <h2>Caché y registro</h2>
      <div class="grid">
        <div><label>Caché (MB)</label><input id="cache_mb" type="number"></div>
        <div><label>TTL (s)</label><input id="cache_ttl" type="number"></div>
        <div><label>Líneas de log</label><input id="log_lines" type="number"></div>
        <div><label>Silencioso</label><select id="quiet"><option value="false">No</option><option value="true">Sí</option></select></div>
      </div>
      <div class="row" style="margin-top:12px">
        <button class="small" id="clearCacheBtn">Vaciar caché</button>
        <button class="small" id="clearLogBtn">Limpiar log</button>
        <button class="small" id="diagBtn">Diagnóstico de red</button>
      </div>
      <pre class="log mono" id="diag" style="height:96px;margin-top:10px"></pre>
    </div>

    <div class="row">
      <button class="primary" id="saveBtn">Guardar y aplicar</button>
      <button class="danger" id="resetBtn">Restablecer de fábrica</button>
      <div class="grow"></div>
      <button id="backBtn">Volver a básico</button>
    </div>
  </section>

  <div class="card">
    <h2 id="hLog">Registro</h2>
    <pre class="log mono" id="log"></pre>
  </div>
</main>

<div class="toast" id="toast"></div>
<script>
const $ = (id) => document.getElementById(id);
const I18N = {
  es: {
    basic:"Básico", advanced:"Avanzado", start:"Iniciar proxy", stop:"Detener proxy",
    running:"En ejecución", stopped:"Detenido", loading:"cargando…",
    quick:"Ajustes rápidos", image:"Compresión de imágenes", js:"JavaScript (navegador headless)",
    text:"Texto para la PS2", stats:"Tráfico", log:"Registro",
    ps2:"En la PS2: Proxy = auto, o esta IP en Options.", copied:"Copiado",
    saved:"Guardado", reset:"Valores de fábrica restaurados", cache:"Caché vaciada",
    logcleared:"Log limpio", error:"Error", req:"Peticiones", savedk:"Ahorrado",
    images:"Imágenes", cachehits:"Caché", retries:"Reintentos", blocked:"Bloqueos",
    hint:"Sin compresión envía la imagen original. Media es el equilibrio recomendado.",
    jsHint:"Automático solo usa Chromium cuando la página parece una SPA vacía."
  },
  en: {
    basic:"Basic", advanced:"Advanced", start:"Start proxy", stop:"Stop proxy",
    running:"Running", stopped:"Stopped", loading:"loading…",
    quick:"Quick settings", image:"Image compression", js:"JavaScript (headless browser)",
    text:"Text for PS2", stats:"Traffic", log:"Log",
    ps2:"On the PS2: Proxy = auto, or this IP in Options.", copied:"Copied",
    saved:"Saved", reset:"Factory defaults restored", cache:"Cache cleared",
    logcleared:"Log cleared", error:"Error", req:"Requests", savedk:"Saved",
    images:"Images", cachehits:"Cache", retries:"Retries", blocked:"Blocked",
    hint:"Off sends the original image. Medium is the recommended balance.",
    jsHint:"Auto only runs Chromium when the page looks like an empty SPA."
  }
};
let lang = localStorage.getItem("s2m-lang") || "es";
let running = false, timer = null;

function t(k){ return (I18N[lang] && I18N[lang][k]) || k; }

function applyLang(){
  $("tabBasic").textContent = t("basic");
  $("tabAdvanced").textContent = t("advanced");
  $("hQuick").textContent = t("quick");
  $("hStats").textContent = t("stats");
  $("hLog").textContent = t("log");
  $("lblImage").textContent = t("image");
  $("lblJs").textContent = t("js");
  $("lblText").textContent = t("text");
  $("ps2Hint").textContent = t("ps2");
  $("quickHint").textContent = t("hint") + " " + t("jsHint");
  $("langBtn").textContent = lang === "es" ? "EN" : "ES";
  $("toggleBtn").textContent = running ? t("stop") : t("start");
  $("statusText").textContent = running ? t("running") : t("stopped");
}
function toast(msg){
  const el = $("toast");
  el.textContent = msg; el.classList.add("show");
  setTimeout(()=>el.classList.remove("show"), 1600);
}
async function api(path, body){
  const opt = body === undefined ? {} : {
    method:"POST", headers:{"Content-Type":"application/json"},
    body: JSON.stringify(body)
  };
  const r = await fetch(path, opt);
  const data = await r.json().catch(()=>({}));
  if(!r.ok) throw new Error(data.error || ("HTTP " + r.status));
  return data;
}
function fillForm(s){
  const setVal = (id, v) => { const el = $(id); if(el) el.value = String(v); };
  setVal("bind", s.bind); setVal("port", s.port); setVal("discover_port", s.discover_port);
  setVal("upstream_timeout", s.upstream_timeout);
  setVal("upstream_max_mb", Math.round((s.upstream_max/1048576)*10)/10);
  setVal("insecure", s.insecure);
  setVal("viewport", s.viewport);
  setVal("html_max_kb", Math.round(s.html_max/1024));
  setVal("nodes_max", s.nodes_max); setVal("img_tags_max", s.img_tags_max);
  setVal("css_blocks_max", s.css_blocks_max);
  setVal("css_bytes_kb", Math.round(s.css_bytes_max/1024));
  setVal("net_max_kb", Math.round(s.net_max/1024));
  setVal("image_level", s.image_level); setVal("image_quality", s.image_quality);
  setVal("img_max_w", s.img_max_w); setVal("img_max_h", s.img_max_h);
  setVal("img_skip_kb", s.img_skip_kb); setVal("keep_png", s.keep_png);
  setVal("text_mode", s.text_mode); setVal("emoji_entities", s.emoji_entities);
  setVal("strip_chrome", s.strip_chrome);
  setVal("ua_profile", s.ua_profile); setVal("custom_ua", s.custom_ua);
  setVal("accept_language", s.accept_language);
  setVal("referer_chain", s.referer_chain); setVal("retry_blocked", s.retry_blocked);
  setVal("block_hosts", s.block_hosts);
  setVal("js2", s.js); setVal("browser_path", s.browser_path);
  setVal("js_timeout", s.js_timeout); setVal("js_virtual_time", s.js_virtual_time);
  setVal("cache_mb", s.cache_mb); setVal("cache_ttl", s.cache_ttl);
  setVal("log_lines", s.log_lines); setVal("quiet", s.quiet);
  // Quick view
  setVal("imageLevel", s.image_level); setVal("js", s.js); setVal("textMode", s.text_mode);
}
function collect(){
  const num = (id) => parseInt($(id).value || "0", 10);
  const bool = (id) => $(id).value === "true";
  return {
    bind: $("bind").value.trim(), port: num("port"),
    discover_port: num("discover_port"), upstream_timeout: num("upstream_timeout"),
    upstream_max: Math.round(parseFloat($("upstream_max_mb").value || "6") * 1048576),
    insecure: bool("insecure"),
    viewport: num("viewport"), html_max: num("html_max_kb")*1024,
    nodes_max: num("nodes_max"), img_tags_max: num("img_tags_max"),
    css_blocks_max: num("css_blocks_max"), css_bytes_max: num("css_bytes_kb")*1024,
    net_max: num("net_max_kb")*1024,
    image_level: $("image_level").value, image_quality: num("image_quality"),
    img_max_w: num("img_max_w"), img_max_h: num("img_max_h"),
    img_skip_kb: num("img_skip_kb"), keep_png: bool("keep_png"),
    text_mode: $("text_mode").value, emoji_entities: bool("emoji_entities"),
    strip_chrome: bool("strip_chrome"),
    ua_profile: $("ua_profile").value, custom_ua: $("custom_ua").value.trim(),
    accept_language: $("accept_language").value.trim(),
    referer_chain: bool("referer_chain"), retry_blocked: bool("retry_blocked"),
    block_hosts: $("block_hosts").value.trim(),
    js: $("js2").value, browser_path: $("browser_path").value.trim(),
    js_timeout: num("js_timeout"), js_virtual_time: num("js_virtual_time"),
    cache_mb: num("cache_mb"), cache_ttl: num("cache_ttl"),
    log_lines: num("log_lines"), quiet: bool("quiet")
  };
}
function renderStats(st){
  const items = [
    [t("req"), st.requests], [t("savedk"), Math.round(st.saved/1024) + " KB"],
    [t("images"), st.images], [t("cachehits"), st.cache_hits],
    [t("retries"), st.retries], [t("blocked"), st.blocked]
  ];
  $("stats").innerHTML = items.map(([k,v]) =>
    `<div class="stat"><b>${v}</b><span>${k}</span></div>`).join("");
}
async function refresh(){
  try{
    const s = await api("/api/state");
    running = s.running;
    $("dot").classList.toggle("on", running);
    $("statusText").textContent = running ? t("running")
      : (s.error ? (t("stopped") + ": " + s.error) : t("stopped"));
    $("toggleBtn").textContent = running ? t("stop") : t("start");
    $("endpoint").textContent = s.endpoint || "—";
    $("lanAddr").textContent = (s.ips && s.ips.length) ? (s.ips[0] + ":" + s.cfg.port) : ("127.0.0.1:" + s.cfg.port);
    $("pilPill").textContent = "Pillow " + (s.has_pil ? "OK" : "no");
    $("pilPill").className = "pill " + (s.has_pil ? "ok" : "bad");
    renderStats(s.stats || {});
    $("log").textContent = (s.stats && s.stats.log || []).join("\n");
    if(!$("log").dataset.touched) fillForm(s.cfg);
  }catch(e){ /* panel restarting */ }
}
async function toggle(){
  try{
    if(running){ await api("/api/stop", {}); toast(t("stopped")); }
    else { await api("/api/start", {}); toast(t("running")); }
  }catch(e){ toast(t("error") + ": " + e.message); }
  refresh();
}
async function save(){
  try{
    await api("/api/settings", collect());
    toast(t("saved"));
    refresh();
  }catch(e){ toast(t("error") + ": " + e.message); }
}
function bindEvents(){
  $("toggleBtn").onclick = toggle;
  $("copyBtn").onclick = async () => {
    try{ await navigator.clipboard.writeText($("lanAddr").textContent); toast(t("copied")); }
    catch(e){ toast($("lanAddr").textContent); }
  };
  $("tabBasic").onclick = () => showTab("basic");
  $("tabAdvanced").onclick = () => showTab("advanced");
  $("backBtn").onclick = () => showTab("basic");
  $("saveBtn").onclick = save;
  $("resetBtn").onclick = async () => {
    if(!confirm(lang === "es" ? "¿Restablecer todos los valores de fábrica?" : "Restore all factory defaults?")) return;
    try{ await api("/api/reset", {}); toast(t("reset")); refresh(); }catch(e){ toast(t("error")); }
  };
  $("clearCacheBtn").onclick = async () => { await api("/api/clear-cache", {}); toast(t("cache")); };
  $("clearLogBtn").onclick = async () => { await api("/api/log/clear", {}); toast(t("logcleared")); };
  $("diagBtn").onclick = async () => {
    $("diag").textContent = (lang === "es" ? "Probando…" : "Testing…");
    try{
      const r = await api("/api/diagnose", {});
      $("diag").textContent = r.results.map(x =>
        `${x.name.padEnd(11)} ${String(x.status).padStart(3)}  ${x.bytes} B  ${x.note}`).join("\n");
    }catch(e){ $("diag").textContent = t("error") + ": " + e.message; }
  };
  $("langBtn").onclick = () => {
    lang = lang === "es" ? "en" : "es";
    localStorage.setItem("s2m-lang", lang);
    applyLang();
  };
  // Quick settings apply immediately
  for(const id of ["imageLevel","js","textMode"]){
    $(id).onchange = async () => {
      const map = {imageLevel:"image_level", js:"js", textMode:"text_mode"};
      try{ await api("/api/settings", {[map[id]]: $(id).value}); toast(t("saved")); }
      catch(e){ toast(t("error")); }
      refresh();
    };
  }
}
function showTab(name){
  const basic = name === "basic";
  $("viewBasic").classList.toggle("hide", !basic);
  $("viewAdvanced").classList.toggle("hide", basic);
  $("tabBasic").classList.toggle("active", basic);
  $("tabAdvanced").classList.toggle("active", !basic);
}
window.addEventListener("DOMContentLoaded", () => {
  bindEvents(); applyLang(); refresh();
  if(location.hash === "#advanced") showTab("advanced");
  timer = setInterval(refresh, 1500);
});
</script>
</body>
</html>
"""


# ---------------------------------------------------------------------------
# Panel application
# ---------------------------------------------------------------------------

class Panel:
    def __init__(self, cfg=None, settings_path=None, panel_port=PANEL_PORT,
                 open_browser=False):
        self.cfg = cfg or ProxyConfig()
        self.settings_path = settings_path or os.path.join(
            os.path.dirname(os.path.abspath(__file__)), SETTINGS_NAME)
        self.panel_port = panel_port
        self.runner = None
        self.lock = threading.Lock()
        self.srv = None
        self.thread = None
        self.open_browser = open_browser
        self.last_error = None

    # -- settings ---------------------------------------------------------
    def load(self):
        if not os.path.isfile(self.settings_path):
            return self
        try:
            with open(self.settings_path, "r", encoding="utf-8") as fh:
                data = json.load(fh)
            self.cfg.update(data)
        except Exception:
            pass
        return self

    def save(self):
        try:
            with open(self.settings_path, "w", encoding="utf-8") as fh:
                json.dump(self.cfg.to_dict(), fh, indent=2, sort_keys=True)
        except Exception:
            pass
        return self

    # -- proxy lifecycle --------------------------------------------------
    def start_proxy(self):
        if self.runner and self.runner.running():
            return True
        runner = s2m_proxy.ProxyRunner(self.cfg)
        try:
            runner.start()
        except Exception as e:
            self.last_error = str(e)
            return False
        self.runner = runner
        self.last_error = None
        return True

    def stop_proxy(self):
        if self.runner:
            self.runner.stop()
        return True

    def running(self):
        return bool(self.runner and self.runner.running())

    def state(self):
        st = {}
        if self.runner and self.runner.state:
            st = self.runner.state.snapshot()
        if not st:
            st = {"requests": 0, "https": 0, "cache_hits": 0, "bytes_in": 0,
                  "bytes_out": 0, "images": 0, "images_in": 0, "images_out": 0,
                  "blocked": 0, "retries": 0, "errors": 0, "saved": 0,
                  "uptime": 0, "log": []}
        ips = s2m_proxy.get_lan_ips()
        return {
            "version": VERSION,
            "running": self.running(),
            "endpoint": ("%s:%d" % (ips[0], self.cfg.get("port"))) if ips else "",
            "ips": ips,
            "cfg": self.cfg.to_dict(),
            "stats": st,
            "has_pil": s2m_proxy.HAS_PIL,
            "has_brotli": s2m_proxy.HAS_BROTLI,
            "browser": (self.runner.state.browser if self.runner and self.runner.state else None),
            "error": self.last_error,
            "image_levels": {k: v["label"] for k, v in IMAGE_LEVELS.items()},
        }

    def apply(self, payload):
        if not isinstance(payload, dict):
            return self.state()
        old_port = self.cfg.get("port")
        old_bind = self.cfg.get("bind")
        old_cache = (self.cfg.get("cache_mb"), self.cfg.get("cache_ttl"))
        self.cfg.update(payload)
        self.save()
        # Live-apply what does not need a restart.
        if self.runner and self.runner.state:
            st = self.runner.state
            new_cache = (self.cfg.get("cache_mb"), self.cfg.get("cache_ttl"))
            if new_cache != old_cache:
                st.cache = s2m_proxy.AssetCache(
                    max_bytes=max(0, new_cache[0]) * 1024 * 1024,
                    ttl_sec=new_cache[1])
        if self.running() and (old_port != self.cfg.get("port") or
                               old_bind != self.cfg.get("bind")):
            self.stop_proxy()
            self.start_proxy()
        return self.state()

    def factory(self):
        self.cfg.factory()
        self.save()
        if self.running():
            self.stop_proxy()
            self.start_proxy()
        return self.state()

    def diagnose(self):
        """Fetch a few real sites through the proxy stack to spot bot walls."""
        from s2m_config import profile_headers
        targets = [
            ("example.com", "https://example.com/"),
            ("wikipedia", "https://en.wikipedia.org/wiki/Main_Page"),
            ("cloudflare", "https://www.cloudflare.com/"),
        ]
        ctx = s2m_proxy.make_ssl_context(insecure=self.cfg.get("insecure"))
        results = []
        for name, url in targets:
            headers = profile_headers(self.cfg, dest="document")
            try:
                status, _hdrs, raw = s2m_proxy.fetch_upstream(
                    "GET", url, {}, None, ctx,
                    timeout=min(10, self.cfg.get("upstream_timeout")),
                    max_bytes=256 * 1024, base_headers=headers)
                note = "ok"
                if status in (401, 403, 429, 503):
                    note = "bot wall / rate limit"
                results.append({"name": name, "status": status,
                                "bytes": len(raw), "note": note})
            except Exception as e:
                results.append({"name": name, "status": 0,
                                "bytes": 0, "note": str(e)[:120]})
        return results

    # -- HTTP panel -------------------------------------------------------
    def start(self):
        panel = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a):
                pass

            def _json(self, obj, status=200):
                body = json.dumps(obj).encode("utf-8")
                self.send_response(status)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                self.wfile.write(body)

            def _body(self):
                try:
                    n = int(self.headers.get("Content-Length", "0"))
                except ValueError:
                    n = 0
                if n <= 0:
                    return {}
                raw = self.rfile.read(min(n, 1024 * 1024))
                try:
                    return json.loads(raw.decode("utf-8"))
                except Exception:
                    return {}

            def do_GET(self):
                if self.path in ("/", "/index.html"):
                    body = PANEL_HTML.encode("utf-8")
                    self.send_response(200)
                    self.send_header("Content-Type", "text/html; charset=utf-8")
                    self.send_header("Content-Length", str(len(body)))
                    self.send_header("Cache-Control", "no-store")
                    self.end_headers()
                    self.wfile.write(body)
                elif self.path == "/api/state":
                    self._json(panel.state())
                elif self.path == "/api/ping":
                    self._json({"ok": True})
                else:
                    self._json({"error": "not found"}, 404)

            def do_POST(self):
                data = self._body()
                try:
                    if self.path == "/api/settings":
                        self._json(panel.apply(data))
                    elif self.path == "/api/start":
                        ok = panel.start_proxy()
                        self._json(panel.state(), 200 if ok else 500)
                    elif self.path == "/api/stop":
                        panel.stop_proxy()
                        self._json(panel.state())
                    elif self.path == "/api/reset":
                        self._json(panel.factory())
                    elif self.path == "/api/clear-cache":
                        if panel.runner and panel.runner.state:
                            panel.runner.state.cache = s2m_proxy.AssetCache(
                                max_bytes=max(0, panel.cfg.get("cache_mb")) * 1024 * 1024,
                                ttl_sec=panel.cfg.get("cache_ttl"))
                        self._json(panel.state())
                    elif self.path == "/api/log/clear":
                        if panel.runner and panel.runner.state:
                            panel.runner.state.logs.clear()
                        self._json(panel.state())
                    elif self.path == "/api/diagnose":
                        self._json({"results": panel.diagnose()})
                    else:
                        self._json({"error": "not found"}, 404)
                except Exception as e:
                    self._json({"error": str(e)}, 500)

        ThreadingHTTPServer.allow_reuse_address = True
        ThreadingHTTPServer.daemon_threads = True
        self.srv = ThreadingHTTPServer(("127.0.0.1", self.panel_port), Handler)
        self.thread = threading.Thread(target=self.srv.serve_forever, daemon=True)
        self.thread.start()
        url = "http://127.0.0.1:%d/" % self.srv.server_port
        if self.open_browser:
            try:
                webbrowser.open(url)
            except Exception:
                pass
        return url

    def stop(self):
        if self.srv:
            self.srv.shutdown()
            self.srv.server_close()
            self.srv = None
        self.stop_proxy()


# ---------------------------------------------------------------------------
# Self test
# ---------------------------------------------------------------------------

def selftest():
    import tempfile
    tmp = tempfile.mkdtemp(prefix="s2m-gui-")
    settings = os.path.join(tmp, "settings.json")
    cfg = ProxyConfig({"port": 0, "discover_port": 0, "quiet": True, "cache_mb": 4})
    panel = Panel(cfg, settings, panel_port=0).load()
    url = panel.start()
    base = url.rstrip("/")

    def get(path):
        with urllib.request.urlopen(base + path, timeout=5) as r:
            return r.status, r.read()

    def post(path, payload):
        req = urllib.request.Request(
            base + path, data=json.dumps(payload).encode(),
            headers={"Content-Type": "application/json"}, method="POST")
        with urllib.request.urlopen(req, timeout=5) as r:
            return r.status, json.loads(r.read().decode())

    st, body = get("/")
    assert st == 200 and b"S2M Proxy" in body
    st, body = get("/api/state")
    data = json.loads(body)
    assert st == 200 and data["running"] is False

    import socket
    probe = socket.socket()
    probe.bind(("127.0.0.1", 0))
    free_port = probe.getsockname()[1]
    probe.close()

    st, data = post("/api/settings", {"image_level": "high", "port": free_port,
                                      "discover_port": 0})
    assert st == 200 and data["cfg"]["image_level"] == "high"
    assert os.path.isfile(settings)

    st, data = post("/api/start", {})
    assert st == 200 and data["running"] is True, data
    proxy_port = panel.runner.srv.server_port

    # Request through the started proxy to a local origin.
    import http.server
    class Origin(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass
        def do_GET(self):
            body = b"<html><body><p>hola \xe2\x80\x94 \xf0\x9f\x98\x80</p></body></html>"
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
    origin = ThreadingHTTPServer(("127.0.0.1", 0), Origin)
    threading.Thread(target=origin.serve_forever, daemon=True).start()
    import http.client
    conn = http.client.HTTPConnection("127.0.0.1", proxy_port, timeout=10)
    conn.request("GET", "http://127.0.0.1:%d/" % origin.server_port)
    resp = conn.getresponse()
    page = resp.read()
    conn.close()
    origin.shutdown()
    origin.server_close()
    assert resp.status == 200 and b"hola" in page, page
    assert b"&#128512;" in page, page  # emoji became an entity

    st, data = post("/api/clear-cache", {})
    assert st == 200
    st, data = post("/api/stop", {})
    assert st == 200 and data["running"] is False
    st, data = post("/api/reset", {})
    assert st == 200 and data["cfg"]["image_level"] == DEFAULTS["image_level"]

    panel.stop()
    import shutil
    shutil.rmtree(tmp, ignore_errors=True)
    print("GUI selftest OK: panel, settings, start/stop, emoji entities, factory reset")
    return 0


def main():
    ap = argparse.ArgumentParser(description="S2M Proxy control panel")
    ap.add_argument("--port", type=int, default=PANEL_PORT,
                    help="Panel port on 127.0.0.1 (default: 8090)")
    ap.add_argument("--no-browser", action="store_true",
                    help="Do not open the default browser")
    ap.add_argument("--no-autostart", action="store_true",
                    help="Do not start the proxy when the panel opens")
    ap.add_argument("--selftest", action="store_true", help="Run the panel self-test")
    args = ap.parse_args()

    if args.selftest:
        return selftest()

    panel = Panel(panel_port=args.port, open_browser=not args.no_browser).load()
    if not args.no_autostart:
        panel.start_proxy()
    try:
        url = panel.start()
    except OSError as e:
        print("Cannot open the panel on 127.0.0.1:%d (%s)." % (args.port, e))
        print("Try another port: python3 proxy/s2m_proxy_gui.py --port 8091")
        panel.stop_proxy()
        return 1
    print("S2M Proxy panel: %s" % url)
    print("  Proxy: %s" % ("running" if panel.running() else "stopped"))
    print("  Close this window or press Ctrl+C to stop everything.")
    try:
        while True:
            time.sleep(0.5)
    except KeyboardInterrupt:
        print("\nStopping...")
    finally:
        panel.stop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
