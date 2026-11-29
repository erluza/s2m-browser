# Red en PS2

## Qué funciona

- Enlace Ethernet, DHCP, IPv4.
- DNS por el servidor del DHCP; si falla, reintento con `1.1.1.1`.
- HTTP/1.1 `GET` con `Connection: close`.
- `Content-Length` y `Transfer-Encoding: chunked`.
- URL por IP o por nombre.
- Imágenes remotas (`<img src="...">`) por el mismo cliente.
- Timeout de conexión (5 s) y de lectura (8 s); un host caído no cuelga
  la consola.

Probado en PCSX2 2.8.2 con DEV9 `Sockets`:

- `http://example.com/` → 200, página "Example Domain".
- `http://info.cern.ch/` → 200, la primera web de la historia, con H1 y
  enlaces.

## Cómo se dispara

El ELF lee la primera línea de:

1. `host:corpus/url.txt`
2. `host:url.txt`
3. `mass:/S2M/url.txt`
4. `mass:/url.txt`

y guarda la URL si empieza con `http://`. Al presionar **L2**:

1. Muestra "Conectando..." en la burbuja inferior.
2. Carga los IRX embebidos y pide DHCP (puede tardar unos segundos).
3. Resuelve el host y descarga.
4. Navega a la página remota; queda en el historial (Triángulo vuelve).

`corpus/url.txt` de ejemplo apunta a `http://info.cern.ch/`.

## Detalles de implementación

- IRX embebidos: `ps2dev9.irx`, `netman.irx`, `smap.irx`, alineados a
  64 bytes. Sin alineación, `SifExecModuleBuffer` se queda colgado.
- No se resetea el IOP: el pad y el GS siguen funcionando. La primera
  versión reseteaba y colgaba; el stack entra en un IOP ya inicializado.
- `NetManInit()` + `ps2ipInit()` + `ps2ip_setconfig(dhcp=1)`.
- `connect` se pone en no bloqueante con `lwip_fcntl` y se espera con
  `select`; luego se vuelve a bloqueante y se usan timeouts de socket.
- DNS: `gethostbyname`; si falla, `dns_setserver(0, 1.1.1.1)` y reintento.
- Tope de respuesta: 1 MB.
- Sin TLS: `https://` se rechaza con un mensaje. El proxy resuelve eso.
- Sin redirecciones: un 3xx se informa como error (el host sí las sigue).

## Problemas vistos

| Síntoma | Causa |
|---|---|
| Se queda en "Conectando..." para siempre | IRX sin alinear, o `connect` bloqueante a un host inalcanzable |
| "DNS failed" | DNS del DHCP sin respuesta; el fallback 1.1.1.1 lo resuelve |
| "connect failed (113)" | host inalcanzable desde la NAT de PCSX2 (p. ej. una IP de la LAN del host) |
| El pad deja de responder | se reseteó el IOP sin recargar SIO2MAN/PADMAN |

## PCSX2

En `PCSX2.ini`:

```ini
[DEV9/Eth]
EthEnable = true
EthApi = Sockets
EthDevice = <interfaz>
```

El DHCP virtual entrega 192.0.2.100; la NAT no siempre enruta a la LAN
del host. Para el proxy conviene un VPS o una IP alcanzable por la NAT.
