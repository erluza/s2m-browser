# Licencias y absorción de NetSurf

Estado: **revisión en curso** (4 de diciembre de 2026). Este documento
describe la situación actual y las consecuencias de cambiarla; no es
asesoramiento legal.

## Situación actual

- El código propio de S2M Browser se distribuye bajo **MIT**
  (`LICENSE`).
- Las bibliotecas de NetSurf ya integradas son **MIT**:
  - `libhubbub` (parser HTML5),
  - `libcss` (motor CSS),
  - `libparserutils`,
  - `libwapcaplet`.
- `stb_image` es de dominio público / MIT.
- Las fuentes Noto están bajo **SIL Open Font License 1.1**
  (`assets/OFL.txt`).
- `ps2sdk` y `gsKit` conservan sus licencias propias
  (`assets/PS2SDK-LICENSE.txt`).

## Cambio potencial

La licencia del proyecto puede cambiar para permitir absorber **NetSurf
completo o en partes**, incluidas las partes que hoy no se usan.

Hecho relevante: el núcleo del navegador NetSurf (layout, render,
content handlers, árbol de navegación) es **GPLv2**. Las bibliotecas
sueltas que ya usamos son MIT, pero el layout GPL no lo es.

Consecuencia práctica:

- Mientras el proyecto sea MIT, se puede seguir usando lo que ya está
  (Hubbub, libcss, libparserutils, libwapcaplet).
- Si se copia o enlaza código **GPLv2** de NetSurf, el binario combinado
  que se distribuya debe cumplir **GPLv2** (o una licencia compatible más
  permisiva sólo si el titular lo autoriza, que no es el caso).
- Eso obliga a publicar el código fuente correspondiente y a mantener
  los avisos de copyright de NetSurf.

## Regla de trabajo

1. **No importar código GPL** de NetSurf hasta que la decisión de
   licencia esté tomada y `LICENSE` se haya actualizado.
2. Se permite estudiar, reimplementar y absorber ideas libremente; el
   código MIT existente no tiene ese problema.
3. Cuando se decida el cambio:
   - actualizar `LICENSE` (GPLv2 o GPLv2+),
   - actualizar `NOTICES.md` con los copyrights de NetSurf,
   - revisar README y cabeceras,
   - conservar la trazabilidad de qué archivos vienen de NetSurf.
4. La licencia **no** se cambia por accidente en un commit de features:
   es un cambio separado y explícito.

## Qué se puede tomar

- **Parcial:** una función, un algoritmo, una tabla, un handler.
- **Total:** el motor de layout/render de NetSurf como base.

En ambos casos, si el código es GPLv2, la distribución combinada pasa a
GPLv2. Los archivos MIT de NetSurf pueden seguir citándose como MIT.

## Pendiente

- Decidir licencia final (MIT vs GPLv2+).
- Si se elige GPLv2+, planificar la migración de avisos y la publicación
  de fuentes.
- Auditar `third_party/` y `assets/` antes de distribuir binarios.
