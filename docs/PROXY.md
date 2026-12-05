# Proxy JS (Chromium headless)

La PS2 no ejecuta JavaScript. `proxy/s2m_proxy.py` es un proxy HTTP
forward que:

1. recibe `GET http://destino/...` desde la consola;
2. carga la página en Chromium headless con `--dump-dom`;
3. deja que el JS se ejecute y muta el DOM;
4. elimina `<script>`;
5. devuelve el DOM final como HTML.

La consola parsea y dibuja ese HTML como cualquier otra página. Los
assets (imágenes, CSS, fuentes, JSON) no se ejecutan: se piden al origen y
se devuelven tal cual.

## Requisitos

- Python 3.10+ (stdlib).
- Chromium o Google Chrome en `PATH`, o `S2M_BROWSER=/ruta/al/navegador`.
- La PS2 debe poder alcanzar el host del proxy por HTTP.

## Arranque

```sh
python3 proxy/s2m_proxy.py --port 8080
# o:
S2M_BROWSER=/usr/bin/chromium python3 proxy/s2m_proxy.py --port 8080
```

En la PS2:

1. Options → Proxy = `IP_DEL_HOST:8080`.
2. Abrir una URL `http://...`.

El cliente manda la URL absoluta en la request line, como un proxy
forward normal.

## Selftest

```sh
python3 proxy/s2m_proxy.py --selftest
```

El test levanta un origen local con un `<script>` que cambia el DOM y
verifica que el proxy devuelva `JS OK`, es decir, que Chromium ejecutó el
script. Resultado esperado:

```
selftest OK: Chromium executed JS
```

Prueba manual desde el host:

```sh
curl -x http://127.0.0.1:8080 http://example.com/ | head
```

## Límites

- **Sólo HTTP.** `https://` y `CONNECT` devuelven 501. Para HTTPS hace
  falta un proxy que termine TLS.
- No reescribe links ni assets; la consola resuelve relativos contra la
  URL original y usa el mismo proxy para las imágenes.
- `--dump-dom` espera una ventana de tiempo virtual de 5 s; páginas que
  cargan tarde pueden quedar incompletas.
- No hay autenticación, caché ni límite de tamaño. No exponer el puerto a
  Internet sin firewall.
- La NAT `Sockets` de PCSX2 no siempre enruta a la LAN del host. Si la
  PS2 no conecta, usar un VPS, un túnel o una IP alcanzable; `localhost`
  desde la PS2 no es el host.

## Seguridad

El proxy ejecuta páginas arbitrarias en Chromium headless con
`--no-sandbox` (necesario en muchos contenedores). Usalo en una red de
confianza, con el puerto cerrado hacia afuera, y preferí un usuario sin
privilegios. Chromium corre con un `--user-data-dir` temporal por request.
