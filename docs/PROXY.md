# Proxy S2M: panel, HTTP/HTTPS y adaptación para PS2

`proxy/s2m_proxy.py` es un proxy forward preconfigurado en Python 3
(stdlib pura) que sirve páginas modernas a una PS2 en la red local.
`proxy/s2m_proxy_gui.py` es su panel de control: una interfaz local sin
dependencias que se abre en el navegador.

Nada de esto requiere instalar paquetes. `Pillow` es opcional y solo
habilita los niveles de compresión de imágenes; `brotli` y `certifi` se
detectan si están.

## Dos formas de usarlo

| Forma | Comando | Cuándo |
|---|---|---|
| **Panel** (recomendado) | `python3 proxy/s2m_proxy_gui.py` | Uso normal, ajustes, diagnóstico |
| **CLI** | `python3 proxy/s2m_proxy.py` | Servidores, scripts, systemd |

El panel arranca el proxy solo, muestra la IP que hay que poner en la PS2,
permite cambiar todo sin editar archivos y guarda los ajustes.

## Inicio rápido

### Linux

```sh
./proxy/start_proxy_gui_linux.sh
```

o:

```sh
python3 proxy/s2m_proxy_gui.py
```

### Windows

Doble clic en `proxy\start_proxy_gui_windows.bat`. Si Windows Defender
Firewall pregunta, permitir **red privada**.

### Firewall (solo si la PS2 no conecta)

```sh
sudo ufw allow 8080/tcp
sudo ufw allow 8081/udp
```

```bat
netsh advfirewall firewall add rule name="S2M Proxy TCP" dir=in action=allow protocol=TCP localport=8080 profile=private
netsh advfirewall firewall add rule name="S2M Proxy UDP" dir=in action=allow protocol=UDP localport=8081 profile=private
```

El panel escucha **solo en 127.0.0.1:8090**; el proxy escucha en
`0.0.0.0:8080` para que la consola lo alcance por LAN.

## Modo básico

Al abrir el panel:

- **Iniciar / Detener proxy:** arranca o para el proxy y el beacon UDP.
  El estado se muestra con el punto verde y el texto «En ejecución».
- **Dirección LAN:** la IP y puerto que hay que usar en la PS2. El botón
  **Copiar** la copia al portapapeles.
- **En la PS2:** `Proxy = auto` (descubrimiento UDP), o cargar esa IP en
  `Options`. `Proxy mode = Auto (HTTPS Proxy)` es el valor recomendado.
- **Compresión de imágenes:** `Sin compresión`, `Baja`, `Media` (default),
  `Alta`, `Máxima`.
- **JavaScript:** `Automático` (default; usa Chromium solo si la página
  parece generada por script), `Desactivado` (rápido) o `Siempre`.
- **Texto para la PS2:** `Latín-1 + emoji` (default), `ASCII simple` o
  `UTF-8 sin cambios`.
- **Tráfico:** peticiones, KB ahorrados, imágenes adaptadas, aciertos de
  caché, reintentos y bloqueos.

Los tres ajustes rápidos se aplican al instante, sin reiniciar.

## Modo avanzado

Botón **Avanzado**. Todo se guarda en `proxy/gui-settings.json` y se
aplica en caliente salvo los puertos, que reinician el proxy.

### Red

| Opción | Default | Efecto |
|---|---|---|
| IP de escucha | `0.0.0.0` | Interfaz donde escucha el proxy |
| Puerto TCP | `8080` | Puerto del proxy para la PS2 |
| Puerto UDP | `8081` | Beacon de descubrimiento (`0` lo desactiva) |
| Timeout upstream | `20` s | Corte de una petición al sitio |
| Máximo por respuesta | `6` MB | Tope de descarga antes de adaptar |
| TLS inseguro | `No` | No verifica certificados (solo para depurar) |

### Límites PS2

| Opción | Default | Límite real de S2M |
|---|---|---|
| Ancho de viewport | `720` | 640 en modo 4:3 |
| HTML máximo | `448` KB | aborta en 512 KB |
| Nodos máximos | `15000` | 20 000 |
| Etiquetas `<img>` | `48` | corta en 64 |
| Bloques `<style>` | `8` | 8 |
| CSS máximo | `48` KB | presupuesto del motor |
| Respuesta máxima | `960` KB | 1 MB |

### Imágenes

| Opción | Default | Efecto |
|---|---|---|
| Nivel | `Media` | Alto, calidad y presupuesto de bytes |
| Calidad JPEG | `0` | `0` usa la del nivel |
| Ancho máximo | `0` | `0` usa el viewport |
| Alto máximo | `0` | `0` usa el del nivel |
| Omitir menores a | `0` KB | No re-comprime imágenes chicas |
| Mantener PNG | `No` | Fuerza PNG en vez de JPEG |

