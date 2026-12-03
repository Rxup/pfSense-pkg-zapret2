PLUGIN_DIR != pwd

# Deploy to a remote pfSense box.
# Usage: make install HOST=root@10.0.0.1
HOST ?=
SSH_OPTS ?=

ZAPRET2_VERSION ?= v0.9.5.2
ZAPRET2_TARBALL = /tmp/zapret2-$(ZAPRET2_VERSION).tar.gz
ZAPRET2_URL = https://github.com/bol-van/zapret2/releases/download/$(ZAPRET2_VERSION)/zapret2-$(ZAPRET2_VERSION).tar.gz

# Download zapret2 tarball locally if not already cached
$(ZAPRET2_TARBALL):
	@echo "Downloading zapret2 $(ZAPRET2_VERSION)..."
	curl -fsSL "$(ZAPRET2_URL)" -o "$(ZAPRET2_TARBALL)"
	@echo "Saved to $(ZAPRET2_TARBALL)"

install: $(ZAPRET2_TARBALL)
	@if [ -n "$(HOST)" ]; then \
		echo "=== Deploying to $(HOST) ==="; \
		ssh $(HOST) 'mkdir -p /tmp/pfSense-pkg-zapret2'; \
		scp -r files scripts install.sh "$(ZAPRET2_TARBALL)" $(HOST):/tmp/pfSense-pkg-zapret2/; \
		ssh $(HOST) 'cd /tmp/pfSense-pkg-zapret2 && sh install.sh --tarball /tmp/pfSense-pkg-zapret2/$(notdir $(ZAPRET2_TARBALL))'; \
	else \
		echo "=== Installing locally ==="; \
		sh install.sh; \
	fi

uninstall:
	@if [ -n "$(HOST)" ]; then \
		echo "=== Uninstalling from $(HOST) ==="; \
		scp uninstall.sh $(HOST):/tmp/zapret2-uninstall.sh; \
		ssh $(HOST) 'sh /tmp/zapret2-uninstall.sh $(UNINSTALL_ARGS); rm -f /tmp/zapret2-uninstall.sh'; \
	else \
		echo "=== Uninstalling locally ==="; \
		sh uninstall.sh $(UNINSTALL_ARGS); \
	fi

