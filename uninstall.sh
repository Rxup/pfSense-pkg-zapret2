#!/bin/sh
#
# uninstall.sh — pfSense-pkg-zapret2 uninstaller
#
# Run as root on a pfSense box:
#   sh uninstall.sh
#
# What it does:
#   1. Stops the zapret2 service
#   2. Removes plugin files (GUI, rc.d, helpers)
#   3. Unregisters the Services → Zapret2 menu from pfSense config
#   4. Optionally removes the zapret2 backend (dvtws2 + Lua files)
#
# The zapret2 backend is NOT removed by default.
# Use --remove-backend to also remove dvtws2 and Lua files.
#

set -e

REMOVE_BACKEND=0
for arg in "$@"; do
    case "$arg" in
        --remove-backend) REMOVE_BACKEND=1 ;;
    esac
done

info()    { printf '\033[0;32m[INFO]\033[0m  %s\n' "$*"; }
warn()    { printf '\033[1;33m[WARN]\033[0m  %s\n' "$*"; }
section() { printf '\n=== %s ===\n' "$*"; }

[ "$(id -u)" = "0" ] || { echo "Must be run as root"; exit 1; }

# ---- Stop service ----
section "Stopping zapret2 service"

if [ -f /var/run/zapret2.pid ]; then
    PID=$(cat /var/run/zapret2.pid)
    if kill -0 "$PID" 2>/dev/null; then
        kill "$PID" 2>/dev/null && info "Stopped dvtws2 (pid $PID)" || warn "Could not stop pid $PID"
    fi
    rm -f /var/run/zapret2.pid
else
    info "Service not running"
fi

# Remove IPFW divert rule if present
if ipfw list 2>/dev/null | grep -q "divert"; then
    ipfw delete 100 2>/dev/null && info "IPFW divert rule removed" || warn "Could not remove IPFW rule 100"
fi

if [ -f /var/run/zapret2-tgproxy.pid ]; then
    TPID=$(cat /var/run/zapret2-tgproxy.pid)
    if kill -0 "$TPID" 2>/dev/null; then
        kill "$TPID" 2>/dev/null && info "Stopped Telegram proxy (pid $TPID)" || warn "Could not stop Telegram proxy pid $TPID"
    fi
    rm -f /var/run/zapret2-tgproxy.pid
fi

# Disable on boot
RC_CONF=/etc/rc.conf.local
if [ -f "$RC_CONF" ] && grep -q "zapret2_enable" "$RC_CONF"; then
    sed -i '' '/zapret2_enable/d' "$RC_CONF"
    info "Removed zapret2_enable from $RC_CONF"
fi
if [ -f "$RC_CONF" ] && grep -q "zapret2_tgproxy_enable" "$RC_CONF"; then
    sed -i '' '/zapret2_tgproxy_enable/d' "$RC_CONF"
    info "Removed zapret2_tgproxy_enable from $RC_CONF"
fi

# Drop the floating rule, alias, WARP tunnel, and account while the helper still exists.
section "Removing Steer routes"
php -r '
require_once("/etc/inc/globals.inc");
require_once("/etc/inc/config.inc");
require_once("/etc/inc/functions.inc");
require_once("/usr/local/pkg/zapret2/includes/zapret2.inc");
if (function_exists("zapret2_steer_deinstall")) {
    zapret2_steer_deinstall(true);
    echo "Steer removed" . PHP_EOL;
}
' || warn "Steer cleanup failed (may be OK outside pfSense)"

# ---- Remove plugin files ----
section "Removing plugin files"

rm -f /usr/local/www/zapret2/zapret2.php
rm -f /usr/local/www/zapret2/zapret2_tgproxy.php
rm -f /usr/local/www/zapret2/zapret2_tgproxy_log.php
rm -f /usr/local/www/zapret2/zapret2_tgproxy_diag.php
rm -f /usr/local/www/zapret2/zapret2_learned.php
rm -f /usr/local/www/zapret2/zapret2_log.php
rm -f /usr/local/www/zapret2/zapret2_lists.php
rm -f /usr/local/www/zapret2/zapret2_steer.php
rm -f /usr/local/www/zapret2/zapret2_diag.php
rm -f /usr/local/www/zapret2/zapret2_order.php
rm -f /usr/local/www/widgets/include/zapret2.inc
rm -f /usr/local/www/widgets/widgets/zapret2.widget.php
rm -f /usr/local/www/shortcuts/pkg_zapret2.inc
rmdir /usr/local/www/zapret2 2>/dev/null && true

rm -f /usr/local/pkg/zapret2/includes/zapret2.inc
rmdir /usr/local/pkg/zapret2/includes 2>/dev/null && true
rmdir /usr/local/pkg/zapret2 2>/dev/null && true

rm -f /usr/local/etc/rc.d/zapret2
rm -f /usr/local/etc/rc.d/zapret2.sh
rm -f /usr/local/etc/rc.d/zapret2_tgproxy
rm -f /usr/local/etc/rc.d/zapret2_tgproxy.sh
rm -f /usr/local/etc/newsyslog.conf.d/zapret2.conf
rm -f /var/etc/newsyslog.conf.d/zapret2.conf

