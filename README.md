# pfSense-pkg-zapret2

**Status: experimental**

A pfSense GUI package for [zapret2](https://github.com/bol-van/zapret2) v1.0.9, a DPI bypass tool. On FreeBSD/pfSense the engine is `dvtws2` (a divert-socket program). `nfqws` and `tpws` are Linux-only and are not used here. `install.sh` replaces `dvtws2` and the bundled Lua files when the installed engine is not v1.0.9.

The package adds two services, Zapret2 (`dvtws2`) and Telegram Proxy (its own rc script and pid file). Menu entries:

- **Services** — Zapret2, Zapret2 Lists, Zapret2 Steer, Zapret2 Order, Telegram Proxy
- **Status** — Zapret2 Learned, Zapret2 Log, Telegram Proxy Log. Status → Services shows both services.
- **Diagnostics** — Zapret2 Diagnose, Telegram Proxy Diagnose

The dashboard widget **Zapret2** shows whether each service is running and, for the Orchestrator, which strategy number a new site starts on.

---

## Zapret2

Tabs on **Services → Zapret2**: Settings, Lists, Steer, Learned, Order, Diagnose, Log.

### Settings

- Enable the service and start it on boot. pfSense only launches `/usr/local/etc/rc.d/*.sh`, so the boot entry points are `zapret2.sh` and `zapret2_tgproxy.sh`
- Pick a profile and apply it (start / stop / restart)
- **Health Check** — process, PID file, kernel modules (`ipfw`, `ipdivert`), IPFW rules, host lists
- **Profile Tester** — briefly activates each selected profile, runs an HTTP/TLS check or a DPI payload check, then restores the profile you had
- Status block: process, IPFW rules, live `dvtws2` arguments, recent log lines

**Profiles**

| Kind | What it does |
|------|----------------|
| Flowseal | Translations of [zapret-discord-youtube](https://github.com/flowseal/zapret-discord-youtube) onto `dvtws2`. Discord, YouTube/Google, other TLS, QUIC, and Discord voice each get their own strategy. These presets already carry the host lists. |
| Zapret2 preset | YouTube and Google first, then everything else, plus a Discord/STUN profile. |
| Orchestrator | Rotates strategies per site (`circular` on HTTP, TLS, QUIC, and Discord). A strategy is saved after several clean connections and forgotten after several failures. Each host list except Exclusions can pin one Flowseal strategy or the window-restore profile. Video CDN uses window restore by default: `wssize_fixer` on the SYN, then `multidisorder`. Names on no list follow **Other traffic**: the Orchestrator by default, one TLS strategy, or pass through. |
| Legacy | One strategy for the whole divert (multisplit, fake TLS, multidisorder, window size, SYN data, TLS ClientHello clone). |
| Custom | Arguments you type, passed through as printable text. |

Orchestrator options (used only by that profile): strict success detection, a debug stream in the log, a Discord failure notice, how many successes lock a strategy, and how many failures forget it. Defaults are 3 and 3. What counts as a clean connection is described under **Learned**.

**Update strategies** runs `orch-strategies-fetch.sh`. It downloads the Flowseal 2.0.0-rc3 bats (ALT, ALT4, ALT5, ALT11, ALT13, ALT14, FAKE TLS AUTO) and does not include the Zapret2 UI circular preset. A line is kept only when `dvtws2` already implements that function (`fake`, `multisplit`, `udplen`, `pktmod`, and the other stock verbs). Windows-only Lua such as `wssize_compensate` and `quic_upgrade` is dropped, and a profile that uses one of those is dropped with it. Blob files come from the zapret2 v1.0.8 `files/fake` tree, Zapret2UI, and the Flowseal `bin/` directory. Until that file exists, the Orchestrator uses the built-in strategies and the old video-CDN fake. If the downloaded list changes, saved learning is cleared and a running Orchestrator is restarted.

**Traffic filtering** applies to legacy and custom profiles. Flowseal, the Zapret2 preset, and the Orchestrator ignore these checkboxes and divert a wider port range themselves:

- YouTube / Google Video by host list, plus optional UDP 443 for QUIC
- Discord by host list, plus optional UDP 443 and UDP 50000–65535 for voice and video
- Include mode: only destinations in a firewall alias (IPFW table 1). Hostname alias entries are skipped. Ignored when a YouTube or Discord host list is on

Local, loopback, and link-local destinations are never diverted (IPFW table 2).

### Lists

Host lists that `dvtws2` reads, edited under **Lists**. An empty file matches every name, so a cleared list is not passed to the engine. Names added on that page are stored in `list-<name>-user.txt`. Downloading or restoring a list replaces only the main file, and `dvtws2` re-reads a list it already has open.

| List | Role |
|------|------|
| Exclusions | Names Zapret does not touch. A name covers its subdomains. Can be replaced from a downloaded list (manual, daily, or weekly). Names you add stay in `list-exclude-user.txt`. |
| My names | Take the YouTube strategy in Flowseal and preset profiles. Also included when a legacy profile is limited to YouTube or Discord. The Orchestrator learns these names by default, including when the same name is in Exclusions or Video CDN. The list page can pin a Flowseal strategy or window restore instead. |
| Google | YouTube and Google names for the YouTube part of Flowseal and the preset. |
| Video CDN | Window restore in the Orchestrator, before the rotating strategy: the SYN advertises a tiny window, then `wssize_fixer` puts the real window back so the download is not stuck slow. The list page can pin a Flowseal strategy or return the names to rotation. An empty list is not installed. |
| Discord | Discord names. Voice and video use UDP ports and do not depend on this list. |

**Other traffic** is every name that is not on My names, Google, Video CDN, or Discord. The default is the Orchestrator, the same per-site rotation as before. A chosen profile pins TLS for those names and does not rotate them. **Passed through** leaves their TLS, HTTP, and QUIC alone. HTTP and QUIC keep rotating only while Orchestrator is selected. Discord voice keeps rotating either way. A list profile still wins for a name on that list. Until the name is known, the Orchestrator handles the connection, so a listed name is not caught by this setting.

### Steer

Resolves the lists you pick (My names, Google, Video CDN, Discord) and sends those addresses through a gateway you already have. One floating firewall rule and one URL table alias (`zapret2_steer`) are added while Steer is on, and removed when it is turned off or the package is removed. The default route is not changed. A refresh runs on a schedule; the Steer page shows the last refresh and `/var/log/zapret2-steer.log`.

**Bring up WARP** needs the WireGuard package. It registers one free Cloudflare WARP device with the unofficial `wgcf` tool and creates a tunnel, an interface, the gateway `ZAPRET2_WARP`, and outbound NAT when NAT is hybrid or manual. If that tunnel would replace the default route, it is removed. There is no AmneziaWG obfuscation. Uninstall removes the tunnel and the saved WARP account.

### Learned

Only the Orchestrator profile writes this list. Each site or IP address keeps one strategy per channel (HTTP, HTTPS, QUIC, Discord voice) in `/usr/local/etc/zapret2/state/learned.txt`. The file survives a restart. **Clear learning** forgets every entry and restarts Zapret2. A new site starts at position 1 until something has been saved, then at the strategy saved for the most sites in that channel. A tie uses the lower number. The Order page marks that row best.

pfSense diverts outbound packets only, so the router never sees the server reply. With strict detection on (the default), a connection counts toward a lock when:

- **TCP** — after the client sends the request, its ACK advances by about 64 KB, or the client closes cleanly after about 2 KB and did not retransmit. A TLS handshake, or a body that dies around 16 KB, is not a success.
- **QUIC and Discord** — about 8 outbound UDP packets. Missing inbound packets are not treated as a failure

The rewrite strategies still run only on the HTTP request, TLS ClientHello, or QUIC Initial. `circular` watches a wider outbound range so those later packets can be counted, then leaves the flow alone.

A retransmitted request counts as a failure. So does a client reset while the reply has not arrived. Three such failures within a minute switch to the next strategy. A strategy that was already saved is forgotten after three failures and tried again from the next one. With strict detection off, a connection that has not failed yet counts immediately. An encrypted block page can still look like a success, because the page body is not readable.

Lines are in the log (`zapret2-learn`). After a restart the first one is `started, N saved strategies, … outbound detectors`. A site that is still being tried logs `pass`; a site that was stored logs `saved`.

### Order

**Order** lists the HTTPS, HTTP, QUIC, and Discord voice strategies the Orchestrator rotates. With nothing saved, HTTPS starts with the Flowseal profiles named Domain TLS, and every channel then puts a fake ClientHello plus a split first, then other handshake changes, then a bare resend. Move a row and save to keep a different order. The identity of a strategy is its text, not its number, so a later **Update strategies** keeps a strategy you moved and appends a new one at the end. Saving a new order moves each learned site onto the same strategy under its new number and restarts Zapret2. **Reset to default** clears the saved order for the channel you are looking at. The row marked best is the strategy a new site tries first. Video CDN is not in this list.

### Diagnose

Enter a domain. The page names the strategy that profile will apply and the list that caused it, then requests `https://` that name from the firewall. The firewall's own traffic is diverted, so a timeout here is the same stall a LAN client sees. A name on **Video CDN** while the Orchestrator is selected does not rotate: TCP stays on the fixed YouTube strategy and a saved HTTPS strategy is ignored. A name on no list follows the **Other traffic** setting. Exclusions are passed through unchanged. The check takes about eight seconds.

### Log

`/var/log/zapret2.log`, with rotation via `newsyslog` and an hourly periodic script.

---

## Telegram Proxy

**Services → Telegram Proxy** is a separate service (`zapret2_tgproxy`). It is not part of the DPI divert.

- **SOCKS5** or **MTProxy** (secret `dd…`, or Fake TLS `ee…` when a front domain is set)
- Listen on `127.0.0.1` (the router only) or `0.0.0.0` (the LAN). The WAN stays closed by pfSense rules
- A `tg://` link for clients on the LAN, plus a sample Nginx config when Fake TLS needs a local front
- Optional upstream SOCKS5 (fallback or always), including an experimental UDP path for calls
- Extra Cloudflare and Cloudflare Worker fronts, optional datacenter address overrides
- Optional `/etc/hosts` entries that point `web.telegram.org`, `t.me`, and `telegram.org` at a relay address. The proxy itself does not need them. pfSense can rewrite `/etc/hosts` on the next network change
- Source update: the proxy code is fetched on first start and can be updated from the page
- Tabs: Settings, Logs (`/var/log/zapret2-tgproxy.log`), Diagnostics

Messages and media go over WSS. Calls need the SOCKS5 UDP option and an upstream that actually accepts UDP.

---

## What it does not do

- Does not guarantee a bypass. Whether a profile works depends on the ISP's DPI
- Does not change the default route. Steer and WARP only add the objects described above, marked `Zapret2 steer` or `Zapret2 WARP`
- Does not modify unrelated pfSense settings
- Does not reboot the system

---

## Supported pfSense versions

amd64 only. Match the package to `pkg config ABI` on the router. `dvtws2` is the prebuilt amd64 binary from the zapret2 release.

| pfSense | ABI | Package |
|---------|-----|---------|
| 2.9.2 CE | `FreeBSD:16:amd64` | `freebsd16` (tested) |
| 2.8 CE | `FreeBSD:15:amd64` | `freebsd15` |
| 2.7 CE | `FreeBSD:14:amd64` | `freebsd14` |
| 2.6 CE, Plus 23.09+ | older than 14 | `install.sh`, not a `.pkg` |

## Quick start

On the router, the FreeBSD 16 package from a release looks like this (`v1.5.1` is the tag):

```sh
fetch https://github.com/Rxup/pfSense-pkg-zapret2/releases/download/v1.5.1/pfSense-pkg-zapret2-1.5.1-freebsd16.pkg
pkg add ./pfSense-pkg-zapret2-1.5.1-freebsd16.pkg
```

Use the `freebsd15` or `freebsd14` file when `pkg config ABI` says 15 or 14. `pkg add` installs `dvtws2`, both Services menu entries, and the boot scripts. Open **Services → Zapret2**, pick a profile (Flowseal "start here" is the usual first try), and click **Apply**.

The same release also has `pfSense-pkg-zapret2-<version>.tar.gz`. That archive already contains the zapret2 backend. Unpack it and run `sh install.sh`.

To install from a git checkout instead:

```sh
git clone https://github.com/Rxup/pfSense-pkg-zapret2
cd pfSense-pkg-zapret2
make install HOST=root@<pfsense-ip>
```

See [INSTALL.md](INSTALL.md) for requirements, what gets copied, and how to check the service. Removal is described in [UNINSTALL.md](UNINSTALL.md). `pkg delete pfSense-pkg-zapret2` drops the menu and the saved settings. An upgrade keeps them.

## GitHub releases

`.github/workflows/release.yml` lints PHP and shell on every push and pull request. A package is published when a `v*` tag is pushed, or when the workflow is started by hand.

| Trigger | Release |
|---------|---------|
| Tag `v1.5.1` | Release `v1.5.1`, package version `1.5.1` |
| Manual run | Prerelease `ci-0.0.<run>` |

Each release contains `freebsd14`, `freebsd15`, and `freebsd16` packages, the source tarball with the bundled zapret2 v1.0.9 backend, and `SHA256SUMS`. A hyphen in the tag becomes a dot in the package version (`v1.5.1-rc1` → `1.5.1.rc1`).

`make release VERSION=1.5.1` builds the same files locally into `dist/`.

## Makefile targets

| Target | Description |
|--------|-------------|
| `make install HOST=root@<ip>` | Full install: zapret2 v1.0.9 tarball + plugin. Replaces `dvtws2` when the installed engine is older |
| `make update HOST=root@<ip>` | Plugin files only (no backend re-download) |
| `make uninstall HOST=root@<ip>` | Remove the plugin, keep the backend |
| `make uninstall HOST=root@<ip> UNINSTALL_ARGS=--remove-backend` | Remove the plugin and the backend |
| `make check` | PHP lint + shell syntax check |
| `make release VERSION=1.5.1` | Build `dist/*.pkg`, the source tarball, and `SHA256SUMS` |

## Project structure

```
pfSense-pkg-zapret2/
├── Makefile
├── install.sh
├── uninstall.sh
├── .github/workflows/release.yml           — lint, and publish a GitHub release
├── pkg/zapret2.xml                         — package manifest, both menu entries
├── files/usr/local/www/zapret2/
│   ├── zapret2.php                         — Settings, health check, profile tester
│   ├── zapret2_lists.php                   — host lists
│   ├── zapret2_steer.php                   — selective routing and WARP
│   ├── zapret2_learned.php                 — strategies the Orchestrator saved
│   ├── zapret2_diag.php                    — domain diagnosis
│   ├── zapret2_log.php
│   ├── zapret2_test_runner.php             — profile tester worker
│   ├── zapret2_tgproxy.php                 — Telegram Proxy settings
│   ├── zapret2_tgproxy_log.php
│   └── zapret2_tgproxy_diag.php
├── files/usr/local/pkg/zapret2/includes/zapret2.inc
├── files/usr/local/etc/rc.d/zapret2        — service(8) script
├── files/usr/local/etc/rc.d/zapret2.sh     — boot entry pfSense actually runs
├── files/usr/local/etc/rc.d/zapret2_tgproxy
├── files/usr/local/etc/rc.d/zapret2_tgproxy.sh
├── files/usr/local/etc/zapret2/
│   ├── profiles.conf
│   ├── zapret-learn.lua                    — Orchestrator memory
│   ├── blobs/                              — TLS, QUIC, and STUN payloads
│   └── lists/                              — bundled host lists
└── scripts/
    ├── healthcheck.sh
    ├── configtest.sh
    ├── orch-strategies-fetch.sh
    ├── tgproxy-fetch.sh
    ├── rotate-zapret2-log.sh
    ├── build-pkg.py                        — release packages and the source tarball
    ├── pkg-register.php                    — menu registration for pkg add / pkg delete
    ├── pkg-post-install.sh
    └── pkg-pre-deinstall.sh
```

## How it works

pfSense `pf` stays the firewall. On start the package loads `ipfw` and `ipdivert`, re-enables `pf` (needed on pfSense 2.6+ so IPFW still sees packets), and adds outbound divert rules. `dvtws2` receives those packets on the divert port (990 by default), applies the Lua strategy, and reinjects them. Packets that match no profile are passed through.

Flowseal, the Zapret2 preset, and the Orchestrator:

```
ipfw add 100 divert 990 tcp from any to not table(2) 80,443-65535 out ...
ipfw add 101 divert 990 udp from any to not table(2) 443-65535 out ...
dvtws2 --lua-init zapret-lib.lua --lua-init zapret-antidpi.lua
       --lua-init zapret-auto.lua --lua-init zapret-learn.lua   (Orchestrator)
       --filter-tcp / --filter-udp / --filter-l7 ...
       --hostlist lists/list-*.txt
       --lua-desync <strategy for that profile>
```

Inbound packets are not diverted. The Orchestrator therefore decides success from outbound evidence: client ACK growth on TCP, and outbound packet counts on QUIC and Discord.

Legacy and custom profiles divert TCP 80 and 443, and add UDP 443 or UDP 50000–65535 only when the matching checkbox is on. With both host lists off, an alias limits TCP to IPFW table 1.

```
GUI → config.xml (installedpackages/zapret2/config)
    → zapret2.inc → rc.d zapret2
         → IPFW divert rules
         → dvtws2 --daemon
         → /var/run/zapret2.pid
         → /var/log/zapret2.log
```

Traffic that pf already policy-routed (a gateway group member, or Steer) leaves before the IPFW hook, so it is not desynced and keeps the gateway pf chose.

## License

BSD 2-Clause.