# Push only plugin files (no backend re-download). Useful during development.
# All files are staged into a temp tree, tarred, and sent in one SSH connection — one password prompt.
update:
	@if [ -z "$(HOST)" ]; then echo "Usage: make update HOST=root@<ip>"; exit 1; fi
	@echo "=== Updating plugin files on $(HOST) ==="
	@STAGE=$$(mktemp -d /tmp/zapret2-update.XXXXXX); \
	mkdir -p \
		"$$STAGE/usr/local/www/zapret2" \
		"$$STAGE/usr/local/www/shortcuts" \
		"$$STAGE/usr/local/pkg/zapret2/includes" \
		"$$STAGE/usr/local/etc/rc.d" \
		"$$STAGE/usr/local/etc/zapret2" \
		"$$STAGE/usr/local/etc/newsyslog.conf.d" \
		"$$STAGE/usr/local/etc/periodic/hourly" \
		"$$STAGE/usr/local/etc/periodic/daily" \
		"$$STAGE/usr/local/share/zapret2" \
		"$$STAGE/usr/local/share/zapret2/lists" \
		"$$STAGE/usr/local/share/zapret2/pycompat"; \
	cp files/usr/local/www/zapret2/zapret2.php                    "$$STAGE/usr/local/www/zapret2/zapret2.php"; \
	cp files/usr/local/www/zapret2/zapret2_learned.php            "$$STAGE/usr/local/www/zapret2/zapret2_learned.php"; \
	cp files/usr/local/www/zapret2/zapret2_log.php                "$$STAGE/usr/local/www/zapret2/zapret2_log.php"; \
	cp files/usr/local/www/zapret2/zapret2_lists.php              "$$STAGE/usr/local/www/zapret2/zapret2_lists.php"; \
	cp files/usr/local/www/zapret2/zapret2_steer.php              "$$STAGE/usr/local/www/zapret2/zapret2_steer.php"; \
	cp files/usr/local/www/zapret2/zapret2_test_runner.php        "$$STAGE/usr/local/www/zapret2/zapret2_test_runner.php"; \
	cp files/usr/local/www/zapret2/zapret2_tgproxy.php         "$$STAGE/usr/local/www/zapret2/zapret2_tgproxy.php"; \
	cp files/usr/local/www/zapret2/zapret2_tgproxy_log.php     "$$STAGE/usr/local/www/zapret2/zapret2_tgproxy_log.php"; \
	cp files/usr/local/www/zapret2/zapret2_tgproxy_diag.php    "$$STAGE/usr/local/www/zapret2/zapret2_tgproxy_diag.php"; \
	cp files/usr/local/www/shortcuts/pkg_zapret2.inc              "$$STAGE/usr/local/www/shortcuts/pkg_zapret2.inc"; \
	cp files/usr/local/pkg/zapret2/includes/zapret2.inc  "$$STAGE/usr/local/pkg/zapret2/includes/zapret2.inc"; \
	cp files/usr/local/etc/rc.d/zapret2                  "$$STAGE/usr/local/etc/rc.d/zapret2"; \
	cp files/usr/local/etc/rc.d/zapret2.sh               "$$STAGE/usr/local/etc/rc.d/zapret2.sh"; \
	cp files/usr/local/etc/rc.d/zapret2_tgproxy         "$$STAGE/usr/local/etc/rc.d/zapret2_tgproxy"; \
	cp files/usr/local/etc/rc.d/zapret2_tgproxy.sh      "$$STAGE/usr/local/etc/rc.d/zapret2_tgproxy.sh"; \
	cp files/usr/local/etc/newsyslog.conf.d/zapret2.conf "$$STAGE/usr/local/etc/newsyslog.conf.d/zapret2.conf"; \
	cp files/usr/local/etc/periodic/hourly/900.zapret2-logrotate "$$STAGE/usr/local/etc/periodic/hourly/900.zapret2-logrotate"; \
	cp files/usr/local/etc/periodic/daily/900.zapret2-lists "$$STAGE/usr/local/etc/periodic/daily/900.zapret2-lists"; \
	cp files/usr/local/etc/zapret2/profiles.conf         "$$STAGE/usr/local/etc/zapret2/profiles.conf"; \
	cp files/usr/local/etc/zapret2/zapret-learn.lua      "$$STAGE/usr/local/etc/zapret2/zapret-learn.lua"; \
	mkdir -p "$$STAGE/usr/local/etc/zapret2/blobs"; \
	cp files/usr/local/etc/zapret2/blobs/*           "$$STAGE/usr/local/etc/zapret2/blobs/"; \
	cp files/usr/local/etc/zapret2/lists/*           "$$STAGE/usr/local/share/zapret2/lists/"; \
	cp scripts/healthcheck.sh                            "$$STAGE/usr/local/share/zapret2/healthcheck.sh"; \
	cp scripts/configtest.sh                             "$$STAGE/usr/local/share/zapret2/configtest.sh"; \
	cp scripts/tgproxy-fetch.sh                          "$$STAGE/usr/local/share/zapret2/tgproxy-fetch.sh"; \
	cp scripts/orch-strategies-fetch.sh                  "$$STAGE/usr/local/share/zapret2/orch-strategies-fetch.sh"; \
	cp scripts/rotate-zapret2-log.sh                     "$$STAGE/usr/local/share/zapret2/rotate-zapret2-log.sh"; \
	cp files/usr/local/share/zapret2/tgproxy_run.py      "$$STAGE/usr/local/share/zapret2/tgproxy_run.py"; \
	cp files/usr/local/share/zapret2/pycompat/tgcrypto.py "$$STAGE/usr/local/share/zapret2/pycompat/tgcrypto.py"; \
	cp files/usr/local/share/zapret2/dpi-suite.json      "$$STAGE/usr/local/share/zapret2/dpi-suite.json"; \
	tar -cf - -C "$$STAGE" usr 2>/dev/null \
	| ssh $(SSH_OPTS) $(HOST) 'tar -xf - -C / && \
		chmod 555  /usr/local/etc/rc.d/zapret2 \
		           /usr/local/etc/rc.d/zapret2.sh \
		           /usr/local/etc/rc.d/zapret2_tgproxy \
		           /usr/local/etc/rc.d/zapret2_tgproxy.sh && \
		chmod 644  /usr/local/www/zapret2/zapret2.php \
		           /usr/local/www/zapret2/zapret2_learned.php \
		           /usr/local/www/zapret2/zapret2_log.php \
		           /usr/local/www/zapret2/zapret2_lists.php \
		           /usr/local/www/zapret2/zapret2_steer.php \
		           /usr/local/www/zapret2/zapret2_test_runner.php \
		           /usr/local/www/zapret2/zapret2_tgproxy.php \
		           /usr/local/www/zapret2/zapret2_tgproxy_log.php \
		           /usr/local/www/zapret2/zapret2_tgproxy_diag.php \
		           /usr/local/www/shortcuts/pkg_zapret2.inc \
		           /usr/local/pkg/zapret2/includes/zapret2.inc \
		           /usr/local/etc/zapret2/profiles.conf \
		           /usr/local/etc/zapret2/zapret-learn.lua \
		           /usr/local/etc/zapret2/blobs/* \
		           /usr/local/share/zapret2/lists/* && \
		mkdir -p /usr/local/etc/zapret2/lists && \
		for list_file in /usr/local/share/zapret2/lists/*; do \
			list_name=$$(basename "$$list_file"); \
			if [ ! -f "/usr/local/etc/zapret2/lists/$$list_name" ]; then \
				cp "$$list_file" "/usr/local/etc/zapret2/lists/$$list_name"; \
				chmod 644 "/usr/local/etc/zapret2/lists/$$list_name"; \
			fi; \
		done && \
		chmod 755  /usr/local/share/zapret2/healthcheck.sh \
		           /usr/local/share/zapret2/configtest.sh \
		           /usr/local/share/zapret2/tgproxy-fetch.sh \
		           /usr/local/share/zapret2/orch-strategies-fetch.sh \
		           /usr/local/share/zapret2/rotate-zapret2-log.sh \
		           /usr/local/share/zapret2/tgproxy_run.py \
		           /usr/local/etc/periodic/hourly/900.zapret2-logrotate \
		           /usr/local/etc/periodic/daily/900.zapret2-lists && \
		chmod 644  /usr/local/share/zapret2/dpi-suite.json \
		           /usr/local/share/zapret2/pycompat/tgcrypto.py \
		           /usr/local/etc/newsyslog.conf.d/zapret2.conf && \
		mkdir -p /var/etc/newsyslog.conf.d && \
		cp /usr/local/etc/newsyslog.conf.d/zapret2.conf /var/etc/newsyslog.conf.d/zapret2.conf && \
		chmod 644 /var/etc/newsyslog.conf.d/zapret2.conf && \
		echo Done.'; \
	rm -rf "$$STAGE"

check:
	@echo "=== PHP lint ==="
	php -l files/usr/local/www/zapret2/zapret2.php
	php -l files/usr/local/www/zapret2/zapret2_tgproxy.php
	php -l files/usr/local/www/zapret2/zapret2_tgproxy_log.php
	php -l files/usr/local/www/zapret2/zapret2_tgproxy_diag.php
	php -l files/usr/local/www/zapret2/zapret2_learned.php
	php -l files/usr/local/www/zapret2/zapret2_log.php
	php -l files/usr/local/www/zapret2/zapret2_lists.php
	php -l files/usr/local/www/zapret2/zapret2_steer.php
	php -l files/usr/local/pkg/zapret2/includes/zapret2.inc
	@echo "=== Shell lint ==="
	sh -n files/usr/local/etc/rc.d/zapret2
	sh -n files/usr/local/etc/rc.d/zapret2.sh
	sh -n files/usr/local/etc/rc.d/zapret2_tgproxy
	sh -n files/usr/local/etc/rc.d/zapret2_tgproxy.sh
	sh -n scripts/healthcheck.sh
	sh -n scripts/configtest.sh
	sh -n scripts/tgproxy-fetch.sh
	sh -n scripts/orch-strategies-fetch.sh
	sh -n files/usr/local/etc/periodic/daily/900.zapret2-lists
	python3 -m py_compile files/usr/local/share/zapret2/tgproxy_run.py
	sh -n install.sh
	sh -n uninstall.sh
	sh -n scripts/pkg-post-install.sh
	sh -n scripts/pkg-pre-deinstall.sh
	php -l scripts/pkg-register.php
	python3 -m py_compile scripts/build-pkg.py
	@echo "=== XML ==="
	xmllint --noout pkg/zapret2.xml 2>/dev/null && echo "zapret2.xml OK" || true
	@echo "=== All checks passed ==="

# Build dist/*.pkg and the source tarball. Version has no leading v.
#   make release VERSION=1.2.0
release:
	python3 scripts/build-pkg.py $(VERSION)

.PHONY: install uninstall update check release
