# pfSense-pkg-zapret2

**Status: experimental**

A pfSense GUI package for [zapret2](https://github.com/bol-van/zapret2), a DPI bypass tool. On FreeBSD/pfSense the engine is `dvtws2` (a divert-socket program). `nfqws` and `tpws` are Linux-only and are not used here.

The package adds two menu entries:

- **Services → Zapret2** — DPI bypass: profiles, host lists, selective routing, learned strategies, log
- **Services → Telegram Proxy** — a local MTProxy or SOCKS5 for Telegram clients on the LAN

---

## Zapret2

Tabs on **Services → Zapret2**: Settings, Lists, Steer, Learned, Log.

### Settings

- Enable the service and start it on boot (`rc.d`)
- Pick a profile and apply it (start / stop / restart)
- **Health Check** — process, PID file, kernel modules (`ipfw`, `ipdivert`), IPFW rules, host lists
- **Profile Tester** — briefly activates each selected profile, runs an HTTP/TLS check or a DPI payload check, then restores the profile you had
- Status block: process, IPFW rules, live `dvtws2` arguments, recent log lines

**Profiles**

| Kind | What it does |
|------|----------------|
| Flowseal | Translations of [zapret-discord-youtube](https://github.com/flowseal/zapret-discord-youtube) onto `dvtws2`. Discord, YouTube/Google, other TLS, QUIC, and Discord voice each get their own strategy. These presets already carry the host lists. |
| Zapret2 preset | YouTube and Google first, then everything else, plus a Discord/STUN profile. |
| Orchestrator | Rotates strategies per site (`circular` on HTTP, TLS, QUIC, and Discord). A strategy is saved after several clean connections and forgotten after several failures. Video CDN names use a fixed strategy before the rotating one. |
| Legacy | One strategy for the whole divert (multisplit, fake TLS, multidisorder, window size, SYN data, TLS ClientHello clone). |
| Custom | Arguments you type, passed through as printable text. |

Orchestrator options (used only by that profile): strict success detection, a debug stream in the log, a Discord failure notice, how many successes lock a strategy, and how many failures forget it. Extra strategies can be downloaded from the Zapret2 UI circular preset (`orch-strategies-fetch.sh`); built-in strategies are used when that file is absent.

**Traffic filtering** applies to legacy and custom profiles. Flowseal, the Zapret2 preset, and the Orchestrator ignore these checkboxes and divert a wider port range themselves:

- YouTube / Google Video by host list, plus optional UDP 443 for QUIC
- Discord by host list, plus optional UDP 443 and UDP 50000–65535 for voice and video
- Include mode: only destinations in a firewall alias (IPFW table 1). Hostname alias entries are skipped. Ignored when a YouTube or Discord host list is on

Local, loopback, and link-local destinations are never diverted (IPFW table 2).

### Lists

Host lists that `dvtws2` reads, edited under **Lists**:

| List | Role |
|------|------|
| Exclusions | Names Zapret does not touch. A name covers its subdomains. Can be replaced from a downloaded list (manual, daily, or weekly). Names you add are appended again after a download. |
| My names | Take the YouTube strategy in Flowseal and preset profiles. Also included when a legacy profile is limited to YouTube or Discord. |
| Google | YouTube and Google names for the YouTube part of Flowseal and the preset. |
| Video CDN | Fixed strategy in the Orchestrator, before the rotating one. |
| Discord | Discord names. Voice and video use UDP ports and do not depend on this list. |

### Steer

Resolves the lists you pick (My names, Google, Video CDN, Discord) and sends those addresses through a gateway you already have. One floating firewall rule and one URL table alias (`zapret2_steer`) are added while Steer is on, and removed when it is turned off or the package is removed. The default route is not changed. A refresh runs on a schedule; the Steer page shows the last refresh and `/var/log/zapret2-steer.log`.

**Bring up WARP** needs the WireGuard package. It registers one free Cloudflare WARP device with the unofficial `wgcf` tool and creates a tunnel, an interface, the gateway `ZAPRET2_WARP`, and outbound NAT when NAT is hybrid or manual. If that tunnel would replace the default route, it is removed. There is no AmneziaWG obfuscation. Uninstall removes the tunnel and the saved WARP account.

### Learned

While the Orchestrator profile is selected, the strategy settled for each site or address is stored in `/usr/local/etc/zapret2/state/learned.txt` and shown on the **Learned** tab. Clearing the list forgets every entry and restarts Zapret2. Learning lines are in the log (`zapret2-learn`).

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

| pfSense version | Status |
|-----------------|--------|
| 2.9.0-RELEASE (CE, amd64) | Tested |
| 2.7.x (CE) | Should work |
| 2.6.x (CE) | Should work |
| 23.09+ (Plus) | Should work |

amd64 only. The installer checks the architecture and that the box is pfSense; it does not cap the release. 2.6 and 2.7 are FreeBSD 13/14, 2.8 and 2.9 are FreeBSD 15. `dvtws2` is the prebuilt amd64 binary from the zapret2 tarball.

## Quick start

```sh
# On your machine, not on the router
git clone https://github.com/pdazcom/pfSense-pkg-zapret2
cd pfSense-pkg-zapret2

# Download the zapret2 backend locally and copy the package over SSH
make install HOST=root@<pfsense-ip>
```

Then open **Services → Zapret2**, pick a profile (Flowseal "start here" is the usual first try), and click **Apply**.

See [INSTALL.md](INSTALL.md) for requirements, what gets copied, and how to check the service. Removal is described in [UNINSTALL.md](UNINSTALL.md).

## Makefile targets

| Target | Description |
|--------|-------------|
| `make install HOST=root@<ip>` | Full install: backend tarball + plugin |
| `make update HOST=root@<ip>` | Plugin files only (no backend re-download) |
| `make uninstall HOST=root@<ip>` | Remove the plugin, keep the backend |
| `make uninstall HOST=root@<ip> UNINSTALL_ARGS=--remove-backend` | Remove the plugin and the backend |
| `make check` | PHP lint + shell syntax check |

## Project structure

```
pfSense-pkg-zapret2/
├── Makefile
├── install.sh
├── uninstall.sh
├── pkg/zapret2.xml                         — package manifest, both menu entries
├── files/usr/local/www/zapret2/
│   ├── zapret2.php                         — Settings, health check, profile tester
│   ├── zapret2_lists.php                   — host lists
│   ├── zapret2_steer.php                   — selective routing and WARP
│   ├── zapret2_learned.php                 — strategies the Orchestrator saved
│   ├── zapret2_log.php
│   ├── zapret2_test_runner.php             — profile tester worker
│   ├── zapret2_tgproxy.php                 — Telegram Proxy settings
│   ├── zapret2_tgproxy_log.php
│   └── zapret2_tgproxy_diag.php
├── files/usr/local/pkg/zapret2/includes/zapret2.inc
├── files/usr/local/etc/rc.d/zapret2
├── files/usr/local/etc/rc.d/zapret2_tgproxy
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
    └── rotate-zapret2-log.sh
```

## How it works

pfSense `pf` stays the firewall. On start the package loads `ipfw` and `ipdivert`, re-enables `pf` (needed on pfSense 2.6+ so IPFW still sees packets), and adds outbound divert rules. `dvtws2` receives those packets on the divert port (990 by default), applies the Lua strategy, and reinjects them. Packets that match no profile are passed through.

Flowseal, the Zapret2 preset, and the Orchestrator:

```
ipfw add 100 divert 990 tcp from any to not table(2) 80,443-65535 out ...
ipfw add 101 divert 990 udp from any to not table(2) 443-65535 out ...
dvtws2 --lua-init zapret-lib.lua --lua-init zapret-antidpi.lua
       --lua-init zapret-learn.lua          (Orchestrator)
       --filter-tcp / --filter-udp / --filter-l7 ...
       --hostlist lists/list-*.txt
       --lua-desync <strategy for that profile>
```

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