Niveles (alto máximo, calidad, presupuesto):

| Nivel | Alto | JPEG | Bytes | Uso |
|---|---|---|---|---|
| Sin compresión | original | original | — | Fotos que deben verse perfectas |
| Baja | 380 | 90 | 220 KB | Calidad alta, poco ahorro |
| Media | 320 | 80 | 140 KB | Equilibrio recomendado |
| Alta | 256 | 70 | 90 KB | Ahorro fuerte |
| Máxima | 200 | 58 | 60 KB | 32 MB de RAM al límite |

Ejemplo medido en esta máquina con un JPEG de 1600×1200 (1196 KB):

```
off     700 KB  1600x1200   (solo bajó por el tope de 960 KB)
medium   25 KB   427x320
ultra     6 KB    267x200
```

Las imágenes que ya entran en el presupuesto pasan sin re-comprimirse, y
nunca se devuelve un archivo más grande que el original. Con transparencia
se usa PNG; sin transparencia, JPEG. WebP y AVIF se transcodifican.

### Texto

| Opción | Default | Efecto |
|---|---|---|
| Modo | `Latín-1 + emoji` | Convierte a lo que el render dibuja |
| Emoji como entidades | `Sí` | `&#128512;` → los 76 emoji de S2M |
| Quitar nav/aside/footer | `No` | Menos ruido en páginas grandes |

`Latín-1` convierte comillas curvas, guiones largos, puntos suspensivos y
símbolos a equivalentes ASCII/Latin-1, pliega acentos cuando hace falta y
deja `?` para lo que no existe en la fuente. Los emoji UTF-8 se convierten
en entidades numéricas que S2M reconoce y dibuja a color.

### Sigilo / anti-bot

| Opción | Default | Efecto |
|---|---|---|
| Perfil de navegador | `Chrome escritorio` | UA + `sec-ch-ua` + plataforma |
| User-Agent personalizado | vacío | Solo con perfil «Personalizado» |
| `Accept-Language` | `en-US,en;q=0.9` | Idioma declarado |
| Cadena de Referer | `Sí` | Envía el Referer de la página a sus recursos |
| Reintentar si 403/429 | `Sí` | Segundo intento con otro perfil |
| Dominios bloqueados | vacío | Lista separada por comas |

Qué hace el proxy para no parecer un bot:

1. Envía headers de navegador real: `User-Agent`, `Accept`,
   `Accept-Language`, `Accept-Encoding`, `Upgrade-Insecure-Requests`,
   `Sec-Fetch-Dest/Mode/Site/User` y `sec-ch-ua*`.
2. Recuerda la última página HTML por host y la usa como `Referer` de sus
   imágenes y CSS (los navegadores lo hacen; un proxy tonto no).
3. No agrega `Via`, `X-Forwarded-For` ni firmas propias.
4. Si el sitio responde 403/405/429/503, reintenta una vez con otro perfil
   (Firefox) antes de devolver el error. Queda registrado como `RETRY`.

Límites reales:

- **No cambia el IP.** Si el sitio bloquea el rango del proveedor o una
  VPN, el proxy no puede hacer nada; hay que cambiar de red o de salida.
- **No imita el fingerprint TLS de Chrome.** Python usa su propio stack
  TLS. La mayoría de los sitios no lo mira; Cloudflare sí puede.
- **Retos JavaScript** (Cloudflare «Verificando…») necesitan
  `JavaScript = Siempre` o no se resuelven.

El botón **Diagnóstico de red** prueba `example.com`, Wikipedia y
Cloudflare con los headers actuales y muestra estado, bytes y nota. Si
Wikipedia devuelve 403 pero el diagnóstico del navegador del PC da 200,
el problema es el IP o el firewall, no los headers.

### JavaScript

| Opción | Default | Efecto |
|---|---|---|
| Modo | `Automático` | `auto` renderiza todo HTML en Chromium real |
| Ruta del navegador | automático | Chromium, Chrome o Edge |
| Timeout | `25` s | Corte del render headless |
| Virtual time | `5000` ms | Tiempo simulado de la página |

### Caché y registro

| Opción | Default | Efecto |
|---|---|---|
| Caché | `32` MB | LRU de HTML e imágenes adaptadas |
| TTL | `180` s | Vida de una entrada |
| Líneas de log | `300` | Buffer visible en el panel |
| Silencioso | `No` | Oculta el log en consola |

**Vaciar caché** y **Limpiar log** actúan al instante.

### Restablecer de fábrica

El botón rojo vuelve a `DEFAULTS` (los valores de la tabla), guarda el
archivo y reinicia el proxy si estaba corriendo. No borra nada más.

