# Auditoría de KM310/ps2browser

Repositorio: https://github.com/KM310/ps2browser (MIT, 2025-2026).

## Qué es

Un navegador para **PS2 Linux Kit** (no ps2sdk), ejecutado como proceso
Linux en la consola. Usa un renderer de terminal, no framebuffer.

- `html_parser.c`: ~100 líneas, tokenizer plano con `realloc` por nodo.
- `http.c`: HTTP/1.0 GET, sin TLS.
- `js_vm.c`: 74 líneas; `js_run_placeholder` solo imprime el código.
  No hay intérprete.
- `render.c`: 33 líneas; salida de texto a terminal.
- `main.c`: 131 líneas; host/path por argumentos.

## Qué se absorbió

- La confirmación de que un cliente HTTP + parser mínimo entra en PS2.
- Sus páginas de prueba como referencia de casos HTML simples.
- Nada de código: el target (Linux Kit) y el renderer no aplican a un ELF
  ps2sdk con GS. Nuestro parser, layout, imágenes y chrome ya son más
  completos.

## Qué no se absorbió

- El "JS VM" no ejecuta JavaScript.
- El renderer de terminal no puede dibujar el chrome ni imágenes.
- HTTP/1.0 sin TLS no alcanza la web actual; S2M ya usa HTTP/1.1 con
  timeouts, chunked, DNS y proxy.

## Conclusión

Se revisó completo. No hubo código reutilizable para el motor; sí la
validación de la idea y material de pruebas. S2M sigue siendo clean-room
y MIT.
