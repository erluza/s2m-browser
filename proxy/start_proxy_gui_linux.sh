#!/usr/bin/env sh
# Start the S2M Proxy control panel (opens in the default browser).
set -eu
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

if ! command -v python3 >/dev/null 2>&1; then
    echo "Error: python3 is not installed."
    exit 1
fi

echo "Starting S2M Proxy panel..."
exec python3 "$DIR/s2m_proxy_gui.py" "$@"
