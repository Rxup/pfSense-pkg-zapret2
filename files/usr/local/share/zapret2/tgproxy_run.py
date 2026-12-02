#!/usr/local/bin/python3.11
"""Headless ZapretGUI Telegram proxy for pfSense.

Listens as an MTProxy. Telegram clients connect here; the upstream module
carries the session to Telegram data centres over WSS (relays and the
built-in Cloudflare fronts). The secret file stores 32 hex characters.
The tg:// link adds the dd prefix itself.
"""

from __future__ import annotations

import gzip
import json
import signal
import sys
import threading
import time
from pathlib import Path

SRC = Path("/usr/local/share/zapret2/tgproxy-src")
COMPAT = Path("/usr/local/share/zapret2/pycompat")
SECRET_FILE = Path("/usr/local/etc/zapret2/tgproxy.secret")
CONFIG_FILE = Path("/usr/local/etc/zapret2/tgproxy.json")
LOG_PATH = Path("/var/log/zapret2-tgproxy.log")
LOG_MAX_BYTES = 1024 * 1024
LOG_KEEP = 5


def load_document() -> dict:
    try:
        data = json.loads(CONFIG_FILE.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return data if isinstance(data, dict) else {}


def _archive(index: int) -> Path:
    return Path(f"{LOG_PATH}.bak.{index}.gz")


def rotate_log() -> None:
    """Keep LOG_KEEP gzip archives and start a fresh file past 1 MiB."""
    try:
        if not LOG_PATH.is_file() or LOG_PATH.stat().st_size < LOG_MAX_BYTES:
            return
        oldest = _archive(LOG_KEEP)
        if oldest.exists():
            oldest.unlink()
        for index in range(LOG_KEEP - 1, 0, -1):
            src = _archive(index)
            if src.exists():
                src.replace(_archive(index + 1))
        raw = Path(f"{LOG_PATH}.bak.1")
        LOG_PATH.replace(raw)
        with raw.open("rb") as src, gzip.open(_archive(1), "wb") as dst:
            dst.write(src.read())
        raw.unlink()
    except OSError:
        return


def log(message: str) -> None:
    line = time.strftime("%Y-%m-%d %H:%M:%S ") + message
    print(line, flush=True)
    try:
        rotate_log()
        with LOG_PATH.open("a", encoding="utf-8") as handle:
            handle.write(line + "\n")
    except OSError:
        return


def ensure_secret() -> str:
    if SECRET_FILE.is_file():
        current = SECRET_FILE.read_text(encoding="utf-8").strip().lower()
        if len(current) == 32 and all(ch in "0123456789abcdef" for ch in current):
            return current
    sys.path.insert(0, str(SRC))
    from telegram_proxy.proxy.mtproxy import generate_secret

    secret = generate_secret()
    SECRET_FILE.parent.mkdir(parents=True, exist_ok=True)
    SECRET_FILE.write_text(secret + "\n", encoding="utf-8")
    SECRET_FILE.chmod(0o600)
    return secret


def main() -> int:
    if not (SRC / "telegram_proxy" / "wss_proxy.py").is_file():
        log("missing sources in " + str(SRC))
        return 1

    sys.path.insert(0, str(SRC))
    sys.path.insert(0, str(COMPAT))
    secret = ensure_secret()
    if "--print-secret" in sys.argv:
        print(secret)
        return 0

    from telegram_proxy import TelegramProxyRuntime
    from telegram_proxy.proxy.cloudflare import AUTO_CLOUDFLARE_DOMAINS, CloudflareFallbackConfig
    from telegram_proxy.proxy.routing import UpstreamProxyConfig

    doc = load_document()
    if doc.get("secret"):
        secret = str(doc["secret"]).strip().lower()
    host = str(doc.get("host") or "0.0.0.0")
    if host not in ("0.0.0.0", "127.0.0.1"):
        host = "0.0.0.0"
    try:
        port = int(doc.get("port") or 1353)
    except (TypeError, ValueError):
        port = 1353
    if not 1 <= port <= 65535:
        port = 1353
    mode = str(doc.get("mode") or "mtproxy")
    if mode not in ("mtproxy", "socks5"):
        mode = "mtproxy"
    try:
        pool_size = int(doc.get("pool_size") if doc.get("pool_size") is not None else 4)
    except (TypeError, ValueError):
        pool_size = 4
    try:
        buffer_kb = int(doc.get("buffer_kb") if doc.get("buffer_kb") is not None else 256)
    except (TypeError, ValueError):
        buffer_kb = 256

    raw_upstream = doc.get("upstream")
    upstream = None
    if isinstance(raw_upstream, dict) and str(raw_upstream.get("host") or "").strip():
        try:
            upstream_port = int(raw_upstream.get("port") or 1080)
        except (TypeError, ValueError):
            upstream_port = 1080
        upstream = UpstreamProxyConfig(
            host=str(raw_upstream.get("host") or "").strip(),
            port=upstream_port,
            username=str(raw_upstream.get("username") or ""),
            password=str(raw_upstream.get("password") or ""),
            enabled=True,
            mode="always" if raw_upstream.get("mode") == "always" else "fallback",
            udp_enabled=bool(raw_upstream.get("udp_enabled")),
        )

    raw_cf = doc.get("cloudflare") if isinstance(doc.get("cloudflare"), dict) else {}
    domains = tuple(str(item) for item in (raw_cf.get("domains") or []) if str(item).strip())
    worker_domains = tuple(str(item) for item in (raw_cf.get("worker_domains") or []) if str(item).strip())
    cf_enabled = bool(raw_cf.get("enabled"))
    if cf_enabled and not domains:
        domains = AUTO_CLOUDFLARE_DOMAINS
    cloudflare = CloudflareFallbackConfig(
        enabled=cf_enabled and bool(domains),
        domains=domains,
        worker_enabled=bool(raw_cf.get("worker_enabled")) and bool(worker_domains),
        worker_domains=worker_domains,
    )
    dc_overrides = {}
    raw_dc = doc.get("dc_overrides") if isinstance(doc.get("dc_overrides"), dict) else {}
    for key, value in raw_dc.items():
        try:
            dc_overrides[int(key)] = str(value)
        except (TypeError, ValueError):
            continue

    runtime = TelegramProxyRuntime(
        port=port,
        mode=mode,
        host=host,
        mtproxy_secret=secret if mode == "mtproxy" else "",
        on_log=log,
        upstream_config=upstream,
        cloudflare_config=cloudflare,
        dc_endpoint_overrides=dc_overrides,
        pool_size=pool_size,
        buffer_kb=buffer_kb,
        fake_tls_domain=str(doc.get("fake_tls_domain") or ""),
        proxy_protocol=bool(doc.get("proxy_protocol")),
    )
    if not runtime.start():
        log("proxy did not start")
        return 1

    log(f"listening {host}:{port} mode={mode}")
    stop = threading.Event()

    def _stop(signum, _frame) -> None:
        log(f"signal {signum}")
        stop.set()

    signal.signal(signal.SIGTERM, _stop)
    signal.signal(signal.SIGINT, _stop)
    while not stop.is_set():
        stop.wait(1.0)
    runtime.stop()
    log("stopped")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
