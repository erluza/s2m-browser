# Pruebas

## Host

```sh
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host -j
./build/host/s2m-tests
```

Previews deterministas:

```sh
./build/host/s2m-host --ui start --ppm /tmp/start.ppm
./build/host/s2m-host --ui options --ppm /tmp/options.ppm
./build/host/s2m-host --hull --ppm /tmp/page.ppm corpus/index.html
```

## PS2

```sh
export PS2DEV=$HOME/ps2dev
export PS2SDK=$PS2DEV/ps2sdk
export GSKIT=$PS2DEV/gsKit
export PATH=$PS2DEV/ee/bin:$PS2DEV/bin:$PATH
make -f Makefile.ps2 -j
```

PCSX2 con `EthApi = Sockets`, `[USB1] Type = hidkbd` para teclado USB
y `[USB2] Type = hidmouse` para mouse. Para probar sólo con pad, USB1/USB2
en `None` y mapear `[Pad1]` a teclas.

### Capturas

F8 guarda un PNG nativo del GS en la carpeta de capturas de PCSX2. Si F8
no responde, el **menú de PCSX2** está abierto (Escape lo abre); hacer clic
en "Reanudar juego". No usar Escape para cerrar VK/opciones durante las
pruebas: cerrar con Círculo o con el botón de la UI.

### Entrada sintética

PCSX2 no ve un `KeyPress`/`KeyRelease` instantáneo. Para el pad, mantener
la tecla 0.8-1.0 s y esperar otro segundo entre pulsaciones; con menos,
varias pulsaciones se funden en una. Para el teclado USB, 0.1-0.2 s
alcanza. Ejemplo XTest:

```python
xtest.fake_input(d, X.KeyPress, code); d.sync(); time.sleep(0.9)
xtest.fake_input(d, X.KeyRelease, code); d.sync(); time.sleep(1.0)
```

## Casos

### 1. VK sólo con pad

1. USB1/USB2 = None; Pad1 Down = `Keyboard/K`, Cross = `Keyboard/Z`.
2. Arrancar, clic en la ventana, L2 para enfocar la omnibox.
3. Mover con el D-pad hasta cada letra de `example.com`; Cruz para
   escribir.
4. Triángulo (o la tecla Enter del VK) para enviar.
5. Verificar que la página Example Domain carga.

Resultado: `example.com` escrito y cargado; ver `docs/screenshot-vk.png`.

### 2. VK en campos de opciones

1. Ctrl+O, bajar a Home URL, Cruz.
2. Verificar la barra de vista previa con `http://info.cern.ch/`.
3. Escribir con teclado USB o pad; Enter guarda.
4. Repetir en Proxy.

Resultado: el VK se abre en ambos campos y el texto se ve en la barra de
vista previa.

### 3. Barra superior y rueda

1. Abrir el menú con Ctrl+M o clic en el botón de tres puntos.
2. Verificar los 10 ítems; bajar con D-pad y activar About con Cruz.
3. En una página, mover el stick derecho arriba/abajo: el contenido
   debe scrollear. En History/Bookmarks debe mover la selección.

Resultado: `docs/screenshot-menu.png`; en PS2 el scroll pasó de 0 a 240.

### 3b. VK: fila de acciones

1. Abrir el VK en la omnibox.
2. Escribir una letra en la grilla.
3. Bajar hasta la fila de acciones; verificar que Shift, Space, Del,
   Enter y Close se pueden seleccionar con el D-pad.
4. En Space, Cruz inserta un espacio; en Enter, envía.

Resultado: la fila del espacio ya no queda inalcanzable.

### 4. HTML5 con Hubbub

1. `./build/host/s2m-host --hull --ppm h5.ppm corpus/html5-test.html`
2. Verificar `<p>` implícitos, dos celdas de tabla, `&copy;`, emoji
   numérico y la etiqueta personalizada `<my-box>` con CSS.
3. Repetir en PS2 abriendo una página generada por el proxy o el index.

Resultado: `docs/screenshot-html5.png`; test en `s2m-tests`.

### 5. Guestbook y formularios

Verificación por defecto, sin emulador:

```sh
python3 tests/post_echo.py --port 8002 &
./build/host/s2m-host --post 'handle=test&message=hola' \
  http://127.0.0.1:8002/cgi-bin/guestbook --print
```

Debe imprimir `http: 200` y el texto `POST:handle=test&message=hola`.

Verificación opcional en consola (sólo manual; publica un mensaje real):

1. Abrir `http://theoldnet.com/cgi-bin/guestbook`.
2. Verificar fondo de estrellas, tabla blanca, logo, campos y botones.
3. Tab o R3 al campo `handle`; escribir; Tab al textarea; escribir.
4. Enter/Cruz en `Sign Guestbook`: se envía un **POST real** y se carga la
   respuesta del servidor.
5. Comprobar que no aparece ningún modal de demo.

No usar el paso 4 en pruebas automáticas: escribe en un guestbook real.

Resultado: `POST:...` en host; capturas `docs/screenshot-guestbook*.png`
(las de 0.6.0 muestran el modal que ya no existe).

### 6. Anti-congelado

1. Abrir `http://theoldnet.com` (portada con 186 imágenes).
2. La consola debe mostrar el modal "Cannot load this site / Not enough
   PS2 memory..." en vez de congelarse.
