# UC Browser Java 9.4.1 — referencia de diseño

Artefacto: `/home/user/Descargas/uc_browser_java_160302.jar`
SHA-256: `a60b7198ce9e03a5f72ea4d8871cf6c0f9e1f7236a14a630e779a9938443f9a1`

No se conserva copia del bytecode descompilado: este documento registra
hechos observados, no código. La reimplementación para PS2 debe ser
clean-room (comportamiento, no código).

## 1. Qué es

- JAR de 458 KB, 63 clases, 976.804 bytes de bytecode, 20 PNG.
- Manifest: MIDP-2.0, CLDC-1.0, `MIDlet-Version: 9.4.1`, vendor UC Mobile.
- El nombre del archivo sugiere build 2016-03-02.
- Sin código nativo, sin motor JavaScript, sin criptografía propia.
- Endpoints U2 (`uc6.ucweb.com:80`, `ucus.ucweb.com`) y cabecera
  `UCWEB/2.0 ... U2/1.0.0` muertos como servicio; el valor es el diseño.

CLDC-1.0 no tiene coma flotante: todo el layout es aritmética entera.
Eso no es una limitación del artefacto, es una prueba de que el motor
completo cabe sin FPU.

## 2. Pipeline

```
HTTP (bb) -> stream U2 (aw) -> store de recursos (bc/ak)
          -> lector de charset (ae) -> parser HTML/WML (e)
          -> CSS (k, v) -> documento (aj/ah)
          -> vista/layout (h, ab) -> Graphics MIDP
```

- `bb`: cliente HTTP, cookies, redirecciones, gzip, POST/multipart,
  `Range: bytes=0-300000` en la primera descarga.
- `aw`: parser del stream U2 por opcodes.
- `ae`: detección de charset y lectura por buffers (UTF-8, UTF-16,
  Latin-1, GBK).
- `e`: tokenizer y constructor de árbol tolerante.
- `k`: parser CSS (selectores de tipo/clase/id/descendiente/hijo/
  atributo, `@media`, `@import`); `v`: aplicación de propiedades y
  hoja de estilo por defecto.
- `ah`/`aj`: nodo y documento; serialización binaria "uc" v3 para el
  historial (back/forward cache).
- `ab`: utilidades de texto: medida, wrap, cache de anchos, dibujo.

## 3. Protocolo U2 observado

Request:

- `User-Agent: UCWEB/2.0 (Java; U; MIDP-2.0; <device>; <locale>) U2/1.0.0 UCBrowser/9.4.1 U2/1.0.0 Mobile`
- `X-UCBrowser-Device: pf(Java);la(..);re(U2/1.0.0);dv(..);pr(UCBrowser/9.4.1);ov(MIDP-2.0);pi(ANCHOxALTO);ss(ANCHOxALTO);up(U2/1.0.0);er(U);bt(..);pm(..);bv(0);nm(..);im(0|1);sr(0);nt(..)`
- `Accept-Encoding: gzip;q=1.0,identity;q=0.8`
- `X-Online-Host` cuando habla a través de un gateway WAP (`10.0.0.172`).

La cabecera de dispositivo es lo importante: el cliente declara pantalla,
memoria, imágenes on/off, red y plataforma; el servidor adapta la página.
Es el antecedente directo de la negociación que necesita el proxy del PS2.

Response: stream de frames, entero de 32 bits + longitud + UTF + payload.

| Opcode | Uso observado |
|---|---|
| 20008 / 20011 / 20012 | documento principal; tipo `media:wml` o `media:xhtml` |
| 10010–10015 | subrecursos (imágenes, CSS, `ext:favicon`), keyed por URL |
| 40001 | stream anidado / redirección (inferido) |
| 50001 | bloque de configuración del servidor (inferido) |
| -1 | fin |

Presupuesto de memoria del propio cliente:

- 128 KB de base para arrancar un stream (`WebClient.a.b(131072)`).
- Por recurso: `2 * tamaño + 64 KB`.
- Si no entra: se saltea el recurso y el stream sigue; nunca aborta la página.

## 4. Modelo de documento

- Átomos de bytes con significado por primer byte (texto, nodo, control).
- Árbol de nodos `ah` con padre, hijos y atributos; el documento `aj`
  guarda el árbol, el historial y los recursos.
- Serialización versionada ("uc", v3) para restaurar la página al volver
  atrás sin re-descargar.
- Esto es un DOM-lite de bajo costo, no un DOM de navegador de escritorio.

## 5. Layout y texto

Hoja de estilo por defecto (~15 reglas):

```
body {line-height:1.2}
p {margin:5px 0}
del {text-decoration:line-through}
u {text-decoration:underline}
b,strong,h1..h6 {font-weight:bold}
big {font-size:large}
small {font-size:small}
input[type=button] {width:auto}
h1,h2 {font-size:large}
h3,h4 {font-size:medium}
h5,h6 {font-size:small}
hr {width:100%}
td {background:inherit;display:table-cell}
input,select,textarea {margin:2px 1px}
```

- Fuentes del dispositivo (MIDP), nunca fuentes embebidas.
- Cache de anchos por fuente: 96 bytes para ASCII imprimible; ancho CJK
  constante; el bounding box del glifo se mide rasterizando una vez.
- Wrap: se acumula ancho hasta el límite; se corta en el último espacio;
  si la palabra no entra, corte duro. Exactamente el algoritmo que
  necesita un renderizador de texto en C.
- Tamaños, márgenes y alturas en enteros; sin floats.

## 6. Memoria

`a.java` decide si una operación entra comparando `freeMemory()` tras un
`System.gc()`, y considera "cómodo" cualquier heap con más de 4 MB libres.
El motor vive en el orden de 1–3 MB de heap más los recursos de la página.

## 7. Lo que no tiene

- Intérprete JS: el contenido de `<script>` se descarta (`v.java`).
  `javascript:` solo aparece como esquema de URL.
- HTTP/2, WebSocket, fuentes web, video, canvas.
- Criptografía: TLS lo pone la plataforma (MIDP), no el JAR.
- Imágenes: las decodifica la plataforma, el servidor las transcodifica.

## 8. Lectura para PS2

1. Un motor de texto completo y usable cabe en ~1 MB de código y ~2 MB
   de heap; el presupuesto de 32 MB es 10–30x el original.
2. La web "moderna" de la era UC se servía sin JS gracias al proxy. La
   web actual con SPAs se resuelve igual: el proxy ejecuta y el cliente
   dibuja un display list.
3. Las decisiones que hay que copiar son las de memoria: arena por
   navegación, átomos internados, cache de anchos de 96 bytes, saltear
   recursos que no entran, stream por frames.
4. Las que no hay que copiar: el protocolo concreto (servicio muerto),
   el bytecode propietario y la estética J2ME.
