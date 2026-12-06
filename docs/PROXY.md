# Proxy S2M (HTTP/HTTPS y adaptación para PS2)

`proxy/s2m_proxy.py` es un proxy forward preconfigurado en Python 3
(stdlib pura, sin dependencias obligatorias) pensado para correr con un
solo comando en Linux y Windows y servir páginas modernas a una PS2 en
la red local.

## Qué resuelve

1. **HTTPS sin TLS en la PS2:** el navegador envía `GET https://...` o
   `POST https://...` al proxy por HTTP plano en la LAN; el proxy termina
   TLS, descomprime `gzip`/`deflate`, conserva `Set-Cookie`/`Cookie` y
   devuelve `HTTP/1.1` con `Connection: close`.
2. **Adaptación a la capacidad de la PS2 (`X-S2M-Caps`):**
   - Elimina `<script>`, `<svg>`, `<template>`, `<canvas>`, `<video>`,
     `<audio>` y píxeles de tracking; desenvuelve `<noscript>`.
   - Limita a `<= 48` etiquetas `<img>` (bajo el corte duro de 64 de
     S2M), `<= 8` bloques `<style>` / `48 KB` de CSS y `<= 448 KB` de
     HTML (bajo el límite de 512 KB) / `<= 15 000` nodos.
   - Con `Pillow` instalado (opcional): redimensiona imágenes al ancho del
     viewport (`720`/`640` x `360`) y transcodifica WebP/AVIF a
     JPEG/PNG compatibles con `stb_image`.
   - Caché LRU en memoria de 32 MB para assets e imágenes repetidas.
3. **Preconfiguración y autodescubrimiento LAN:**
   - Escucha en `0.0.0.0:8080` (TCP) y responde al beacon UDP
     `S2M_PROXY_DISCOVER_V1` en el puerto `8081`.
   - En la PS2, `Proxy` viene por defecto en `auto` y `Proxy mode` en
     `Auto (HTTPS Proxy)`: `http://` navega directo y `https://` pasa por
     el proxy descubierto automáticamente.

## Cómo correrlo

### Linux

```sh
./proxy/start_proxy_linux.sh
# o manualmente:
python3 proxy/s2m_proxy.py --port 8080
```

Si hay firewall activo en la PC:

```sh
sudo ufw allow 8080/tcp
sudo ufw allow 8081/udp
```

### Windows

Doble clic en `proxy\start_proxy_windows.bat` (o en consola
`py -3 proxy\s2m_proxy.py`). Si Windows Defender Firewall bloquea la
conexión de la PS2 en red privada, permití acceso en red privada o ejecutá
una vez como Administrador:

```bat
netsh advfirewall firewall add rule name="S2M Proxy TCP" dir=in action=allow protocol=TCP localport=8080 profile=private
netsh advfirewall firewall add rule name="S2M Proxy UDP" dir=in action=allow protocol=UDP localport=8081 profile=private
```

## Switch en el navegador (HTTP / HTTPS)

- **`Ctrl+P`**, icono de escudo en el Hull, menú `Proxy mode` u
  `Options -> Settings -> Proxy mode`:
  - `Off (HTTP only)`: todo directo; bloquea `https://`.
  - `Auto (HTTPS Proxy)` *(default)*: `http://` directo, `https://` por
    proxy (incluye saltos `301/302` de HTTP a HTTPS).
  - `All via Proxy`: `http://` y `https://` por proxy (útil en sitios
    HTTP pesados como la portada de `theoldnet.com/`).
- `Options -> Settings -> Find LAN proxy`: re-escanea la LAN por UDP
  `8081` y fija la IP detectada.

## Modo JS opcional

Por defecto (`--js off`), el proxy no lanza Chromium para responder en
milisegundos sin dependencias. Si querés renderizar SPAs con Chromium,
Chrome o Edge (`msedge` en Windows):

```sh
python3 proxy/s2m_proxy.py --js auto    # o --js always
```

## Verificación

```sh
python3 proxy/s2m_proxy.py --selftest
```

Prueba HTTP, terminación TLS HTTPS real, POST, `Set-Cookie`/redirect,
destilado de HTML pesado (>512 KB y >64 `<img>`), adaptación de imágenes y
descubrimiento UDP `8081`.
