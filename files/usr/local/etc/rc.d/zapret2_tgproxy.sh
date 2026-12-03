#!/bin/sh
#
# pfSense starts every /usr/local/etc/rc.d/*.sh from rc.start_packages.
# Scripts without the .sh suffix are not launched on boot.
# service(8) keeps using /usr/local/etc/rc.d/zapret2_tgproxy.
#

exec /bin/sh /usr/local/etc/rc.d/zapret2_tgproxy "$@"
