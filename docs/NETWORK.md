# Red en PS2

## Qué funciona

- Enlace Ethernet, DHCP, IPv4.
- DNS por el servidor del DHCP; si falla, reintento con `1.1.1.1`.
- HTTP/1.1 `GET` y `POST` con `Connection: close`.
- `Content-Length` y `Transfer-Encoding: chunked`.
- URL por IP o por nombre, con puerto opcional (`host:8080`).
- Imágenes remotas (`<img src="...">`) por el mismo cliente.
- Timeout de conexión (5 s) y de lectura (8 s); un host caído no cuelga
  la consola.
- **Cookies de sesión** (`Set-Cookie` / `Cookie`).
- **Redirecciones** 301/302/303/307/308, hasta cinco saltos.
- Proxy HTTP opcional (`host:port`).
- `POST` con `application/x-www-form-urlencoded` y `Content-Length`;
  usado por el guestbook. Tras un 301/302/303 se reintenta como GET;
  tras 307/308 se conserva el POST.

## Pruebas reales

En PCSX2 2.8.2, DEV9 `Sockets`, teclado USB:

| URL | Resultado |
|---|---|
| `http://example.com/` | 200, "Example Domain" |
| `http://info.cern.ch/` | 200, primera web de la historia |
| `http://httpbin.org/cookies/set?s2m=on` | 302 a `/cookies`; la página final muestra `{"cookies":{"s2m":"on"}}` |

La última prueba verifica las tres cosas a la vez:

1. el cliente siguió el `Location: /cookies`;
2. guardó `Set-Cookie: s2m=on; Path=/`;
3. envió `Cookie: s2m=on` en la petición redirigida.

## Cómo se dispara

La red se levanta en la **pantalla de carga**, antes del index, si
`Network on boot` está activo (default). Etapas: IRX + link + DHCP + DNS.

- Para navegar, enfocá la omnibox con **L2**, clic o **Ctrl+L**, escribí
  una URL `http://` (o un dominio con punto) y presioná Enter/Cruz.
- Los bookmarks del index y de Options abren HTTP directamente.
- Triángulo vuelve; la página remota queda en el historial.
- Si `Network on boot` está apagado, la primera URL HTTP inicializa la red
  bajo demanda.
- El proxy se configura en Options → Proxy (`host:port`). Se usa para
  cualquier URL HTTP cuando no está vacío.

## Detalles de implementación

- IRX embebidos: `ps2dev9.irx`, `netman.irx`, `smap.irx`, alineados a
  64 bytes. Sin alineación, `SifExecModuleBuffer` se queda colgado.
- No se resetea el IOP: el pad y el GS siguen funcionando. La primera
  versión reseteaba y colgaba; el stack entra en un IOP ya inicializado.
- `NetManInit()` + `ps2ipInit()` + `ps2ip_setconfig(dhcp=1)`.
- `connect` se pone en no bloqueante con `lwip_fcntl` y se espera con
  `select`; luego se vuelve a bloqueante y se usan timeouts de socket.
- DNS: `gethostbyname`; el DHCP de PCSX2 suele dar un DNS muerto, así que
  se fija `1.1.1.1` al terminar DHCP y además hay reintento si falla.
- **Modos de proxy (`Ctrl+P` / Options):** `Off` (HTTP directo),
  `Auto` (HTTP directo + HTTPS vía proxy, default) y `All` (todo por
  proxy), con `proxy=auto` por defecto y autodescubrimiento UDP `8081`.
- Sin TLS nativo en la consola: `https://` se enruta por el proxy S2M
  que termina TLS, adapta la página y devuelve HTTP/1.1.
- Tope de respuesta: 1 MB.
- La omnibox normaliza `dominio.tld` y `dominio.tld:puerto` a `http://`.

## Cookies

Jar de sesión en RAM, máximo 64 entradas. Cada entrada guarda:

- dominio (el `Domain` del header o el host de la petición);
- path (el `Path` del header o `/`);
- nombre y valor;
- `Max-Age=0` borra la entrada.

Se envían como `Cookie: a=1; b=2` cuando el host y el path coinciden. No
hay expiración, `HttpOnly`, `Secure` ni `SameSite`; no se persisten entre
reinicios. Reset settings llama a `s2m_ps2_net_clear_cookies()`.

## Redirecciones

`http_once()` devuelve el status y el header `Location`. El wrapper
`s2m_ps2_http_get()`:

- acepta 301, 302, 303, 307 y 308;
- resuelve `Location` absoluto o relativo con `s2m_url_join()`;
- libera el body anterior y repite el GET;
- corta en cinco saltos con "too many redirects";
- si un 3xx no trae `Location`, lo devuelve como error informado;
- si un 3xx cambia `http://` → `https://`, el cliente conmuta al proxy
  automáticamente según el `Proxy mode`.

## Problemas vistos

| Síntoma | Causa |
|---|---|
| Se queda en "Conectando..." para siempre | IRX sin alinear, o `connect` bloqueante a un host inalcanzable |
| "DNS failed" | DNS del DHCP sin respuesta; el fallback 1.1.1.1 lo resuelve |
| "connect failed (113)" | host inalcanzable desde la NAT de PCSX2 (p. ej. una IP de la LAN del host) |
| El pad deja de responder | se reseteó el IOP sin recargar SIO2MAN/PADMAN; por eso el pad se inicializa antes que la red |
| La URL no navega | falta el esquema y no tiene punto; escribí `http://...` |
| La cookie no aparece | header `Set-Cookie` con `Domain` que no matchea el host, o jar lleno |

## PCSX2

En `PCSX2.ini`:

```ini
[DEV9/Eth]
EthEnable = true
EthApi = Sockets
EthDevice = <interfaz>
```

El DHCP virtual entrega una IP de la LAN virtual; la NAT no siempre
enruta a la LAN del host. Por eso un servidor local en
`192.168.0.52:8000` puede no ser alcanzable desde el juego, aunque el
host lo vea con `curl`. Para el proxy o pruebas locales conviene un VPS,
un túnel o una IP alcanzable por la NAT.

`EthApi = Sockets` no expone `127.0.0.1` del host al guest. No usar
`localhost` como proxy desde la PS2.