rm -f /usr/local/share/zapret2/healthcheck.sh
rm -f /usr/local/share/zapret2/configtest.sh
rm -f /usr/local/share/zapret2/tgproxy-fetch.sh
rm -f /usr/local/share/zapret2/orch-strategies-fetch.sh
rm -f /usr/local/etc/zapret2/state/orch-strategies.txt
rm -f /usr/local/etc/zapret2/state/orch-strategies.rev
rm -f /usr/local/share/zapret2/rotate-zapret2-log.sh
rm -f /usr/local/etc/periodic/hourly/900.zapret2-logrotate
rm -f /usr/local/etc/periodic/daily/900.zapret2-lists
rm -rf /usr/local/share/zapret2/lists
rm -f /usr/local/share/zapret2/tgproxy_run.py
rm -f /usr/local/share/zapret2/pycompat/tgcrypto.py
rmdir /usr/local/share/zapret2/pycompat 2>/dev/null && true
rm -rf /usr/local/share/zapret2/tgproxy-src
rm -f /usr/local/etc/zapret2/tgproxy.secret
rm -f /usr/local/etc/zapret2/tgproxy.json
rm -f /usr/local/etc/zapret2/tgproxy.port
rm -f /var/log/zapret2-steer.log \
    /var/log/zapret2-steer.log.bak.* \
    /var/log/zapret2-steer.log.[0-9] \
    /var/log/zapret2-steer.log.[0-9].gz \
    /var/log/zapret2-steer.log.[0-9].bz2
rm -f /var/log/zapret2-tgproxy.log \
    /var/log/zapret2-tgproxy.log.bak.* \
    /var/log/zapret2-tgproxy.log.[0-9] \
    /var/log/zapret2-tgproxy.log.[0-9].gz \
    /var/log/zapret2-tgproxy.log.[0-9].bz2
rmdir /usr/local/share/zapret2 2>/dev/null && true

rm -f /var/log/zapret2.log \
    /var/log/zapret2.log.bak.* \
    /var/log/zapret2.log.[0-9] \
    /var/log/zapret2.log.[0-9].gz \
    /var/log/zapret2.log.[0-9].bz2

info "Plugin files removed"

# ---- Unregister from pfSense config ----
section "Unregistering from pfSense"

php -r "
require_once('/etc/inc/globals.inc');
require_once('/etc/inc/config.inc');
require_once('/etc/inc/functions.inc');
global \$config;

// Remove every Zapret2 menu item, both services, and the dashboard widget.
if (is_array(\$config['installedpackages']['menu'] ?? null)) {
    \$before = count(\$config['installedpackages']['menu']);
    \$config['installedpackages']['menu'] = array_values(array_filter(
        \$config['installedpackages']['menu'],
        function(\$m) {
            \$url = is_array(\$m) ? (string) (\$m['url'] ?? '') : '';
            return !str_starts_with(\$url, '/zapret2/');
        }
    ));
    if (count(\$config['installedpackages']['menu']) < \$before) {
        echo 'Menu entries removed' . PHP_EOL;
    }
}
if (is_array(\$config['installedpackages']['service'] ?? null)) {
    \$config['installedpackages']['service'] = array_values(array_filter(
        \$config['installedpackages']['service'],
        function(\$service) {
            \$name = is_array(\$service) ? (string) (\$service['name'] ?? '') : '';
            return \$name !== 'zapret2' && \$name !== 'zapret2_tgproxy';
        }
    ));
    echo 'Service entries removed' . PHP_EOL;
}
unset(\$config['installedpackages']['zapret2_tgproxy']);
\$strip = function (\$sequence) {
    \$keep = [];
    foreach (explode(',', (string) \$sequence) as \$item) {
        if (\$item === '' || str_starts_with(\$item, 'zapret2:')) {
            continue;
        }
        \$keep[] = \$item;
    }
    return implode(',', \$keep);
};
if (isset(\$config['widgets']['sequence'])) {
    \$config['widgets']['sequence'] = \$strip(\$config['widgets']['sequence']);
}
if (is_array(\$config['system']['user'] ?? null)) {
    foreach (\$config['system']['user'] as &\$user) {
        if (isset(\$user['widgets']['sequence'])) {
            \$user['widgets']['sequence'] = \$strip(\$user['widgets']['sequence']);
        }
    }
    unset(\$user);
}

// Remove package config
if (isset(\$config['installedpackages']['zapret2'])) {
    unset(\$config['installedpackages']['zapret2']);
    echo 'Package config removed' . PHP_EOL;
}

write_config('Zapret2: uninstall');
echo 'pfSense config updated' . PHP_EOL;
" 2>/dev/null || warn "pfSense config update failed (may be OK outside pfSense)"

# ---- Optionally remove backend ----
if [ "$REMOVE_BACKEND" -eq 1 ]; then
    section "Removing zapret2 backend"
    rm -f /usr/local/bin/dvtws2
    rm -f /usr/local/share/zapret2/backend.version
    rm -f /usr/local/etc/zapret2/zapret-lib.lua
    rm -f /usr/local/etc/zapret2/zapret-antidpi.lua
    rm -f /usr/local/etc/zapret2/profiles.conf
    rmdir /usr/local/etc/zapret2 2>/dev/null && true
    info "Backend (dvtws2 + Lua files) removed"
else
    info "Backend (dvtws2 + Lua files) kept — use --remove-backend to also remove them"
fi

echo ""
info "Uninstall complete."
