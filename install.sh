#!/bin/sh
#
# install.sh — pfSense-pkg-zapret2 one-shot installer
#
# Run as root on a pfSense box:
#   sh install.sh
#
# What it does:
#   1. Downloads zapret2 backend (dvtws2 + Lua files) from GitHub releases
#   2. Installs plugin files (GUI, rc.d, helpers)
#   3. Registers the Services → Zapret2 menu in pfSense config
#   4. Creates log file
#
# Requirements: pfSense 2.6+, FreeBSD amd64, curl, php
#

set -e

# Flags
FORCE=0
LOCAL_TARBALL=""
while [ $# -gt 0 ]; do
    case "$1" in
        --force|-f)   FORCE=1 ;;
        --tarball)    shift; LOCAL_TARBALL="$1" ;;
        --tarball=*)  LOCAL_TARBALL="${1#--tarball=}" ;;
    esac
    shift
done

ZAPRET2_VERSION="v1.0.9"
ZAPRET2_URL="https://github.com/bol-van/zapret2/releases/download/${ZAPRET2_VERSION}/zapret2-${ZAPRET2_VERSION}.tar.gz"

PLUGIN_DIR="$(cd "$(dirname "$0")"; pwd)"

info()    { printf '\033[0;32m[INFO]\033[0m  %s\n' "$*"; }
warn()    { printf '\033[1;33m[WARN]\033[0m  %s\n' "$*"; }
error()   { printf '\033[0;31m[ERROR]\033[0m %s\n' "$*" >&2; }
die()     { error "$*"; exit 1; }
section() { printf '\n=== %s ===\n' "$*"; }

# ---- Sanity checks ----
section "Checking environment"

[ "$(id -u)" = "0" ] || die "Must be run as root"

[ -f /etc/inc/config.inc ] || die "This does not look like a pfSense system (no /etc/inc/config.inc)"

ARCH=$(uname -m)
[ "$ARCH" = "amd64" ] || die "Only amd64 is supported (detected: $ARCH)"

which curl >/dev/null 2>&1 || die "curl not found"
which php  >/dev/null 2>&1 || die "php not found"

PFSENSE_VER=$(cat /etc/version 2>/dev/null || echo "unknown")
FREEBSD_VER=$(uname -r)
info "pfSense: $PFSENSE_VER | FreeBSD: $FREEBSD_VER | arch: $ARCH"

# ---- Download zapret2 backend ----
section "Installing zapret2 backend (${ZAPRET2_VERSION})"

TMPDIR=$(mktemp -d /tmp/zapret2-install.XXXXXX)
trap 'rm -rf "$TMPDIR"' EXIT

BACKEND_STAMP="/usr/local/share/zapret2/backend.version"
if [ -x /usr/local/bin/dvtws2 ]; then
    EXISTING_VER=$(/usr/local/bin/dvtws2 --version 2>/dev/null | head -1 || echo "unknown")
    STAMPED=$(cat "$BACKEND_STAMP" 2>/dev/null || echo "")
    info "dvtws2 already installed: $EXISTING_VER"
    if [ "$FORCE" -eq 0 ] && [ "$STAMPED" = "$ZAPRET2_VERSION" ]; then
        info "Backend ${ZAPRET2_VERSION} already installed (use --force to reinstall)"
        SKIP_BACKEND=1
    else
        info "Installing backend ${ZAPRET2_VERSION}"
    fi
fi

if [ -z "$LOCAL_TARBALL" ] && [ -f "$PLUGIN_DIR/vendor/zapret2-backend.tar.gz" ]; then
    LOCAL_TARBALL="$PLUGIN_DIR/vendor/zapret2-backend.tar.gz"
    info "Using bundled backend tarball"
fi