3. Cerrar con D-pad, mouse o Enter; la app vuelve a la start page.

Resultado: `docs/screenshot-memory.png`.

### 7. Formularios GET y botones

1. Ctrl+L, abrir `http://theoldnet.com/lite`.
2. Verificar que el select muestra `1996` (el `selected` del HTML) y la
   flecha `v`.
3. Tab hasta `Go` y Enter (o Enter directamente en el campo `url`):
   la URL debe ser
   `http://theoldnet.com/get?url=nintendo.com&year=1996&scripts=false&decode=false`
   y debe cargar la página de Nintendo.
4. Volver y Tab hasta `Search Archives`, Enter: debe pedir
   `/find?query=the`. Si supera el límite, aparece el modal de página
   grande, nunca el de guestbook.
5. `Search Oldavista` debe avisar que el formulario necesita HTTPS.
6. Confirmar que ningún botón de `/lite` abre un modal de demo.

Resultado: `docs/screenshot-lite.png` y
`docs/screenshot-lite-result.png`.

### 8. Enlaces de imagen

1. Abrir el guestbook.
2. Tab hasta el primer enlace (PREV) o hacer clic sobre la imagen.
3. Enter/Cruz: debe navegar a `/guestbook?page=0`.
4. NEXT debe navegar a `/guestbook?page=1`.

Resultado: la barra de estado muestra `/guestbook?page=0` y la URL
cambia; el hitbox cubre la imagen completa.

### 9. Mouse independiente del render

1. Abrir el guestbook y mover el stick izquierdo.
2. El cursor debe moverse de inmediato sin que la página se vuelva a
   maquetar (no hay parpadeo ni cambio de contenido).
3. Al detenerse sobre un enlace, el hover aparece después de ~0,2 s.
4. Con el stick derecho, el scroll sigue re-renderizando la página
   (comportamiento esperado).

Resultado: en la misma página, el cursor recorre ~130 px en 0,5 s;
antes del cambio sólo avanzaba ~30 px en ese tiempo.

### 10. CSS embebido y externo

1. `./build/host/s2m-host --hull --ppm css.ppm corpus/css-test.html`
2. Verificar h1 rojo centrado, párrafo azul/negrita, nota verde/itálica,
   enlace verde y el párrafo `.hidden` ausente.
3. `./build/host/s2m-host --hull --ppm ext.ppm corpus/css-external.html`
4. Verificar que `style.css` se cargue por `<link>` y pinte el h1 naranja
   centrado y el párrafo verde/negrita.
5. En PS2: abrir `s2m://index`; el h1 debe verse rojo y centrado, el h2
   amarillo y el párrafo intro azul/negrita.

Resultado: `docs/screenshot-css.png`.

### 11. Mouse virtual

Requiere un pad analógico real o un gamepad SDL; con un pad mapeado a
teclado las flechas analógicas no se mueven. Se validó con un gamepad
virtual uinput (Xbox 360) y PCSX2: stick izquierdo movió el cursor y A
(haciendo de Cruz) abrió la omnibox. El pad físico queda pendiente.

1. Mover el stick izquierdo: aparece el cursor y el estado "Virtual mouse".
2. Apuntar a un enlace o a una tecla del VK.
3. Cruz: click izquierdo.
4. Presionar D-pad u otro botón: sale del modo y ejecuta su acción normal.

El click del mouse virtual se validó sobre el botón "Sign Guestbook" y el
modal. El mouse USB real usa `ps2mouse.irx`; PCSX2 no enumeró su HID
mouse en este entorno, así que la prueba en hardware queda pendiente.

### 12. Pestañas

1. Ctrl+T: aparece una segunda pestaña.
2. Ctrl+L, escribir `example.com`, Enter.
3. Verificar dos títulos: "New Tab" y "Example Domai...".
4. Ctrl+W: vuelve a la primera pestaña con su estado.

Resultado: `docs/screenshot-tabs.png`.

### 13. Cookies y redirects

1. Ctrl+L, escribir `http://httpbin.org/cookies/set?s2m=on`, Enter.
2. Esperar el 302 a `/cookies`.
3. Verificar `{ "cookies": { "s2m": "on" } }`.

Resultado: `docs/screenshot-cookies.png`.

### 14. Aspecto

1. Ctrl+O, Aspect, Cruz: pasa a 4:3.
2. Verificar barras negras de 40 px y layout de 640.
3. Cruz de nuevo: vuelve a 16:9.

Resultado: `docs/screenshot-43.png`.

### 15. Emoji

1. Ctrl+L, `s2m://index`, Enter.
2. Verificar el título del tab con 🎮, el H1 y la línea de emoji.

Resultado: `docs/screenshot-emoji.png`.

### 16. Proxy JS

```sh
python3 proxy/s2m_proxy.py --selftest
```

Resultado esperado: `selftest OK: Chromium executed JS`.

## Limitaciones de la prueba

- La NAT de PCSX2 no siempre alcanza la LAN del host; un servidor local en
  `192.168.x.x` puede no ser visible desde el juego.
- El mouse USB no se validó con hardware físico.
- La persistencia en `mass:`/`mc0:` no se validó con hardware físico; en
  PCSX2 se usa `host:`.
- El CSS externo en PS2 usa el mismo loader que las imágenes; se validó
  el camino host con `file://`. Falta una URL HTTP externa controlada
  desde PCSX2 por la limitación de NAT.
