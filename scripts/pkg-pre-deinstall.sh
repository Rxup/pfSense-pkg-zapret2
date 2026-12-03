#!/bin/sh
# pkg pre-deinstall. An upgrade must keep the saved configuration.
if [ -n "${PKG_UPGRADE:-}" ]; then
    exit 0
fi
if [ -x /usr/local/bin/php ] && [ -f /usr/local/share/zapret2/pkg-register.php ]; then
    /usr/local/bin/php /usr/local/share/zapret2/pkg-register.php --remove
fi
