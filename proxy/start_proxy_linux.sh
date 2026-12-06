#!/usr/bin/env sh
set -eu

DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

if ! command -v python3 >/dev/null 2>&1; then
    echo "Error: python3 is not installed."
    exit 1
fi

echo "Starting S2M Smart Proxy (Linux)..."
echo "If your PS2 cannot reach this PC on LAN, open TCP 8080 and UDP 8081 in your firewall:"
echo "  sudo ufw allow 8080/tcp && sudo ufw allow 8081/udp"
exec python3 "$DIR/s2m_proxy.py" "$@"