if [ -z "$SKIP_BACKEND" ]; then
    if [ -n "$LOCAL_TARBALL" ] && [ -f "$LOCAL_TARBALL" ]; then
        info "Using local tarball: $LOCAL_TARBALL"
        cp "$LOCAL_TARBALL" "$TMPDIR/zapret2.tar.gz"
    else
        info "Downloading ${ZAPRET2_URL} ..."
        curl -fsSL "$ZAPRET2_URL" -o "$TMPDIR/zapret2.tar.gz" || die "Download failed. Check internet connectivity on this machine."
    fi

    info "Extracting..."
    tar -xzf "$TMPDIR/zapret2.tar.gz" -C "$TMPDIR"

    # Find the extracted root directory (handles any version prefix)
    SRCDIR=$(find "$TMPDIR" -maxdepth 1 -mindepth 1 -type d | head -1)
    [ -d "$SRCDIR" ] || die "Could not find extracted directory in $TMPDIR"
    info "Extracted to: $SRCDIR"

    # Find dvtws2 binary anywhere under binaries/freebsd*/
    DVTWS2_BIN=$(find "$SRCDIR/binaries" -name "dvtws2" -type f 2>/dev/null | head -1)
    if [ -z "$DVTWS2_BIN" ]; then
        warn "Contents of binaries/:"
        ls "$SRCDIR/binaries/" 2>/dev/null || true
        die "dvtws2 binary not found in release tarball"
    fi
    info "Found dvtws2 at: $DVTWS2_BIN"
    install -m 0555 "$DVTWS2_BIN" /usr/local/bin/dvtws2
    info "dvtws2 installed: /usr/local/bin/dvtws2"

    # Install Lua files
    LUA_LIB=$(find "$SRCDIR" -name "zapret-lib.lua" -type f 2>/dev/null | head -1)
    LUA_ANTIDPI=$(find "$SRCDIR" -name "zapret-antidpi.lua" -type f 2>/dev/null | head -1)
    [ -f "$LUA_LIB" ]    || die "zapret-lib.lua not found in tarball"
    [ -f "$LUA_ANTIDPI" ] || die "zapret-antidpi.lua not found in tarball"
    mkdir -p /usr/local/etc/zapret2
    install -m 0644 "$LUA_LIB"    /usr/local/etc/zapret2/zapret-lib.lua
    install -m 0644 "$LUA_ANTIDPI" /usr/local/etc/zapret2/zapret-antidpi.lua
    LUA_AUTO=$(find "$SRCDIR" -name "zapret-auto.lua" -type f 2>/dev/null | head -1)
    if [ -f "$LUA_AUTO" ]; then
        install -m 0644 "$LUA_AUTO" /usr/local/etc/zapret2/zapret-auto.lua
    fi
    info "Lua files installed: /usr/local/etc/zapret2/"
    mkdir -p /usr/local/share/zapret2
    printf '%s\n' "$ZAPRET2_VERSION" > "$BACKEND_STAMP"
fi

# ---- Install plugin files ----
section "Installing pfSense-pkg-zapret2 plugin"

install -d /usr/local/www/zapret2
install -d /usr/local/pkg/zapret2/includes
install -d /usr/local/etc/zapret2
install -d /usr/local/share/zapret2

install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2.php" \
    /usr/local/www/zapret2/zapret2.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_tgproxy.php" \
    /usr/local/www/zapret2/zapret2_tgproxy.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_tgproxy_log.php" \
    /usr/local/www/zapret2/zapret2_tgproxy_log.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_tgproxy_diag.php" \
    /usr/local/www/zapret2/zapret2_tgproxy_diag.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_learned.php" \
    /usr/local/www/zapret2/zapret2_learned.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_log.php" \
    /usr/local/www/zapret2/zapret2_log.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_lists.php" \
    /usr/local/www/zapret2/zapret2_lists.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_steer.php" \
    /usr/local/www/zapret2/zapret2_steer.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_diag.php" \
    /usr/local/www/zapret2/zapret2_diag.php
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/zapret2/zapret2_order.php" \
    /usr/local/www/zapret2/zapret2_order.php
install -d /usr/local/www/widgets/include
install -d /usr/local/www/widgets/widgets
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/widgets/include/zapret2.inc" \
    /usr/local/www/widgets/include/zapret2.inc
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/widgets/widgets/zapret2.widget.php" \
    /usr/local/www/widgets/widgets/zapret2.widget.php
install -d /usr/local/www/shortcuts
install -m 0644 "$PLUGIN_DIR/files/usr/local/www/shortcuts/pkg_zapret2.inc" \
    /usr/local/www/shortcuts/pkg_zapret2.inc

install -m 0644 "$PLUGIN_DIR/files/usr/local/pkg/zapret2/includes/zapret2.inc" \
    /usr/local/pkg/zapret2/includes/zapret2.inc

install -m 0555 "$PLUGIN_DIR/files/usr/local/etc/rc.d/zapret2" \
    /usr/local/etc/rc.d/zapret2
install -m 0555 "$PLUGIN_DIR/files/usr/local/etc/rc.d/zapret2.sh" \
    /usr/local/etc/rc.d/zapret2.sh
install -m 0555 "$PLUGIN_DIR/files/usr/local/etc/rc.d/zapret2_tgproxy" \
    /usr/local/etc/rc.d/zapret2_tgproxy
install -m 0555 "$PLUGIN_DIR/files/usr/local/etc/rc.d/zapret2_tgproxy.sh" \
    /usr/local/etc/rc.d/zapret2_tgproxy.sh
install -d /usr/local/etc/newsyslog.conf.d
install -m 0644 "$PLUGIN_DIR/files/usr/local/etc/newsyslog.conf.d/zapret2.conf" \
    /usr/local/etc/newsyslog.conf.d/zapret2.conf
if [ -d /var/etc/newsyslog.conf.d ]; then
    install -m 0644 "$PLUGIN_DIR/files/usr/local/etc/newsyslog.conf.d/zapret2.conf" \
        /var/etc/newsyslog.conf.d/zapret2.conf
fi

install -m 0644 "$PLUGIN_DIR/files/usr/local/etc/zapret2/profiles.conf" \
    /usr/local/etc/zapret2/profiles.conf

install -m 0644 "$PLUGIN_DIR/files/usr/local/etc/zapret2/zapret-learn.lua" \
    /usr/local/etc/zapret2/zapret-learn.lua

