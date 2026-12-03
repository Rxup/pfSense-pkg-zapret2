#!/bin/sh
# pkg post-install. Files are already unpacked.

mkdir -p /usr/local/etc/zapret2/lists /var/etc/newsyslog.conf.d
if [ -d /usr/local/share/zapret2/lists ]; then
    for list_file in /usr/local/share/zapret2/lists/*; do
        [ -f "$list_file" ] || continue
        list_name=$(basename "$list_file")
        if [ ! -f "/usr/local/etc/zapret2/lists/$list_name" ]; then
            cp "$list_file" "/usr/local/etc/zapret2/lists/$list_name"
            chmod 644 "/usr/local/etc/zapret2/lists/$list_name"
        fi
    done
fi
if [ -f /usr/local/etc/newsyslog.conf.d/zapret2.conf ]; then
    cp /usr/local/etc/newsyslog.conf.d/zapret2.conf /var/etc/newsyslog.conf.d/zapret2.conf
    chmod 644 /var/etc/newsyslog.conf.d/zapret2.conf
fi
for rc in /usr/local/etc/rc.d/zapret2 /usr/local/etc/rc.d/zapret2.sh \
          /usr/local/etc/rc.d/zapret2_tgproxy /usr/local/etc/rc.d/zapret2_tgproxy.sh
do
    [ -f "$rc" ] && chmod 555 "$rc"
done

if [ ! -x /usr/local/bin/php ] || [ ! -f /etc/inc/config.inc ]; then
    echo "pfSense config is not available; package files are installed."
    exit 0
fi
/usr/local/bin/php /usr/local/share/zapret2/pkg-register.php