## CLI

El panel guarda la misma configuración que acepta el CLI:

```sh
python3 proxy/s2m_proxy.py --config proxy/gui-settings.json
```

Flags principales:

```text
--bind IP              --port N              --discover-port N
--js off|auto|always   --ua PERFIL           --image-level NIVEL
--text-mode MODE       --block host1,host2   --strip-chrome
--no-retry             --no-referer          --insecure
--quiet                --selftest
```

## Verificación

```sh
python3 proxy/s2m_proxy.py --selftest
python3 proxy/s2m_proxy_gui.py --selftest
```

El primero prueba HTTP, TLS HTTPS, POST, cookies/redirect, destilado,
imágenes y UDP. El segundo prueba el panel, guardar ajustes, arrancar y
parar el proxy, entidades de emoji y el reset de fábrica.

## Compatibilidad con sitios modernos

El proxy aplica transformaciones generales antes de entregar la página:

- **Variables CSS (`var(--x)`)** se resuelven en el servidor. Si el sitio
  define un esquema oscuro (`prefers-color-scheme: dark`), esos valores ganan,
  porque el navegador de la PS2 usa una interfaz oscura.
- **Emoji sin soporte** en la fuente de la PS2 se convierten en etiquetas
  cortas (`🗺️` → `[mapa]`, `📲` → `[app]`, `📍` → `(o)`); los 76 emoji que
  S2M dibuja se envían como entidades.
- **JavaScript:** en modo `auto` el proxy renderiza **todo HTML** en un
  Chromium real vía CDP: navega, espera, ejecuta el JS del sitio y devuelve el
  DOM final. Antes de entregarlo **poda** los nodos que el navegador mantiene
  ocultos (`display:none`, tamaño ≤1 px, opacidad 0, menús fuera de pantalla),
  lo que elimina mega-menús y diálogos cerrados de sitios como GitHub.
- **Estilos calculados:** el navegador inyecta en cada elemento los valores
  computados de `border-radius`, `box-shadow`, `filter`, `gap`, columnas de
  grid y el ancho de los hijos de flex/grid. libcss no expone esas
  propiedades, así que viajan como `style` inline y el motor C las dibuja.
- **Iconos SVG:** los `<svg>` pequeños se rasterizan en el navegador a PNG y
  el proxy los sirve en `/__s2m/icon/<hash>.png`, de modo que `stb_image` los
  decodifica en la PS2.
- **Acciones:** los controles que solo funcionan con JS (botones con `onclick`,
  filas sin `href`) se publican al final de la página como enlaces o
  formularios hacia `http://<proxy>:8080/__s2m/click`. Al activarlos, el proxy
  reabre la página, restaura los campos enviados, hace un click real con
  `Input.dispatchMouseEvent` y devuelve la página resultante con sus nuevas
  acciones. Los enlaces llevan la **secuencia de clicks previos** (`p`), que el
  proxy reproduce antes del click nuevo; así se siguen flujos de varios pasos
  (Línea 98: partido → calle → intersección → arribos) y formularios JS (tapas
  de Clarín) sin ejecutar JavaScript en la PS2.
- **URLs UTF-8** se percent-encodean antes de hablar con el servidor, así
  `wiki/Tagma_(biología)` no rompe la petición.
- **Texto** se normaliza a Latin-1 + emoji para el render de la PS2.

## Problemas frecuentes

| Síntoma | Causa | Solución |
|---|---|---|
| El panel no abre | Puerto 8090 ocupado | `--port 8091` |
| «Address already in use» | Otro proxy en 8080 | Cambiar puerto en Avanzado |
| La PS2 no conecta | Firewall | Abrir 8080/TCP y 8081/UDP |
| La PS2 conecta pero no navega | Proxy mal configurado en la consola | `Proxy = auto` o IP manual |
| Wikipedia da 403 | IP bloqueado o headers | Probar Diagnóstico; cambiar red/VPN |
| Cloudflare no pasa | Reto JavaScript | `JavaScript = Siempre` |
| Imágenes no cambian | Falta Pillow | `pip install pillow` (opcional) |
| Página cortada | Límite de HTML | Subir HTML o activar «Quitar nav» |
| Todo lento con JS | Chromium headless | Volver a `Desactivado` |

## Seguridad

- El panel escucha **solo en loopback** y no tiene autenticación: no lo
  expongas a la LAN.
- El proxy escucha en `0.0.0.0:8080` por diseño, para la consola. En una
  red compartida, cualquiera puede usarlo; cambialo a la IP de tu PC si
  te molesta.
- `TLS inseguro` desactiva la verificación de certificados: usalo solo
  para depurar y volvé a `No`.
