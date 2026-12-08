# S2M Proxy

Proxy HTTP/HTTPS adaptativo para PS2, sin dependencias.

```sh
# Panel (recomendado): abre una interfaz local en el navegador
./start_proxy_gui_linux.sh          # Linux
start_proxy_gui_windows.bat         # Windows

# CLI
python3 s2m_proxy.py --port 8080
```

- Panel en `http://127.0.0.1:8090`: iniciar/detener, IP para la PS2,
  compresión de imágenes por niveles, sigilo anti-bot, límites de PS2,
  texto Latin-1/emoji, caché y diagnóstico de red.
- Proxy en `0.0.0.0:8080` (TCP) y descubrimiento UDP `8081`.
- Ajustes en `gui-settings.json` (ignorado por git); «Restablecer de
  fábrica» vuelve a los valores por defecto.

Documentación completa: [`../docs/PROXY.md`](../docs/PROXY.md).

Pruebas:

```sh
python3 s2m_proxy.py --selftest
python3 s2m_proxy_gui.py --selftest
```
