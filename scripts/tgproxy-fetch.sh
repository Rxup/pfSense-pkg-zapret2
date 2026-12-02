#!/bin/sh
#
# Download the ZapretGUI Telegram proxy (headless module) onto the router.
# The Qt UI is not copied. Sources are not vendored into this package.
#
# Upstream: https://cwdnvtsqdc.zapret.moe/zapretdiscordyoutube/zapretgui
#           src/telegram_proxy
#
# --force reclones the current tip even when sources are already installed.
#

set -eu

DEST="/usr/local/share/zapret2/tgproxy-src"
MARK="${DEST}/telegram_proxy/wss_proxy.py"
REPO="https://cwdnvtsqdc.zapret.moe/zapretdiscordyoutube/zapretgui.git"
FORCE=0

if [ "${1:-}" = "--force" ]; then
    FORCE=1
fi

copy_tree() {
    src="$1"
    rm -rf "${DEST}/telegram_proxy"
    mkdir -p "$DEST"
    cp -a "$src" "${DEST}/telegram_proxy"
    rm -rf "${DEST}/telegram_proxy/ui"
    find "${DEST}/telegram_proxy" -type d -name '__pycache__' -exec rm -rf {} + 2>/dev/null || true
}

write_rev() {
    kind="$1"
    commit="$2"
    when=$(date -u +%Y-%m-%dT%H:%M:%SZ)
    tmp="${DEST}/REVISION.tmp"
    printf 'commit %s\ndate %s\nsource %s\n' "$commit" "$when" "$kind" > "$tmp"
    mv "$tmp" "${DEST}/REVISION"
}

if [ "$FORCE" -eq 0 ] && [ -f "$MARK" ]; then
    exit 0
fi

if [ "$FORCE" -eq 0 ] && [ -f /tmp/zapretgui/src/telegram_proxy/wss_proxy.py ]; then
    copy_tree /tmp/zapretgui/src/telegram_proxy
    write_rev local local
    exit 0
fi

TMP=$(mktemp -d /tmp/tgproxy-src.XXXXXX)
cleanup() { rm -rf "$TMP"; }
trap cleanup EXIT

GIT_SSL_NO_VERIFY=1 git clone --depth 1 --filter=blob:none --sparse "$REPO" "$TMP/repo"
cd "$TMP/repo"
git sparse-checkout set src/telegram_proxy
sha=$(git rev-parse HEAD)
copy_tree "$TMP/repo/src/telegram_proxy"

if [ ! -f "$MARK" ]; then
    echo "Telegram proxy sources were not installed" >&2
    exit 1
fi

write_rev git "$sha"