install -d /usr/local/etc/zapret2/blobs /usr/local/etc/zapret2/lists
install -d /usr/local/share/zapret2/lists
cp -a "$PLUGIN_DIR/files/usr/local/etc/zapret2/blobs/." /usr/local/etc/zapret2/blobs/
cp -a "$PLUGIN_DIR/files/usr/local/etc/zapret2/lists/." /usr/local/share/zapret2/lists/
chmod 644 /usr/local/etc/zapret2/blobs/* /usr/local/share/zapret2/lists/*
# Live lists are edited in the GUI. A later install must not replace them.
for list_file in /usr/local/share/zapret2/lists/*; do
    list_name=$(basename "$list_file")
    if [ ! -f "/usr/local/etc/zapret2/lists/$list_name" ]; then
        cp "$list_file" "/usr/local/etc/zapret2/lists/$list_name"
        chmod 644 "/usr/local/etc/zapret2/lists/$list_name"
    fi
done

install -m 0555 "$PLUGIN_DIR/scripts/healthcheck.sh" \
    /usr/local/share/zapret2/healthcheck.sh

install -m 0555 "$PLUGIN_DIR/scripts/configtest.sh" \
    /usr/local/share/zapret2/configtest.sh
install -m 0555 "$PLUGIN_DIR/scripts/tgproxy-fetch.sh" \
    /usr/local/share/zapret2/tgproxy-fetch.sh
install -m 0555 "$PLUGIN_DIR/scripts/orch-strategies-fetch.sh" \
    /usr/local/share/zapret2/orch-strategies-fetch.sh
install -m 0555 "$PLUGIN_DIR/scripts/rotate-zapret2-log.sh" \
    /usr/local/share/zapret2/rotate-zapret2-log.sh
install -d /usr/local/etc/periodic/hourly
install -m 0555 "$PLUGIN_DIR/files/usr/local/etc/periodic/hourly/900.zapret2-logrotate" \
    /usr/local/etc/periodic/hourly/900.zapret2-logrotate
install -d /usr/local/etc/periodic/daily
install -m 0555 "$PLUGIN_DIR/files/usr/local/etc/periodic/daily/900.zapret2-lists" \
    /usr/local/etc/periodic/daily/900.zapret2-lists
install -m 0755 "$PLUGIN_DIR/files/usr/local/share/zapret2/tgproxy_run.py" \
    /usr/local/share/zapret2/tgproxy_run.py
install -d /usr/local/share/zapret2/pycompat
install -m 0644 "$PLUGIN_DIR/files/usr/local/share/zapret2/pycompat/tgcrypto.py" \
    /usr/local/share/zapret2/pycompat/tgcrypto.py

install -m 0644 "$PLUGIN_DIR/files/usr/local/share/zapret2/dpi-suite.json" \
    /usr/local/share/zapret2/dpi-suite.json

# Create log file
touch /var/log/zapret2.log
chmod 640 /var/log/zapret2.log

info "Plugin files installed"

# ---- Register in pfSense config ----
section "Registering with pfSense"

php -r "
require_once('/etc/inc/globals.inc');
require_once('/etc/inc/config.inc');
require_once('/etc/inc/functions.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');
global \$config;

if (!is_array(\$config['installedpackages'])) {
    \$config['installedpackages'] = [];
}
if (!is_array(\$config['installedpackages']['menu'])) {
    \$config['installedpackages']['menu'] = [];
}

\$changed = false;
\$found = false;
foreach (\$config['installedpackages']['menu'] as \$m) {
    if ((\$m['name'] ?? '') === 'Zapret2') { \$found = true; break; }
}
if (!\$found) {
    \$config['installedpackages']['menu'][] = [
        'name'        => 'Zapret2',
        'tooltiptext' => 'Configure Zapret2 DPI bypass',
        'section'     => 'Services',
        'url'         => '/zapret2/zapret2.php',
    ];
    echo 'Zapret2 menu registered' . PHP_EOL;
    \$changed = true;
} else {
    echo 'Zapret2 menu already registered' . PHP_EOL;
}
\$foundTg = false;
foreach (\$config['installedpackages']['menu'] as \$m) {
    if ((\$m['name'] ?? '') === 'Telegram Proxy') { \$foundTg = true; break; }
}
if (!\$foundTg) {
    \$config['installedpackages']['menu'][] = [
        'name'        => 'Telegram Proxy',
        'tooltiptext' => 'Local MTProxy for Telegram',
        'section'     => 'Services',
        'url'         => '/zapret2/zapret2_tgproxy.php',
    ];
    echo 'Telegram Proxy menu registered' . PHP_EOL;
    \$changed = true;
} else {
    echo 'Telegram Proxy menu already registered' . PHP_EOL;
}
if (!empty(\$changed)) {
    write_config('Zapret2: register menu');
}
zapret2_install();
echo 'Install hook done' . PHP_EOL;
" || warn "pfSense registration failed (may be OK if running outside pfSense)"

# ---- Validation ----
section "Validating installation"

sh /usr/local/share/zapret2/configtest.sh

echo ""
info "Installation complete!"
info "Open your browser: Services → Zapret2"
info "Or directly: https://<pfsense-ip>/zapret2/zapret2.php"
