<?php
/*
 * zapret2.inc — pfSense package helper for Zapret2 DPI bypass
 *
 * This file is included by:
 *  - zapret2.php (GUI page)
 *  - zapret2 rc.d script (via PHP CLI)
 *  - package XML hooks (install/deinstall/resync)
 */

if (!defined('ZAPRET2_INCLUDED')) {
    define('ZAPRET2_INCLUDED', true);
}

define('ZAPRET2_DVTWS_BIN',    '/usr/local/bin/dvtws2');
define('ZAPRET2_LUA_DIR',      '/usr/local/etc/zapret2');
define('ZAPRET2_CONF_DIR',     '/usr/local/etc/zapret2');
define('ZAPRET2_PROFILES_CONF','/usr/local/etc/zapret2/profiles.conf');
define('ZAPRET2_LOG_FILE',     '/var/log/zapret2.log');
define('ZAPRET2_STEER_LOG',    '/var/log/zapret2-steer.log');
define('ZAPRET2_PID_FILE',     '/var/run/zapret2.pid');
define('ZAPRET2_DIVERT_PORT',    990);
define('ZAPRET2_TAG',            'pfSense-pkg-zapret2');
define('ZAPRET2_DISCORD_HOSTLIST', '/usr/local/etc/zapret2/discord-hostlist.txt');
define('ZAPRET2_YOUTUBE_HOSTLIST', '/usr/local/etc/zapret2/youtube-hostlist.txt');
define('ZAPRET2_BLOB_DIR',         '/usr/local/etc/zapret2/blobs');
define('ZAPRET2_LIST_DIR',         '/usr/local/etc/zapret2/lists');
define('ZAPRET2_LIST_STOCK',       '/usr/local/share/zapret2/lists');
define('ZAPRET2_LIST_KEEP',        '/usr/local/etc/zapret2/lists/list-exclude.keep');
define('ZAPRET2_LIST_STAMP',       '/usr/local/etc/zapret2/state/list-exclude.stamp');
define('ZAPRET2_LIST_EXCLUDE_URL', 'https://raw.githubusercontent.com/StressOzz/Zapret-Manager/main/zapret-hosts-user-exclude.txt');
define('ZAPRET2_LIST_MAX',         5000);
define('ZAPRET2_STEER_ALIAS',      'zapret2_steer');
define('ZAPRET2_STEER_PLACEHOLDER', '192.0.2.1');
define('ZAPRET2_STEER_RULE',       'Zapret2 steer');
define('ZAPRET2_STEER_TABLE',      '/var/db/aliastables/zapret2_steer.txt');
define('ZAPRET2_STEER_STATUS',     '/usr/local/etc/zapret2/state/steer-status.json');
define('ZAPRET2_STEER_CRON',       '/usr/local/bin/php /usr/local/pkg/zapret2/includes/zapret2.inc steer-refresh');
define('ZAPRET2_STEER_LISTS',      ['user', 'google', 'video', 'discord']);
define('ZAPRET2_STEER_DOMAINS',    2000);
define('ZAPRET2_STEER_ADDRS',      10000);
define('ZAPRET2_WARP_DESCR',       'Zapret2 WARP');
define('ZAPRET2_WARP_GW',          'ZAPRET2_WARP');
define('ZAPRET2_WARP_DIR',         '/usr/local/etc/zapret2/warp');
define('ZAPRET2_WGCF_BIN',         '/usr/local/bin/wgcf');
define('ZAPRET2_WGCF_URL',         'https://github.com/ViRb3/wgcf/releases/download/v2.3.1/wgcf_2.3.1_freebsd_amd64');
define('ZAPRET2_WGCF_SHA',         '1d7742074215c7e4b4f574d0b5ab5675cd94e38e8ded88e1da29d9e681c746c3');
define('ZAPRET2_WG_INC',           '/usr/local/pkg/wireguard/includes/wg.inc');
define('ZAPRET2_LEARNED_FILE',     '/usr/local/etc/zapret2/state/learned.txt');
define('ZAPRET2_ORCH_STRATEGIES',  '/usr/local/etc/zapret2/state/orch-strategies.txt');
define('ZAPRET2_ORCH_REV',         '/usr/local/etc/zapret2/state/orch-strategies.rev');
define('ZAPRET2_ORCH_FETCH',       '/usr/local/share/zapret2/orch-strategies-fetch.sh');

// ---------------------------------------------------------------------------
// Config read/write
// ---------------------------------------------------------------------------

function zapret2_get_config(): array
{
    global $config;
    return $config['installedpackages']['zapret2']['config'][0] ?? [];
}

function zapret2_orch_settings(array $cfg): array
{
    $flag = static function (string $key, bool $default) use ($cfg): bool {
        if (!array_key_exists($key, $cfg)) {
            return $default;
        }
        return ($cfg[$key] ?? '') === 'on';
    };
    $count = static function (string $key, int $default) use ($cfg): int {
        $n = (int) ($cfg[$key] ?? $default);
        if ($n < 1 || $n > 20) {
            return $default;
        }
        return $n;
    };

    return [
        'strict'           => $flag('orch_strict', true),
        'debug'            => $flag('orch_debug', false),
        'discord_restart'  => $flag('orch_discord_restart', true),
        'discord_fails'    => $count('orch_discord_fails', 3),
        'lock_successes'   => $count('orch_lock_successes', 3),
        'unlock_fails'     => $count('orch_unlock_fails', 3),
    ];
}

function zapret2_save_config(array $cfg): void
{
    global $config;
    if (!is_array($config['installedpackages']['zapret2'] ?? null)) {
        $config['installedpackages']['zapret2'] = [];
    }
    if (!is_array($config['installedpackages']['zapret2']['config'] ?? null)) {
        $config['installedpackages']['zapret2']['config'] = [];
    }
    // Status → Services reads "enable", not the checkbox field "enabled".
    $cfg['enable'] = ($cfg['enabled'] ?? '') === 'on' ? 'on' : 'off';
    $config['installedpackages']['zapret2']['config'][0] = $cfg;
    zapret2_sync_tgproxy_enable($cfg);
    write_config('Zapret2: save configuration');
}

function zapret2_sync_tgproxy_enable(array $cfg): void
{
    global $config;
    if (!is_array($config['installedpackages']['zapret2_tgproxy'] ?? null)) {
        $config['installedpackages']['zapret2_tgproxy'] = [];
    }
    if (!is_array($config['installedpackages']['zapret2_tgproxy']['config'] ?? null)) {
        $config['installedpackages']['zapret2_tgproxy']['config'] = [];
    }
    if (!is_array($config['installedpackages']['zapret2_tgproxy']['config'][0] ?? null)) {
        $config['installedpackages']['zapret2_tgproxy']['config'][0] = [];
    }
    // An unknown service is reported as enabled. "off" is the value that
    // is_service_enabled() treats as disabled.
    $config['installedpackages']['zapret2_tgproxy']['config'][0]['enable'] =
        ($cfg['tgproxy_enabled'] ?? '') === 'on' ? 'on' : 'off';
}

// ---------------------------------------------------------------------------
// Input sanitization
// ---------------------------------------------------------------------------

function zapret2_sanitize_iface(string $raw): string
{
    // Interface names: letters, digits, underscores only
    return preg_replace('/[^a-zA-Z0-9_]/', '', $raw);
}

function zapret2_sanitize_domains(string $raw): array
{
    $lines   = preg_split('/[\r\n]+/', $raw);
    $domains = [];
    foreach ($lines as $line) {
        $domain = strtolower(trim($line));
        // Skip empty lines and comments
        if ($domain === '' || $domain[0] === '#') {
            continue;
        }
        // Basic domain validation: allow hostnames and wildcard prefix (*.example.com)
        $check = ltrim($domain, '*.');
        if (preg_match('/^[a-z0-9]([a-z0-9\-]*[a-z0-9])?(\.[a-z0-9]([a-z0-9\-]*[a-z0-9])?)*$/', $check)) {
            $domains[] = $domain;
        }
    }
    return $domains;
}

function zapret2_sanitize_args(string $raw): string
{
    // Strip null bytes and control characters; keep printable ASCII
    return preg_replace('/[^\x20-\x7E]/', '', trim($raw));
}

function zapret2_sanitize_port(int $port): int
{
    if ($port < 1 || $port > 65535) {
        return ZAPRET2_DIVERT_PORT;
    }
    return $port;
}

// ---------------------------------------------------------------------------
// Profile handling
// ---------------------------------------------------------------------------

/*
 * Built-in profile argument templates for dvtws2 Lua-based desync strategies.
 * These map to --lua-desync= arguments passed to dvtws2.
 * See also /usr/local/etc/zapret2/profiles.conf for documentation.
 */
function zapret2_get_profile_args(string $profile, array $cfg = []): array
{
    switch ($profile) {
        case 'safe':
            // Minimal impact: TCP stream splitting only
            return [
                '--lua-desync=multisplit',
            ];

        case 'default':
            // Balanced: multisplit + fake TLS with md5sig
            return [
                '--lua-desync=multisplit',
                '--lua-desync=fake:blob=fake_default_tls:tcp_md5',
            ];

        case 'multidisorder':
            // multidisorder with seqovl — effective on Rostelecom, Beeline, MTS
            return [
                '--lua-desync=multidisorder:pos=1,midsld:seqovl=1',
            ];

        case 'fake_disorder':
            // fake TLS + multidisorder — effective on some regional ISPs
            return [
                '--lua-desync=fake:blob=fake_default_tls:tcp_md5:repeats=11',
                '--lua-desync=multidisorder:pos=1,midsld',
            ];

        case 'wssize':
            // TCP window size reduction — works when fragment-based methods fail
            return [
                '--lua-desync=wssize_fixer:wsize=1:scale=6',
                '--lua-desync=multisplit:pos=midsld',
            ];

        case 'fake_aggressive':
            // Aggressive fake TLS with high repeat count + multidisorder — for stubborn DPI
            return [
                '--lua-desync=fake:blob=fake_default_tls:tcp_md5:repeats=15',
                '--lua-desync=multidisorder:pos=1,midsld',
            ];

        case 'syndata':
            // SYN packet with data — alternative when fragment-based methods are blocked
            return [
                '--lua-desync=syndata',
                '--lua-desync=multisplit:pos=host',
            ];

        case 'wssize_disorder':
            // Window size reduction combined with multidisorder — combo method
            return [
                '--lua-desync=wssize_fixer:wsize=1:scale=6',
                '--lua-desync=multidisorder:pos=1,midsld:seqovl=1',
            ];

        case 'tls_clone':
            // TLS Client Hello clone — mirrors the handshake to confuse stateful DPI
            return [
                '--lua-desync=tls_client_hello_clone',
                '--lua-desync=multisplit:pos=midsld',
            ];

        case 'custom':
            // User-supplied raw arguments — used verbatim (validated for printable chars only)
            $raw = zapret2_sanitize_args($cfg['custom_args'] ?? '');
            return $raw !== '' ? [$raw] : [];

        default:
            return [];
    }
}

/**
 * GUI labels. Flowseal presets are translations of
 * https://github.com/flowseal/zapret-discord-youtube onto dvtws2
 * (multi-profile --lua-desync, per zapret2UI Combo/PresetService).
 */
function zapret2_profile_labels(): array
{
    $labels = [];
    foreach (zapret2_flowseal_specs() as $id => $spec) {
        $labels[$id] = $spec['label'];
    }
    $labels += [
        'safe'            => 'Legacy — multisplit only',
        'default'         => 'Legacy — multisplit + fake TLS',
        'multidisorder'   => 'Legacy — multidisorder + seqovl',
        'fake_disorder'   => 'Legacy — fake TLS + multidisorder',
        'wssize'          => 'Legacy — window size reduction',
        'fake_aggressive' => 'Legacy — fake TLS ×15 + multidisorder',
        'syndata'         => 'Legacy — SYN data',
        'wssize_disorder' => 'Legacy — window size + multidisorder',
        'tls_clone'       => 'Legacy — TLS ClientHello clone',
        'custom'          => 'Custom — specify arguments manually',
    ];
    return $labels;
}

function zapret2_is_flowseal_profile(string $profile): bool
{
    return isset(zapret2_flowseal_specs()[$profile]);
}

function zapret2_blob_arg(string $name, string $file): string
{
    return '--blob=' . $name . ':@' . ZAPRET2_BLOB_DIR . '/' . $file;
}

function zapret2_list_arg(string $flag, string $file): string
{
    return $flag . '=' . ZAPRET2_LIST_DIR . '/' . $file;
}

/**
 * dvtws2 treats an empty hostlist file as every name. Return no argument then,
 * so a cleared list cannot pin or exclude the whole divert.
 *
 * @return array<int, string>
 */
function zapret2_list_opt(string $flag, string $file): array
{
    zapret2_list_import_keep();
    $files = [$file];
    $userFile = zapret2_list_user_file_for($file);
    if ($userFile !== '') {
        $files[] = $userFile;
    }
    $args = [];
    foreach ($files as $one) {
        if (zapret2_list_count($one) < 1) {
            continue;
        }
        $args[] = zapret2_list_arg($flag, $one);
    }
    return $args;
}

function zapret2_local_cidrs(): array
{
    // Names in list-exclude.txt do not match a numeric Host like 192.168.0.1.
    return [
        '0.0.0.0/8',
        '10.0.0.0/8',
        '127.0.0.0/8',
        '169.254.0.0/16',
        '172.16.0.0/12',
        '192.168.0.0/16',
        '::1/128',
        'fc00::/7',
        'fe80::/10',
    ];
}

function zapret2_local_ipset_arg(): string
{
    return '--ipset-ip=' . implode(',', zapret2_local_cidrs());
}

function zapret2_ipfw_load_local_table(): void
{
    mwexec('ipfw table 2 flush 2>/dev/null; true');
    foreach (zapret2_local_cidrs() as $cidr) {
        mwexec('ipfw table 2 add ' . $cidr . ' 2>/dev/null; true');
    }
}

function zapret2_flowseal_globals(): array
{
    return [
        '--ctrack-disable=0',
        '--ipcache-lifetime=8400',
        '--ipcache-hostname=1',
        "--lua-init=fake_default_tls = tls_mod(fake_default_tls,'rnd,rndsni')",
        zapret2_blob_arg('tls_google', 'tls_clienthello_www_google_com.bin'),
        zapret2_blob_arg('quic_google', 'quic_initial_www_google_com.bin'),
        zapret2_blob_arg('tls_vk', 'tls_clienthello_vk_com.bin'),
        zapret2_blob_arg('quic_vk', 'quic_initial_vk_com.bin'),
        zapret2_blob_arg('stun', 'stun.bin'),
        zapret2_blob_arg('stun2', 'stun2.bin'),
        zapret2_blob_arg('tls_sferum', 'tls_clienthello_www_sferum_ru.bin'),
        zapret2_blob_arg('tls_sochi', 'tls_clienthello_sochi_park.bin'),
    ];
}

/**
 * @return array<string, array{label:string, mode:string, discord?:array, youtube?:array, other?:array, voice?:array}>
 */
function zapret2_flowseal_specs(): array
{
    $hfsGoogle = ['--lua-desync=hostfakesplit:host=www.google.com:tcp_ts=-1000:tcp_md5:repeats=4'];
    $hfsVk     = ['--lua-desync=hostfakesplit:host=vk.com:tcp_ts=-1000:tcp_md5:repeats=4'];
    $ytFake    = [
        '--lua-desync=fake:blob=tls_google:tcp_md5:tcp_seq=-10000:repeats=6',
        '--lua-desync=multidisorder:pos=1,midsld',
    ];
    $sferum = static function (string $first): array {
        return [
            '--lua-desync=fake:blob=' . $first . ':tcp_ts=-1000:repeats=8',
            '--lua-desync=fake:blob=tls_sferum:tcp_ts=-1000:repeats=8',
            '--lua-desync=multisplit:pos=1,midsld:seqovl=664:seqovl_pattern=tls_sferum:optional',
        ];
    };
    $voiceDefault = ['--lua-desync=fake:blob=quic_google:ip_autottl=-2,3-20:ip6_autottl=-2,3-20:repeats=2'];
    $voiceVk      = ['--lua-desync=fake:blob=quic_vk:repeats=6'];
    $alt11Discord = [
        '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6',
        '--lua-desync=multisplit:pos=1,midsld:seqovl=681:seqovl_pattern=tls_google:optional',
    ];
    $altFakeSplit = [
        '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6',
        '--lua-desync=fakedsplit:tcp_ts=-1000',
    ];
    $mail = [
        '--lua-desync=fake:blob=tls_sochi:tcp_ts=-1000:repeats=5',
        '--lua-desync=fake:blob=stun2:tcp_ts=-1000:repeats=5',
        '--lua-desync=hostfakesplit:host=mail.ru:tcp_ts=-1000:repeats=5:nofake2',
    ];

    return [
        'fs_orch' => [
            'label' => 'Orchestrator — learns a strategy per site',
            'mode'  => 'orchestrator',
        ],
        'z2_preset' => [
            'label' => 'Zapret2 preset — YouTube list, then the rest',
            'mode'  => 'wiki',
        ],
        'fs_combo' => [
            'label'   => 'Flowseal — start here (hostfakesplit + YouTube fake)',
            'mode'    => 'combo',
            'discord' => $hfsGoogle,
            'youtube' => $ytFake,
            'other'   => $hfsGoogle,
            'voice'   => $voiceDefault,
        ],
        'fs_vk' => [
            'label'   => 'Flowseal — VK disguise (hostfakesplit vk.com)',
            'mode'    => 'combo',
            'discord' => $hfsVk,
            'youtube' => $ytFake,
            'other'   => $hfsVk,
            'voice'   => $voiceDefault,
        ],
        'fs_alt10' => [
            'label'   => 'Flowseal ALT10 — double fake + TCP timestamp',
            'mode'    => 'combo',
            'discord' => [
                '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6',
                '--lua-desync=fake:blob=tls_vk:tcp_ts=-1000:repeats=6',
            ],
            'youtube' => ['--lua-desync=fake:blob=tls_google:tcp_ts=-1000:ip_id=zero:repeats=6'],
            'other'   => [
                '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6',
                '--lua-desync=fake:blob=tls_vk:tcp_ts=-1000:repeats=6',
            ],
            'voice'   => $voiceVk,
        ],
        'fs_alt11' => [
            'label'   => 'Flowseal ALT11 — fake + seqovl overlap',
            'mode'    => 'combo',
            'discord' => $alt11Discord,
            'youtube' => [
                '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6',
                '--lua-desync=multisplit:pos=1,midsld:seqovl=681:seqovl_pattern=tls_google:ip_id=zero:optional',
            ],
            'other'   => [
                '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6',
                '--lua-desync=multisplit:pos=1,midsld:seqovl=664:seqovl_pattern=tls_google:optional',
            ],
            'voice'   => $voiceVk,
        ],
        'fs_alt11_sferum' => [
            'label'   => 'Flowseal ALT11 — Sferum disguise',
            'mode'    => 'combo',
            'discord' => $sferum('stun2'),
            'youtube' => [
                '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:ip_id=zero:repeats=8',
                '--lua-desync=multisplit:pos=1,midsld:seqovl=681:seqovl_pattern=tls_google:ip_id=zero:optional',
            ],
            'other'   => $sferum('stun2'),
            'voice'   => $voiceVk,
        ],
        'fs_alt12' => [
            'label'   => 'Flowseal ALT12 — Sferum + hostfakesplit',
            'mode'    => 'combo',
            'discord' => $sferum('stun'),
            'youtube' => ['--lua-desync=hostfakesplit:host=www.google.com:tcp_ts=-1000:ip_id=zero'],
            'other'   => $sferum('stun'),
            'voice'   => $voiceVk,
        ],
        'fs_alt13' => [
            'label'   => 'Flowseal ALT13 — Mail.ru disguise',
            'mode'    => 'combo',
            'discord' => $mail,
            'youtube' => ['--lua-desync=hostfakesplit:host=www.google.com:tcp_ts=-1000'],
            'other'   => $mail,
            'voice'   => $voiceVk,
        ],
        'fs_general' => [
            'label'   => 'Flowseal general — multisplit seqovl',
            'mode'    => 'combo',
            'discord' => ['--lua-desync=multisplit:pos=2:seqovl=681:seqovl_pattern=tls_google:optional'],
            'youtube' => ['--lua-desync=multisplit:pos=2:seqovl=681:seqovl_pattern=tls_google:ip_id=zero:optional'],
            'other'   => ['--lua-desync=multisplit:pos=2:seqovl=568:seqovl_pattern=tls_google:optional'],
            'voice'   => $voiceDefault,
        ],
        'fs_alt' => [
            'label'   => 'Flowseal ALT — fake + fakedsplit',
            'mode'    => 'combo',
            'discord' => $altFakeSplit,
            'youtube' => $altFakeSplit,
            'other'   => $altFakeSplit,
            'voice'   => $voiceDefault,
        ],
        'fs_wssize' => [
            'label'   => 'Flowseal — TCP window (wssize)',
            'mode'    => 'combo',
            'discord' => [
                '--lua-desync=multisplit:pos=2,midsld-2:seqovl=1:seqovl_pattern=tls_google:optional',
                '--lua-desync=wssize_fixer:wsize=1:scale=6',
            ],
            'youtube' => $ytFake,
            'other'   => [
                '--lua-desync=multisplit:pos=2,midsld-2:seqovl=1:seqovl_pattern=tls_google:optional',
                '--lua-desync=wssize_fixer:wsize=1:scale=6',
            ],
            'voice'   => $voiceDefault,
        ],
        'fs_voice' => [
            'label' => 'Flowseal — Discord voice only',
            'mode'  => 'voice',
        ],
        'fs_circular' => [
            'label' => 'Flowseal — Discord adaptive (circular)',
            'mode'  => 'circular',
        ],
    ];
}

function zapret2_flowseal_combo_argv(array $discord, array $youtube, array $other, array $voice): array
{
    $discordList = zapret2_list_opt('--hostlist', 'list-discord.txt');
    $googleLists = zapret2_list_group(['list-google.txt', 'list-user.txt']);
    $excludeList = zapret2_list_opt('--hostlist-exclude', 'list-exclude.txt');
    $http = array_merge(
        ['--filter-tcp=80', '--filter-l7=http'],
        $excludeList,
        [
            '--out-range=-d10', '--payload=http_req',
            '--lua-desync=fake:blob=fake_default_http:ip_autottl=-2,3-20:ip6_autottl=-2,3-20:tcp_md5',
            '--lua-desync=fakedsplit:ip_autottl=-2,3-20:ip6_autottl=-2,3-20:tcp_md5',
        ]
    );
    $discordTcp = $discordList === [] ? [] : array_merge(
        ['--new', '--filter-tcp=443-65535', '--filter-l7=tls'],
        $discordList,
        ['--out-range=-d10', '--payload=tls_client_hello'],
        $discord
    );
    $youtubeTcp = $googleLists === [] ? [] : array_merge(
        ['--new', '--filter-tcp=443-65535', '--filter-l7=tls'],
        $googleLists,
        ['--out-range=-d10', '--payload=tls_client_hello'],
        $youtube
    );
    $otherTcp = array_merge(
        ['--new', '--filter-tcp=443-65535', '--filter-l7=tls'],
        $excludeList,
        ['--out-range=-d10', '--payload=tls_client_hello'],
        $other
    );
    $youtubeQuic = $googleLists === [] ? [] : array_merge(
        ['--new', '--filter-udp=443-65535', '--filter-l7=quic'],
        $googleLists,
        ['--payload=quic_initial', '--lua-desync=fake:blob=quic_google:repeats=11']
    );
    $discordQuic = $discordList === [] ? [] : array_merge(
        ['--new', '--filter-udp=443-65535', '--filter-l7=quic'],
        $discordList,
        ['--payload=quic_initial', '--lua-desync=fake:blob=quic_google:repeats=11']
    );

    return array_merge(
        zapret2_flowseal_globals(),
        $http,
        $discordTcp,
        $youtubeTcp,
        $otherTcp,
        $youtubeQuic,
        $discordQuic,
        [
            '--new',
            '--filter-udp=443-65535', '--filter-l7=quic',
        ],
        $excludeList,
        [
            '--payload=quic_initial',
            '--lua-desync=fake:blob=fake_default_quic:repeats=6',
            '--new',
            '--filter-udp=19294-19344,50000-65535', '--filter-l7=discord,stun',
        ],
        $voice
    );
}

function zapret2_wiki_argv(): array
{
    // The six-profile example from the Zapret2 preset notes, without Windows
    // capture flags. YouTube is matched first; everything else is the next profile.
    $youtube = zapret2_list_group(['list-google.txt', 'list-user.txt']);
    $skipExclude = zapret2_list_opt('--hostlist-exclude', 'list-exclude.txt');
    $ttl = 'ip_autottl=-2,3-20:ip6_autottl=-2,3-20';
    $youtubeTls = $youtube === [] ? [] : array_merge(
        [
            '--new',
            '--name=YouTube TLS',
            '--filter-tcp=443', '--filter-l7=tls',
        ],
        $youtube,
        [
            '--out-range=-d10', '--payload=tls_client_hello',
            '--lua-desync=fake:blob=fake_default_tls:tcp_md5:repeats=11:tls_mod=rnd,dupsid,sni=www.google.com',
            '--lua-desync=multidisorder:pos=1,midsld',
        ]
    );
    $youtubeQuic = $youtube === [] ? [] : array_merge(
        [
            '--new',
            '--name=YouTube QUIC',
            '--filter-udp=443', '--filter-l7=quic',
        ],
        $youtube,
        [
            '--out-range=-d10', '--payload=quic_initial',
            '--lua-desync=fake:blob=quic_google:repeats=11',
        ]
    );

    return array_merge(
        zapret2_flowseal_globals(),
        [
            '--blob=zero:0x00000000000000000000000000000000',
            '--name=HTTP',
            '--filter-tcp=80', '--filter-l7=http',
        ],
        $skipExclude,
        [
            '--out-range=-d10', '--payload=http_req',
            '--lua-desync=fake:blob=fake_default_http:' . $ttl . ':tcp_md5',
            '--lua-desync=fakedsplit:' . $ttl . ':tcp_md5',
        ],
        $youtubeTls,
        [
            '--new',
            '--name=Other TLS',
            '--filter-tcp=443-65535', '--filter-l7=tls',
        ],
        $skipExclude,
        [
            '--out-range=-d10', '--payload=tls_client_hello',
            '--lua-desync=fake:blob=fake_default_tls:tcp_md5:tcp_seq=-10000:repeats=6',
            '--lua-desync=multidisorder:pos=midsld',
        ],
        $youtubeQuic,
        [
            '--new',
            '--name=Other QUIC',
            '--filter-udp=443-65535', '--filter-l7=quic',
        ],
        $skipExclude,
        [
            '--out-range=-d10', '--payload=quic_initial',
            '--lua-desync=fake:blob=fake_default_quic:repeats=11',
            '--new',
            '--name=Discord and STUN',
            '--filter-udp=443-65535', '--filter-l7=discord,stun',
            '--out-range=-d10', '--payload=stun,discord_ip_discovery',
            '--lua-desync=fake:blob=zero:repeats=2',
        ]
    );
}

function zapret2_orchestrator_argv(): array
{
    $excludeArgs = zapret2_list_opt('--hostlist', 'list-exclude.txt');
    $skipExclude = zapret2_list_opt('--hostlist-exclude', 'list-exclude.txt');
    // An empty hostlist file matches every flow in dvtws2. Omit a pin
    // instead of handing it a blank list. My names stay off the other pins
    // so their own choice, or the rotator, still wins.
    $userSkip = zapret2_list_opt('--hostlist-exclude', 'list-user.txt')[0] ?? '';
    $listPins = zapret2_orch_list_pins($userSkip);
    $videoChoice = zapret2_list_profile_effective('video');
    $videoHosts = zapret2_list_opt('--hostlist', 'list-googlevideo.txt');
    $excludeTcp = [];
    $excludeUdp = [];
    if ($excludeArgs !== []) {
        $excludeTcp = array_merge(['--filter-tcp=80,443-65535'], $excludeArgs, $userSkip === '' ? [] : [$userSkip], ['--lua-desync=pass']);
        $excludeUdp = array_merge(['--filter-udp=443-65535'], $excludeArgs, $userSkip === '' ? [] : [$userSkip], ['--lua-desync=pass']);
    }
    $quicVideo = ($videoChoice === 'window' && $videoHosts !== [])
        ? array_merge(
            ['--new', '--filter-udp=443-65535', '--filter-l7=quic'],
            $videoHosts,
            $userSkip === '' ? [] : [$userSkip],
            ['--payload=quic_initial', '--lua-desync=fake:blob=quic_google:repeats=11']
        )
        : [];
    // key= splits the memory of http/tls/quic/discord so a restart restores the right one.
    // pfSense diverts outbound only. The handshake ACK is not a success: z2_success_detector
    // waits for a reply after the request, and a stall or client RST counts as a failure.
    $circular = static function (string $key): string {
        return '--lua-desync=circular:fails=3:time=60:retrans=3:maxseq=4096:inseq=2048:udp_out=0'
            . ':success_detector=z2_success_detector:failure_detector=z2_failure_detector'
            . ':key=' . $key;
    };
    // Other traffic is every name that is not on My names, Google, Video CDN, or Discord.
    // rotate keeps today's catch-all. A preset or pass is a profile with hostlist-exclude,
    // so it matches only after the name is known and is not on those lists. The nameless
    // catch-all stays circular: a hostlist profile skips the first packet, and that packet
    // has to be desynced or DPI sees the ClientHello before a list profile can take over.
    // When every list is empty, other traffic is the whole divert, so it replaces the catch-all.
    $otherChoice = zapret2_list_profile_effective('other');
    $otherExcludes = $otherChoice === 'rotate' ? [] : zapret2_orch_listed_excludes();
    $otherCoversAll = $otherChoice !== 'rotate' && $otherExcludes === [];
    $otherHttp = [];
    $httpSkip = $skipExclude;
    $httpTail = [
        '--out-range=-s34228',
        $circular('http'),
        '--out-range=-d10', '--payload=http_req',
    ];
    $httpChannel = zapret2_orch_channel('http');
    $otherTls = [];
    $tlsCircular = [
        '--new',
        '--filter-tcp=443-65535', '--filter-l7=tls',
        '--out-range=-s34228',
        $circular('tls'),
        '--out-range=-d10', '--payload=tls_client_hello',
    ];
    $tlsChannel = zapret2_orch_channel('tls');
    $otherQuic = [];
    $quicCircular = [
        '--new',
        '--filter-udp=443-65535', '--filter-l7=quic',
        '--out-range=-n32',
        $circular('quic'),
        '--payload=quic_initial',
    ];
    $quicChannel = zapret2_orch_channel('quic');
    if ($otherChoice !== 'rotate') {
        $otherTlsProfile = zapret2_orch_other_tls_argv($otherChoice, $otherExcludes);
        if ($otherTlsProfile === []) {
            $otherChoice = 'rotate';
        } elseif ($otherCoversAll) {
            $httpSkip = [];
            $httpTail = ['--lua-desync=pass'];
            $httpChannel = [];
            $tlsCircular = array_merge(['--new'], $otherTlsProfile);
            $tlsChannel = [];
            $quicCircular = [
                '--new',
                '--filter-udp=443-65535', '--filter-l7=quic',
                '--lua-desync=pass',
            ];
            $quicChannel = [];
        } else {
            $otherHttp = array_merge(
                ['--filter-tcp=80', '--filter-l7=http'],
                $otherExcludes,
                ['--lua-desync=pass', '--new']
            );
            $otherTls = array_merge(['--new'], $otherTlsProfile);
            $otherQuic = array_merge(
                ['--new', '--filter-udp=443-65535', '--filter-l7=quic'],
                $otherExcludes,
                ['--lua-desync=pass']
            );
        }
    }

    return array_merge(
        zapret2_flowseal_globals(),
        zapret2_orch_extra_blobs(),
        [
        // Local, loopback and link-local addresses. list-exclude.txt is names only,
        // so a request to 192.168.0.1 would otherwise reach circular.
        '--filter-tcp=80,443-65535', zapret2_local_ipset_arg(), '--lua-desync=pass',
        '--new',
        '--filter-udp=443-65535', zapret2_local_ipset_arg(), '--lua-desync=pass',
        '--new',
        // Banks, government, Yandex, VK, stores: do not touch.
        // My names are excluded here so they still reach the rotator.
        // An empty Exclusions file is omitted: dvtws2 would pass every name.
        ],
        $excludeTcp === [] ? [] : array_merge($excludeTcp, ['--new'], $excludeUdp, ['--new']),
        $otherHttp,
        [
        // HTTP. circular watches the stream; only the strategies stay on http_req.
        '--filter-tcp=80', '--filter-l7=http',
        ],
        $httpSkip,
        $httpTail,
        $httpChannel,
        // Pinned lists (My names, Google, Video CDN, Discord). Each one is
        // skipped when that list is set to rotate or is empty. My names are
        // excluded from the other pins. Exclusions already passed above.
        $listPins,
        $otherTls,
        $tlsCircular,
        // No hostlist on the circular profile. A Chrome ClientHello is larger than
        // one packet, and the name is only known at the end. A hostlist filter lets
        // the first packet out untouched, so DPI sees googlevideo before any strategy
        // runs. circular keeps a wide out-range so ACK growth after the hello can lock;
        // strategies below still only rewrite tls_client_hello.
        $tlsChannel,
        $quicVideo,
        $otherQuic,
        $quicCircular,
        $quicChannel,
        [
        '--new',
        '--filter-udp=19294-19344,50000-65535', '--filter-l7=discord,stun',
        '--out-range=-n32',
        $circular('discord'),
        ],
        zapret2_orch_channel('discord')
    );
}

function zapret2_orch_window_argv(array $hostlists, string $userSkip): array
{
    // The SYN must be visible, so this profile has no filter-l7. wssize_fixer
    // advertises a tiny window, then restores the client's real window after
    // the first payload. Plain wssize leaves the download slow.
    $hello = [];
    foreach (zapret2_orch_channel('video') as $line) {
        if (preg_match('/^--lua-desync=wssize(_fixer)?/', $line)) {
            continue;
        }
        $hello[] = $line;
    }
    if ($hello === []) {
        $hello[] = '--lua-desync=multidisorder:pos=1,midsld-1:ip_id=zero';
    }
    $argv = array_merge(['--filter-tcp=443-65535'], $hostlists);
    if ($userSkip !== '') {
        $argv[] = $userSkip;
    }
    // No out-range here. The fixer has to rewrite the window on later ACKs,
    // after the handshake, or the download stays slow.
    $argv[] = '--lua-desync=wssize_fixer:wsize=1:scale=1';
    $argv[] = '--out-range=-d10';
    $argv[] = '--payload=tls_client_hello';
    foreach ($hello as $line) {
        $argv[] = $line;
    }
    return $argv;
}

function zapret2_orch_tls_strategy_lines(string $id): array
{
    foreach (zapret2_orch_order_groups('tls') as $group) {
        if (zapret2_orch_strategy_id($group) !== $id) {
            continue;
        }
        $lines = [];
        foreach ($group as $line) {
            $stripped = preg_replace('/:strategy=\d+/', '', $line);
            if (is_string($stripped) && $stripped !== '') {
                $lines[] = $stripped;
            }
        }
        return $lines;
    }
    return [];
}

function zapret2_orch_pinned_tls_argv(array $hostlists, string $userSkip, array $lines): array
{
    $argv = array_merge(['--filter-tcp=443-65535', '--filter-l7=tls'], $hostlists);
    if ($userSkip !== '') {
        $argv[] = $userSkip;
    }
    $argv[] = '--out-range=-d10';
    $argv[] = '--payload=tls_client_hello';
    foreach ($lines as $line) {
        $argv[] = $line;
    }
    return $argv;
}

function zapret2_orch_list_pins(string $userSkip): array
{
    $pins = [];
    foreach (zapret2_list_profile_ids() as $id) {
        $choice = zapret2_list_profile_effective($id);
        if ($choice === 'rotate') {
            continue;
        }
        $file = zapret2_list_catalog()[$id]['file'] ?? '';
        $hostArgs = $file === '' ? [] : zapret2_list_opt('--hostlist', $file);
        if ($hostArgs === []) {
            continue;
        }
        $skip = $id === 'user' ? '' : $userSkip;
        if ($choice === 'window') {
            $block = zapret2_orch_window_argv($hostArgs, $skip);
        } else {
            $lines = zapret2_orch_tls_strategy_lines($choice);
            if ($lines === []) {
                continue;
            }
            $block = zapret2_orch_pinned_tls_argv($hostArgs, $skip, $lines);
        }
        $pins = array_merge($pins, ['--new'], $block);
    }
    return $pins;
}

/**
 * Exclude every named list, including the user overlay files. An empty file is
 * omitted: dvtws2 would treat it as every name and this profile would match nothing.
 *
 * @return array<int, string>
 */
function zapret2_orch_listed_excludes(): array
{
    $args = [];
    foreach (zapret2_list_profile_ids() as $id) {
        $file = zapret2_list_catalog()[$id]['file'] ?? '';
        if ($file === '') {
            continue;
        }
        $args = array_merge($args, zapret2_list_opt('--hostlist-exclude', $file));
    }
    return $args;
}

/**
 * TLS for names that are not on a list. $excludes empty means there is no list
 * to protect, so the profile has no hostlist and becomes the catch-all.
 *
 * @param array<int, string> $excludes
 * @return array<int, string>
 */
function zapret2_orch_other_tls_argv(string $choice, array $excludes): array
{
    if ($choice === 'pass') {
        return array_merge(
            ['--filter-tcp=443-65535', '--filter-l7=tls'],
            $excludes,
            ['--lua-desync=pass']
        );
    }
    $lines = zapret2_orch_tls_strategy_lines($choice);
    if ($lines === []) {
        return [];
    }
    $argv = array_merge(['--filter-tcp=443-65535', '--filter-l7=tls'], $excludes);
    $argv[] = '--out-range=-d10';
    $argv[] = '--payload=tls_client_hello';
    foreach ($lines as $line) {
        $argv[] = $line;
    }
    return $argv;
}

function zapret2_orch_builtin_strategies(): array
{
    return [
        'http' => [
            '--lua-desync=fake:blob=fake_default_http:tcp_md5:strategy=1',
            '--lua-desync=multisplit:pos=method+2:strategy=2',
            '--lua-desync=fakedsplit:tcp_md5:strategy=3',
        ],
        'tls' => [
            '--lua-desync=hostfakesplit:host=www.google.com:tcp_ts=-1000:tcp_md5:repeats=4:strategy=1',
            '--lua-desync=hostfakesplit:host=vk.com:tcp_ts=-1000:tcp_md5:repeats=4:strategy=2',
            '--lua-desync=fake:blob=tls_google:tcp_md5:tcp_seq=-10000:repeats=6:strategy=3',
            '--lua-desync=multidisorder:pos=1,midsld:strategy=3',
            '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6:strategy=4',
            '--lua-desync=fake:blob=tls_vk:tcp_ts=-1000:repeats=6:strategy=4',
            '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6:strategy=5',
            '--lua-desync=multisplit:pos=1,midsld:seqovl=681:seqovl_pattern=tls_google:optional:strategy=5',
            '--lua-desync=multisplit:pos=2:seqovl=681:seqovl_pattern=tls_google:optional:strategy=6',
            '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6:strategy=7',
            '--lua-desync=fakedsplit:tcp_ts=-1000:strategy=7',
        ],
        'quic' => [
            '--lua-desync=fake:blob=quic_google:repeats=11:strategy=1',
            '--lua-desync=fake:blob=quic_vk:repeats=6:strategy=2',
            '--lua-desync=fake:blob=fake_default_quic:repeats=6:strategy=3',
        ],
        'discord' => [
            '--lua-desync=fake:blob=quic_google:ip_autottl=-2,3-20:ip6_autottl=-2,3-20:repeats=2:strategy=1',
            '--lua-desync=fake:blob=quic_vk:repeats=6:strategy=2',
        ],
    ];
}

function zapret2_orch_strategy_ok(string $line): bool
{
    if (!preg_match('/^--lua-desync=([a-z_]+)(?::[A-Za-z0-9_.=+,:-]+)?$/', $line, $match)) {
        return false;
    }
    return in_array($match[1], [
        'fake', 'multisplit', 'multidisorder', 'fakedsplit', 'hostfakesplit',
        'syndata', 'wssize', 'wssize_fixer', 'pass', 'send', 'udplen', 'pktmod', 'fakeddisorder',
    ], true);
}

function zapret2_orch_read_strategies(): array
{
    $out = [
        'http' => [], 'tls' => [], 'quic' => [], 'discord' => [], 'video' => [], 'blobs' => [],
        'label' => ['http' => [], 'tls' => [], 'quic' => [], 'discord' => []],
    ];
    if (!is_file(ZAPRET2_ORCH_STRATEGIES)) {
        return $out;
    }
    $section = '';
    $pendingName = '';
    $builtin = [
        'fake_default_http', 'fake_default_tls', 'fake_default_quic',
        'tls_google', 'quic_google', 'tls_vk', 'quic_vk',
        'stun', 'stun2', 'tls_sferum', 'tls_sochi',
    ];
    foreach (file(ZAPRET2_ORCH_STRATEGIES, FILE_IGNORE_NEW_LINES) ?: [] as $line) {
        $line = trim($line);
        if ($line === '' || $line[0] === '#') {
            if (preg_match('/^#\s*name=(.*)$/', $line, $match)) {
                $pendingName = trim($match[1]);
            }
            continue;
        }
        if (preg_match('/^\[(http|tls|quic|discord|video|blobs)]$/', $line, $match)) {
            $section = $match[1];
            $pendingName = '';
            continue;
        }
        if ($section === 'blobs' && preg_match('/^([A-Za-z0-9_]+)=(0x[0-9A-Fa-f]{2,8192}|[A-Za-z0-9._-]+\.bin)$/', $line, $match)) {
            if (in_array($match[1], $builtin, true)) {
                continue;
            }
            if (str_starts_with($match[2], '0x')) {
                $out['blobs'][] = '--blob=' . $match[1] . ':' . $match[2];
                continue;
            }
            if (str_contains($match[2], '..')) {
                continue;
            }
            $path = ZAPRET2_BLOB_DIR . '/' . $match[2];
            if (is_file($path)) {
                $out['blobs'][] = '--blob=' . $match[1] . ':@' . $path;
            }
            continue;
        }
        if (isset($out[$section]) && $section !== 'blobs' && $section !== 'label' && zapret2_orch_strategy_ok($line)) {
            $out[$section][] = $line;
            if (isset($out['label'][$section])) {
                $out['label'][$section][] = $pendingName;
            }
        }
    }
    return $out;
}

function zapret2_orch_strategy_rank(array $group): int
{
    $text = implode("\n", $group);
    $fake = str_contains($text, '--lua-desync=fake:') || str_contains($text, '--lua-desync=hostfakesplit:');
    $split = str_contains($text, '--lua-desync=multisplit:')
        || str_contains($text, '--lua-desync=multidisorder:')
        || str_contains($text, '--lua-desync=fakedsplit:')
        || str_contains($text, '--lua-desync=fakeddisorder:');
    // Flowseal presets send a fake ClientHello and then split the real one.
    if ($fake && $split) {
        return 0;
    }
    // A split, disorder or syndata still changes the handshake. A bare resend does not.
    if ($split || str_contains($text, '--lua-desync=syndata:') || str_contains($text, '--lua-desync=hostfakesplit:')) {
        return 1;
    }

    return 2;
}

function zapret2_orch_split_groups(array $lines): array
{
    $groups = [];
    $current = [];
    $currentN = null;
    $flush = static function () use (&$groups, &$current, &$currentN): void {
        if ($current === []) {
            return;
        }
        $groups[] = $current;
        $current = [];
        $currentN = null;
    };
    foreach ($lines as $line) {
        if (!preg_match('/(?:^|:)strategy=(\d+)/', $line, $match)) {
            $flush();
            $groups[] = [$line];
            continue;
        }
        $n = (int) $match[1];
        if ($currentN !== null && $n !== $currentN) {
            $flush();
        }
        $currentN = $n;
        $current[] = $line;
    }
    $flush();

    return $groups;
}

function zapret2_orch_group_body(array $group): string
{
    $lines = [];
    foreach ($group as $line) {
        $lines[] = preg_replace('/:strategy=\d+/', '', $line);
    }

    return implode("\n", $lines);
}

function zapret2_orch_strategy_id(array $group): string
{
    return substr(sha1(zapret2_orch_group_body($group)), 0, 12);
}

function zapret2_orch_group_brief(array $group): string
{
    $verbs = [];
    foreach ($group as $line) {
        if (preg_match('/^--lua-desync=([a-z_]+)/', $line, $match)) {
            $verbs[$match[1]] = true;
        }
    }
    $brief = implode(' + ', array_keys($verbs));

    return $brief !== '' ? $brief : 'strategy';
}

function zapret2_orch_group_detail(array $group): string
{
    $parts = [];
    foreach ($group as $line) {
        if (!preg_match('/^--lua-desync=([a-z_]+)(?::(.*))?$/', $line, $match)) {
            continue;
        }
        $bits = [$match[1]];
        foreach (explode(':', $match[2] ?? '') as $arg) {
            if (!preg_match('/^(blob|sni|host|seqovl|seqovl_pattern|pos|repeats|tls_mod)=(.+)$/', $arg, $kv)) {
                continue;
            }
            $value = $kv[2];
            if ($kv[1] === 'pos' && strlen($value) > 28) {
                $value = substr($value, 0, 25) . '...';
            }
            $bits[] = $kv[1] === 'blob' ? $value : ($kv[1] . '=' . $value);
        }
        $parts[] = implode(' ', $bits);
    }
    $name = implode(' + ', $parts);

    return $name !== '' ? $name : zapret2_orch_group_brief($group);
}

function zapret2_orch_known_names(): array
{
    static $map = null;
    if ($map !== null) {
        return $map;
    }
    $map = [];
    $loaded = zapret2_orch_read_strategies();
    foreach (array_keys(zapret2_orch_channels()) as $channel) {
        $lines = $loaded[$channel] ?? [];
        $labels = $loaded['label'][$channel] ?? [];
        $offset = 0;
        foreach (zapret2_orch_split_groups($lines) as $group) {
            $label = '';
            $count = count($group);
            for ($i = 0; $i < $count; $i++) {
                $candidate = trim((string) ($labels[$offset + $i] ?? ''));
                if ($candidate !== '') {
                    $label = $candidate;
                    break;
                }
            }
            $offset += $count;
            if ($label !== '') {
                $map[zapret2_orch_strategy_id($group)] = $label;
            }
        }
    }

    return $map;
}

function zapret2_orch_group_name(array $group): string
{
    $known = zapret2_orch_known_names()[zapret2_orch_strategy_id($group)] ?? '';
    if ($known !== '') {
        return $known;
    }

    return zapret2_orch_group_detail($group);
}

function zapret2_orch_rank_groups(array $groups, string $channel = ''): array
{
    $ranked = [];
    foreach ($groups as $index => $group) {
        $name = zapret2_orch_group_name($group);
        // HTTPS starts with Flowseal profiles named Domain TLS, then the usual rank.
        $lead = ($channel === 'tls' && stripos($name, 'Domain TLS') !== false) ? 0 : 1;
        $ranked[] = [
            'lead'  => $lead,
            'rank'  => zapret2_orch_strategy_rank($group),
            'index' => $index,
            'group' => $group,
        ];
    }
    usort($ranked, static function (array $a, array $b): int {
        return $a['lead'] <=> $b['lead'] ?: $a['rank'] <=> $b['rank'] ?: $a['index'] <=> $b['index'];
    });
    $out = [];
    foreach ($ranked as $item) {
        $out[] = $item['group'];
    }

    return $out;
}

/**
 * @param array<int, string> $savedIds
 * @return array<int, array<int, string>>
 */
function zapret2_orch_apply_ids(array $ranked, array $savedIds): array
{
    if ($savedIds === []) {
        return $ranked;
    }
    $pool = [];
    foreach ($ranked as $group) {
        $pool[zapret2_orch_strategy_id($group)][] = $group;
    }
    $out = [];
    foreach ($savedIds as $id) {
        if (!empty($pool[$id])) {
            $out[] = array_shift($pool[$id]);
        }
    }
    foreach ($ranked as $group) {
        $id = zapret2_orch_strategy_id($group);
        if (!empty($pool[$id])) {
            $out[] = array_shift($pool[$id]);
        }
    }

    return $out;
}

function zapret2_orch_number_groups(array $groups): array
{
    $out = [];
    $number = 0;
    foreach ($groups as $group) {
        $numbered = false;
        foreach ($group as $line) {
            if (preg_match('/(?:^|:)strategy=\d+/', $line)) {
                $numbered = true;
                break;
            }
        }
        if ($numbered) {
            $number++;
        }
        foreach ($group as $line) {
            if ($numbered) {
                $line = preg_replace('/:strategy=\d+/', '', $line) . ':strategy=' . $number;
            }
            $out[] = $line;
        }
    }

    return $out;
}

function zapret2_orch_channels(): array
{
    return [
        'tls'     => 'HTTPS',
        'http'    => 'HTTP',
        'quic'    => 'QUIC',
        'discord' => 'Discord voice',
    ];
}

/**
 * @return array{http:array<int, string>, tls:array<int, string>, quic:array<int, string>, discord:array<int, string>}
 */
function zapret2_orch_saved_ids(?array $cfg = null): array
{
    $cfg = $cfg ?? zapret2_get_config();
    $map = ['http' => [], 'tls' => [], 'quic' => [], 'discord' => []];
    $raw = str_replace(["\r\n", "\r"], "\n", (string) ($cfg['orch_order'] ?? ''));
    foreach (explode("\n", $raw) as $line) {
        $line = trim($line);
        if (!preg_match('/^(http|tls|quic|discord)=([0-9a-f,]*)$/', $line, $match)) {
            continue;
        }
        $ids = [];
        foreach (explode(',', $match[2]) as $id) {
            if (preg_match('/^[0-9a-f]{12}$/', $id)) {
                $ids[] = $id;
            }
        }
        $map[$match[1]] = $ids;
    }

    return $map;
}

function zapret2_orch_order_string(array $map): string
{
    $lines = [];
    foreach (array_keys(zapret2_orch_channels()) as $channel) {
        $ids = $map[$channel] ?? [];
        if ($ids === []) {
            continue;
        }
        $lines[] = $channel . '=' . implode(',', $ids);
    }

    return implode("\n", $lines);
}

function zapret2_orch_prefer_order(array $lines, ?array $savedIds = null, string $channel = ''): array
{
    $ranked = zapret2_orch_rank_groups(zapret2_orch_split_groups($lines), $channel);

    return zapret2_orch_number_groups(zapret2_orch_apply_ids($ranked, $savedIds ?? []));
}

function zapret2_orch_order_groups(string $channel): array
{
    $lines = zapret2_orch_read_strategies()[$channel] ?? [];
    if ($lines === []) {
        return [];
    }
    $ranked = zapret2_orch_rank_groups(zapret2_orch_split_groups($lines), $channel);
    $saved = zapret2_orch_saved_ids();

    return zapret2_orch_apply_ids($ranked, $saved[$channel] ?? []);
}

function zapret2_orch_learned_counts(string $channel): array
{
    $counts = [];
    foreach (zapret2_read_learned() as $row) {
        if ($row['askey'] !== $channel) {
            continue;
        }
        $n = (int) $row['strategy'];
        $counts[$n] = ($counts[$n] ?? 0) + 1;
    }

    return $counts;
}

function zapret2_orch_best_strategy(string $channel): int
{
    // The strategy already saved for the most sites. A tie keeps the lower number.
    // An empty channel stays at 1, the head of the order.
    $best = 1;
    $bestCount = -1;
    foreach (zapret2_orch_learned_counts($channel) as $n => $count) {
        if ($count > $bestCount || ($count === $bestCount && $n < $best)) {
            $best = (int) $n;
            $bestCount = $count;
        }
    }

    return $best;
}

/**
 * @return array<int, array{n:int, id:string, brief:string, name:string, detail:string, hosts:int, start:bool}>
 */
function zapret2_orch_order_rows(string $channel): array
{
    $counts = zapret2_orch_learned_counts($channel);
    $best = zapret2_orch_best_strategy($channel);
    $rows = [];
    $number = 0;
    foreach (zapret2_orch_order_groups($channel) as $group) {
        $numbered = false;
        foreach ($group as $line) {
            if (preg_match('/(?:^|:)strategy=\d+/', $line)) {
                $numbered = true;
                break;
            }
        }
        if ($numbered) {
            $number++;
        }
        $n = $numbered ? $number : 0;
        $rows[] = [
            'n'     => $n,
            'id'    => zapret2_orch_strategy_id($group),
            'brief'  => zapret2_orch_group_brief($group),
            'name'   => zapret2_orch_group_name($group),
            'detail' => zapret2_orch_group_detail($group),
            'hosts' => $n > 0 ? ($counts[$n] ?? 0) : 0,
            'start' => $n > 0 && $n === $best,
        ];
    }

    return $rows;
}

function zapret2_orch_channel(string $name): array
{
    $loaded = zapret2_orch_read_strategies();
    if (!empty($loaded[$name])) {
        if ($name === 'video') {
            return $loaded[$name];
        }
        $saved = zapret2_orch_saved_ids();
        return zapret2_orch_prefer_order($loaded[$name], $saved[$name] ?? [], $name);
    }
    return zapret2_orch_builtin_strategies()[$name] ?? [];
}

function zapret2_orch_extra_blobs(): array
{
    return zapret2_orch_read_strategies()['blobs'];
}

function zapret2_flowseal_argv(string $profile): array
{
    $spec = zapret2_flowseal_specs()[$profile] ?? null;
    if ($spec === null) {
        return [];
    }
    if (($spec['mode'] ?? '') === 'orchestrator') {
        return zapret2_orchestrator_argv();
    }
    if (($spec['mode'] ?? '') === 'wiki') {
        return zapret2_wiki_argv();
    }
    if (($spec['mode'] ?? '') === 'combo') {
        return zapret2_flowseal_combo_argv(
            $spec['discord'],
            $spec['youtube'],
            $spec['other'],
            $spec['voice']
        );
    }
    if ($spec['mode'] === 'voice') {
        $discordList = zapret2_list_opt('--hostlist', 'list-discord.txt');
        return array_merge(
            zapret2_flowseal_globals(),
            $discordList === [] ? [] : array_merge(
                ['--filter-tcp=443-65535', '--filter-l7=tls'],
                $discordList,
                [
                    '--out-range=-d10', '--payload=tls_client_hello',
                    '--lua-desync=multisplit:pos=2,midsld-2:seqovl=1:seqovl_pattern=tls_google:optional',
                    '--new',
                ]
            ),
            [
                '--filter-udp=19294-19344,50000-65535', '--filter-l7=discord,stun',
                '--lua-desync=fake:blob=quic_google:repeats=6',
            ]
        );
    }
    $discordList = zapret2_list_opt('--hostlist', 'list-discord.txt');
    $discordTcp = $discordList === [] ? [] : array_merge(
        ['--filter-tcp=443-65535', '--filter-l7=tls'],
        $discordList,
        [
            '--in-range=-s5556', '--out-range=-d10', '--payload=tls_client_hello',
            '--lua-desync=circular:fails=2:time=300',
            '--lua-desync=hostfakesplit:host=www.google.com:tcp_ts=-1000:tcp_md5:repeats=4:strategy=1',
            '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6:strategy=2',
            '--lua-desync=fake:blob=tls_vk:tcp_ts=-1000:repeats=6:strategy=2',
            '--lua-desync=fake:blob=tls_google:tcp_ts=-1000:repeats=6:strategy=3',
            '--lua-desync=multisplit:pos=1,midsld:seqovl=681:seqovl_pattern=tls_google:strategy=3:optional',
            '--new',
            '--filter-udp=443-65535', '--filter-l7=quic',
        ],
        $discordList,
        ['--payload=quic_initial', '--lua-desync=fake:blob=quic_google:repeats=11', '--new']
    );
    return array_merge(zapret2_flowseal_globals(), $discordTcp, [
        '--filter-udp=19294-19344,50000-65535', '--filter-l7=discord,stun',
        '--lua-desync=fake:blob=quic_vk:repeats=6',
    ]);
}

// ---------------------------------------------------------------------------
// Discord hostlist writer
// ---------------------------------------------------------------------------

function zapret2_write_discord_hostlist(): void
{
    $domains = [
        'discord.com',
        '*.discord.com',
        'discordapp.com',
        '*.discordapp.com',
        'discord.gg',
        'discord.media',
        '*.discord.media',
        'discordapp.net',
        '*.discordapp.net',
        'discordcdn.com',
        '*.discordcdn.com',
        'discord.new',
        'discord.co',
    ];
    $result = file_put_contents(ZAPRET2_DISCORD_HOSTLIST, implode("\n", $domains) . "\n");
    if ($result === false) {
        zapret2_log('ERROR: failed to write discord hostlist to ' . ZAPRET2_DISCORD_HOSTLIST);
        return;
    }
    chmod(ZAPRET2_DISCORD_HOSTLIST, 0644);
}

// ---------------------------------------------------------------------------
// YouTube hostlist writer
// ---------------------------------------------------------------------------

function zapret2_write_youtube_hostlist(): void
{
    $domains = [
        'youtube.com',
        '*.youtube.com',
        'youtu.be',
        'youtube-nocookie.com',
        '*.youtube-nocookie.com',
        'youtube-ui.l.google.com',
        'wide-youtube.l.google.com',
        'youtubekids.com',
        '*.youtubekids.com',
        'youtubei.googleapis.com',
        'youtubeembeddedplayer.googleapis.com',
        'yt-video-upload.l.google.com',
        'googlevideo.com',
        '*.googlevideo.com',
        'yt3.ggpht.com',
        'yt4.ggpht.com',
        'yt3.googleusercontent.com',
        'ytimg.com',
        '*.ytimg.com',
        'ytimg.l.google.com',
        'jnn-pa.googleapis.com',
        'play.google.com',
    ];
    $result = file_put_contents(ZAPRET2_YOUTUBE_HOSTLIST, implode("\n", $domains) . "\n");
    if ($result === false) {
        zapret2_log('ERROR: failed to write youtube hostlist to ' . ZAPRET2_YOUTUBE_HOSTLIST);
        return;
    }
    chmod(ZAPRET2_YOUTUBE_HOSTLIST, 0644);
}

// ---------------------------------------------------------------------------
// Alias → ipfw table resolver
// ---------------------------------------------------------------------------

function zapret2_resolve_alias_to_table(): bool
{
    if (!function_exists('filter_expand_alias_array')) {
        require_once('/etc/inc/filter.inc');
    }

    $cfg       = zapret2_get_config();
    $aliasName = trim($cfg['alias_name'] ?? '');

    if ($aliasName === '') {
        return false;
    }

    mwexec('ipfw table 1 flush 2>/dev/null; true');

    $entries = filter_expand_alias_array($aliasName);

    if (empty($entries)) {
        zapret2_log('WARNING: alias "' . $aliasName . '" empty or not found — falling back to "any"');
        return false;
    }

    $added = 0;
    foreach ($entries as $entry) {
        $entry = trim($entry);
        if (!preg_match('/^[0-9]{1,3}(\.[0-9]{1,3}){3}(\/[0-9]+)?$/', $entry)
            && !preg_match('/^[0-9a-fA-F:]+\/[0-9]+$/', $entry)
            && !preg_match('/^[0-9a-fA-F:]+$/', $entry)) {
            zapret2_log('alias entry "' . $entry . '" is not IP/CIDR, skipping');
            continue;
        }
        if (mwexec('ipfw table 1 add ' . escapeshellarg($entry) . ' 2>/dev/null') === 0) {
            $added++;
        }
    }

    if ($added === 0) {
        zapret2_log('WARNING: alias "' . $aliasName . '" has no valid IP/CIDR entries — falling back to "any"');
        return false;
    }

    zapret2_log('alias "' . $aliasName . '": ' . $added . ' entries loaded into ipfw table 1');
    return true;
}

// ---------------------------------------------------------------------------
// Command builder
// ---------------------------------------------------------------------------

function zapret2_build_command(): string
{
    $cfg     = zapret2_get_config();
    $profile = $cfg['profile'] ?? 'default';

    $divertPort = zapret2_sanitize_port((int) ($cfg['divert_port'] ?? ZAPRET2_DIVERT_PORT));

    $parts = [escapeshellarg(ZAPRET2_DVTWS_BIN)];

    // Daemon mode
    $parts[] = '--daemon';
    $parts[] = '--pidfile=' . escapeshellarg(ZAPRET2_PID_FILE);

    // Divert socket port
    $parts[] = '--port ' . $divertPort;

    // Lua init files (required)
    $parts[] = '--lua-init=@' . escapeshellarg(ZAPRET2_LUA_DIR . '/zapret-lib.lua');
    $parts[] = '--lua-init=@' . escapeshellarg(ZAPRET2_LUA_DIR . '/zapret-antidpi.lua');

    if (zapret2_is_flowseal_profile($profile)) {
        if ($profile === 'fs_circular' || $profile === 'fs_orch') {
            $parts[] = '--lua-init=@' . escapeshellarg(ZAPRET2_LUA_DIR . '/zapret-auto.lua');
        }
        if ($profile === 'fs_orch') {
            $orch = zapret2_orch_settings($cfg);
            $parts[] = '--lua-init=' . escapeshellarg('z2_lock_successes=' . $orch['lock_successes']);
            $parts[] = '--lua-init=' . escapeshellarg('z2_unlock_fails=' . $orch['unlock_fails']);
            $parts[] = '--lua-init=' . escapeshellarg('z2_strict=' . ($orch['strict'] ? 'true' : 'false'));
            $parts[] = '--lua-init=' . escapeshellarg('z2_discord_restart=' . ($orch['discord_restart'] ? 'true' : 'false'));
            $parts[] = '--lua-init=' . escapeshellarg('z2_discord_fails=' . $orch['discord_fails']);
            $parts[] = '--lua-init=@' . escapeshellarg(ZAPRET2_LUA_DIR . '/zapret-learn.lua');
        }
        // Multi-profile argv. Quote each token: lua-init expressions contain spaces.
        foreach (zapret2_flowseal_argv($profile) as $arg) {
            $parts[] = escapeshellarg($arg);
        }
    } else {
        $args = zapret2_get_profile_args($profile, $cfg);
        foreach ($args as $arg) {
            $parts[] = $arg;
        }

        // Legacy profiles: a hostlist limits the only profile to those names.
        // Several --hostlist options match any of them.
        if (($cfg['discord_enabled'] ?? '') === 'on' && zapret2_hostfile_count(ZAPRET2_DISCORD_HOSTLIST) > 0) {
            $parts[] = '--hostlist=' . escapeshellarg(ZAPRET2_DISCORD_HOSTLIST);
        }
        if (($cfg['youtube_enabled'] ?? '') === 'on' && zapret2_hostfile_count(ZAPRET2_YOUTUBE_HOSTLIST) > 0) {
            $parts[] = '--hostlist=' . escapeshellarg(ZAPRET2_YOUTUBE_HOSTLIST);
        }
        if ((($cfg['discord_enabled'] ?? '') === 'on' || ($cfg['youtube_enabled'] ?? '') === 'on')
            && zapret2_list_count('list-user.txt') > 0) {
            $parts[] = '--hostlist=' . escapeshellarg(ZAPRET2_LIST_DIR . '/list-user.txt');
        }
    }

    // Debug logging. The orchestra "save debug file" switch writes into the same log.
    $orchDebug = ($profile === 'fs_orch') && zapret2_orch_settings($cfg)['debug'];
    if (($cfg['debug'] ?? '') === 'on' || $orchDebug) {
        $parts[] = '--debug';
    }

    return implode(' ', $parts);
}

function zapret2_build_command_dry(): string
{
    return zapret2_build_command();
}

// ---------------------------------------------------------------------------
// Firewall / kernel setup helpers
// ---------------------------------------------------------------------------

function zapret2_load_kernel_modules(): void
{
    mwexec('kldload ipfw 2>/dev/null; true');
    mwexec('kldload ipdivert 2>/dev/null; true');
}

function zapret2_set_ipfw_sysctls(): void
{
    mwexec('sysctl net.inet.ip.pfil.outbound=ipfw,pf 2>/dev/null; true');
    mwexec('sysctl net.inet.ip.pfil.inbound=ipfw,pf 2>/dev/null; true');
    mwexec('sysctl net.inet6.ip6.pfil.outbound=ipfw,pf 2>/dev/null; true');
    mwexec('sysctl net.inet6.ip6.pfil.inbound=ipfw,pf 2>/dev/null; true');
}

function zapret2_reset_ipfw_sysctls(): void
{
    mwexec('sysctl net.inet.ip.pfil.outbound=pf 2>/dev/null; true');
    mwexec('sysctl net.inet.ip.pfil.inbound=pf 2>/dev/null; true');
    mwexec('sysctl net.inet6.ip6.pfil.outbound=pf 2>/dev/null; true');
    mwexec('sysctl net.inet6.ip6.pfil.inbound=pf 2>/dev/null; true');
}

function zapret2_add_ipfw_rule(): void
{
    $cfg           = zapret2_get_config();
    $divertPort    = zapret2_sanitize_port((int) ($cfg['divert_port'] ?? ZAPRET2_DIVERT_PORT));
    $aliasName     = trim($cfg['alias_name'] ?? '');
    $discordOn     = ($cfg['discord_enabled'] ?? '') === 'on';
    $discordUdpOn  = ($cfg['discord_udp_enabled'] ?? '') === 'on';
    $youtubeOn     = ($cfg['youtube_enabled'] ?? '') === 'on';
    $youtubeQuicOn = ($cfg['youtube_quic_enabled'] ?? '') === 'on';

    // Re-enable pf after ipfw load (required for pfSense 2.6.0+)
    mwexec('pfctl -d 2>/dev/null; pfctl -e 2>/dev/null; true');

    // 98/99 were an inbound divert experiment. Reinjecting those packets
    // looped. Drop them if a previous start left them behind.
    mwexec('ipfw delete 98 2>/dev/null; true');
    mwexec('ipfw delete 99 2>/dev/null; true');
    mwexec('ipfw delete 100 2>/dev/null; true');
    mwexec('ipfw delete 101 2>/dev/null; true');
    mwexec('ipfw delete 102 2>/dev/null; true');
    zapret2_ipfw_load_local_table();

    // Flowseal presets carry their own hostlists and need Discord media (high TCP)
    // plus QUIC and voice (high UDP). dvtws2 passes packets that match no profile.
    // table(2) is local, loopback and link-local: never divert those destinations.
    // Divert is outbound only. pf route-to (a policy route or a MultiWAN
    // member) sends the packet out before this hook, so that traffic is not
    // desynced and keeps the gateway pf chose.
    $profile = $cfg['profile'] ?? 'default';
    $public = "not 'table(2)'";
    if (zapret2_is_flowseal_profile($profile)) {
        mwexec("ipfw add 100 divert {$divertPort} tcp from any to {$public} 80,443-65535 out not diverted not sockarg");
        mwexec("ipfw add 101 divert {$divertPort} udp from any to {$public} 443-65535 out not diverted not sockarg");
        return;
    }

    // Hostlists filter by name inside dvtws2. Destinations in table(2) stay out
    // of the divert. An alias, when set and both hostlists are off, limits
    // the destination to table(1).
    if ($discordOn || $youtubeOn) {
        $tcpDst = $public;
    } elseif ($aliasName !== '' && zapret2_resolve_alias_to_table()) {
        $tcpDst = "'table(1)'";
    } else {
        $tcpDst = $public;
        if ($aliasName !== '') {
            mwexec('ipfw table 1 flush 2>/dev/null; true');
        }
    }

    mwexec('ipfw add 100 divert ' . $divertPort .
        ' tcp from any to ' . $tcpDst . ' 80,443 out not diverted not sockarg');

    // UDP 443 (QUIC): add when Discord UDP or YouTube QUIC is enabled
    if ($discordUdpOn || $youtubeQuicOn) {
        mwexec("ipfw add 101 divert {$divertPort} udp from any to {$public} 443 out not diverted not sockarg");
    }

    // Discord voice/video UDP ports (only when Discord UDP is on)
    if ($discordUdpOn) {
        mwexec("ipfw add 102 divert {$divertPort} udp from any to {$public} 50000-65535 out not diverted not sockarg");
    }
}

function zapret2_remove_ipfw_rule(): void
{
    mwexec('ipfw delete 100 2>/dev/null; true');
    mwexec('ipfw delete 101 2>/dev/null; true');
    mwexec('ipfw delete 102 2>/dev/null; true');
    mwexec('ipfw table 1 flush 2>/dev/null; true');
    mwexec('ipfw table 2 flush 2>/dev/null; true');
}

// ---------------------------------------------------------------------------
// Service control
// ---------------------------------------------------------------------------

function zapret2_is_running(): bool
{
    if (!file_exists(ZAPRET2_PID_FILE)) {
        return false;
    }
    $pid = (int) trim(file_get_contents(ZAPRET2_PID_FILE));
    if ($pid <= 0) {
        return false;
    }
    // POSIX signal 0: check process exists without sending a signal
    return posix_kill($pid, 0);
}

function zapret2_get_pids(): array
{
    $pids = [];
    $out = shell_exec('pgrep -f ' . escapeshellarg('dvtws2') . ' 2>/dev/null');
    if ($out !== null) {
        foreach (preg_split('/\s+/', trim($out)) as $pid) {
            if (ctype_digit($pid) && (int)$pid > 0) {
                $pids['dvtws2'][] = (int) $pid;
            }
        }
    }
    return $pids;
}

function zapret2_prepare_learn_state(): void
{
    // dvtws2 drops to this uid before it runs Lua, so the state dir must
    // already be writable by it. Root creates the directory at start.
    $dir = ZAPRET2_LUA_DIR . '/state';
    if (!is_dir($dir) && !@mkdir($dir, 0755, true) && !is_dir($dir)) {
        zapret2_log('ERROR: cannot create ' . $dir);
        return;
    }
    @chmod($dir, 0755);
    $owned = @chown($dir, 2147483647);
    if (!$owned) {
        @chmod($dir, 0777);
    }
    // The separate learn.log is no longer used. Events go to zapret2.log.
    @unlink($dir . '/learn.log');
    @unlink($dir . '/learn.log.1');
    // An existing state file created by root is not writable by dvtws2.
    foreach ([ZAPRET2_LEARNED_FILE] as $path) {
        if (!is_file($path)) {
            continue;
        }
        if ($owned && @chown($path, 2147483647)) {
            @chmod($path, 0644);
        } else {
            @chmod($path, 0666);
        }
    }
}

function zapret2_start(): bool
{
    if (zapret2_is_running()) {
        zapret2_log('already running, skipping start');
        return true;
    }

    zapret2_prepare_learn_state();

    zapret2_log('loading kernel modules');
    zapret2_load_kernel_modules();

    zapret2_log('configuring IPFW sysctls');
    zapret2_set_ipfw_sysctls();

    zapret2_log('adding IPFW divert rule');
    zapret2_add_ipfw_rule();

    $cfg = zapret2_get_config();
    if (($cfg['profile'] ?? '') === 'fs_orch') {
        // --daemon closes stdio, so the dropped uid must be able to open the log.
        if (!is_file(ZAPRET2_LOG_FILE)) {
            @touch(ZAPRET2_LOG_FILE);
        }
        if (@chown(ZAPRET2_LOG_FILE, 2147483647)) {
            @chmod(ZAPRET2_LOG_FILE, 0644);
        } else {
            @chmod(ZAPRET2_LOG_FILE, 0666);
        }
        zapret2_log('orchestrator learning events follow in this log');
    }
    if (($cfg['discord_enabled'] ?? '') === 'on') {
        zapret2_write_discord_hostlist();
        zapret2_log('discord hostlist written to ' . ZAPRET2_DISCORD_HOSTLIST);
    }
    if (($cfg['youtube_enabled'] ?? '') === 'on') {
        zapret2_write_youtube_hostlist();
        zapret2_log('youtube hostlist written to ' . ZAPRET2_YOUTUBE_HOSTLIST);
    }

    $cmd = zapret2_build_command();
    zapret2_log('starting dvtws2: ' . $cmd);

    $ret = mwexec($cmd . ' >> ' . escapeshellarg(ZAPRET2_LOG_FILE) . ' 2>&1');
    return $ret === 0;
}

function zapret2_stop(): bool
{
    // Kill by PID file first
    if (file_exists(ZAPRET2_PID_FILE)) {
        $pid = (int) trim(file_get_contents(ZAPRET2_PID_FILE));
        if ($pid > 0 && posix_kill($pid, SIGTERM)) {
            zapret2_log('sent SIGTERM to dvtws2 pid ' . $pid);
            for ($i = 0; $i < 6; $i++) {
                usleep(500000);
                if (!posix_kill($pid, 0)) {
                    break;
                }
            }
            if (posix_kill($pid, 0)) {
                posix_kill($pid, SIGKILL);
                zapret2_log('sent SIGKILL to dvtws2 pid ' . $pid);
            }
        }
        @unlink(ZAPRET2_PID_FILE);
    }

    // Kill any remaining dvtws2 processes not tracked by the PID file
    mwexec('pkill -x dvtws2 2>/dev/null; true');
    usleep(300000);
    mwexec('pkill -9 -x dvtws2 2>/dev/null; true');

    zapret2_remove_ipfw_rule();
    zapret2_reset_ipfw_sysctls();
    zapret2_log('stopped');
    return true;
}

function zapret2_restart(): bool
{
    zapret2_stop();
    sleep(1);
    return zapret2_start();
}

// ---------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------

function zapret2_get_status(): array
{
    $cfg     = zapret2_get_config();
    $running = zapret2_is_running();
    $pids    = zapret2_get_pids();

    // Read last 20 lines of log
    $logLines = [];
    if (file_exists(ZAPRET2_LOG_FILE)) {
        $logLines = array_slice(file(ZAPRET2_LOG_FILE, FILE_IGNORE_NEW_LINES | FILE_SKIP_EMPTY_LINES), -20);
    }

    $ipfw = [];
    foreach (['100', '101', '102'] as $rule) {
        $line = [];
        exec('ipfw -a list ' . $rule . ' 2>/dev/null', $line);
        foreach ($line as $row) {
            if (preg_match('/^0*' . $rule . '\s+(\d+)\s+(\d+)\s+(.*)$/', trim($row), $m)) {
                $ipfw[] = [
                    'rule'  => $rule,
                    'pkts'  => (int) $m[1],
                    'bytes' => (int) $m[2],
                    'text'  => $m[3],
                ];
                break;
            }
        }
    }

    return [
        'enabled'         => ($cfg['enabled'] ?? '') === 'on',
        'running'         => $running,
        'pids'            => $pids,
        'ipfw'            => $ipfw,
        'profile'         => $cfg['profile'] ?? 'default',
        'divert_port'     => $cfg['divert_port'] ?? ZAPRET2_DIVERT_PORT,
        'alias_name'      => $cfg['alias_name'] ?? '',
        'discord_enabled' => ($cfg['discord_enabled'] ?? '') === 'on',
        'discord_udp'     => ($cfg['discord_udp_enabled'] ?? '') === 'on',
        'youtube_enabled' => ($cfg['youtube_enabled'] ?? '') === 'on',
        'youtube_quic'    => ($cfg['youtube_quic_enabled'] ?? '') === 'on',
        'log_tail'        => $logLines,
    ];
}

function zapret2_status_html(): string
{
    $s = zapret2_get_status();

    $enabledBadge = $s['enabled']
        ? '<span class="badge bg-success">Enabled</span>'
        : '<span class="badge bg-secondary">Disabled</span>';

    $runningBadge = $s['running']
        ? '<span class="badge bg-success">Running</span>'
        : '<span class="badge bg-danger">Stopped</span>';

    $pidStr = '';
    foreach ($s['pids'] as $proc => $pidList) {
        $pidStr .= htmlspecialchars($proc) . ': ' . implode(', ', array_map('htmlspecialchars', $pidList)) . '<br>';
    }
    if ($pidStr === '') {
        $pidStr = '<em>none</em>';
    }

    $logHtml = '';
    foreach (array_reverse($s['log_tail']) as $line) {
        $logHtml .= htmlspecialchars($line) . "\n";
    }

    $divertPort    = htmlspecialchars((string) $s['divert_port']);
    $aliasDisplay  = $s['alias_name'] !== '' ? htmlspecialchars($s['alias_name']) : '<em>none</em>';
    $discordDisplay = $s['discord_enabled']
        ? ('TCP ' . ($s['discord_udp'] ? '+ UDP' : 'only'))
        : '<em>off</em>';
    $youtubeDisplay = $s['youtube_enabled']
        ? ('TCP ' . ($s['youtube_quic'] ? '+ QUIC' : 'only'))
        : '<em>off</em>';

    $ipfwHtml = '';
    foreach ($s['ipfw'] ?? [] as $rule) {
        $ipfwHtml .= '<div><code>' . htmlspecialchars($rule['rule']) . '</code> '
            . number_format($rule['pkts']) . ' packets, '
            . number_format($rule['bytes']) . ' bytes — '
            . htmlspecialchars($rule['text']) . '</div>';
    }
    if ($ipfwHtml === '') {
        $ipfwHtml = '<em>no divert rules</em>';
    }

    return <<<HTML
<div class="panel panel-default" id="zapret2-status-panel">
  <div class="panel-heading"><h2 class="panel-title">Zapret2 Status</h2></div>
  <div class="panel-body" style="padding:15px 20px">
    <dl class="dl-horizontal">
      <dt>Status</dt>
      <dd>{$enabledBadge} {$runningBadge}</dd>
      <dt>Profile</dt>
      <dd>{$s['profile']}</dd>
      <dt>Divert Port</dt>
      <dd>{$divertPort}</dd>
      <dt>Alias (include)</dt>
      <dd>{$aliasDisplay}</dd>
      <dt>Discord</dt>
      <dd>{$discordDisplay}</dd>
      <dt>YouTube</dt>
      <dd>{$youtubeDisplay}</dd>
      <dt>Processes</dt>
      <dd>{$pidStr}</dd>
      <dt>IPFW counters</dt>
      <dd>{$ipfwHtml}<div class="text-muted" style="margin-top:4px">Reload this page while opening a site. If the packet numbers grow, that traffic is going through dvtws2.</div></dd>
    </dl>
    <h4>Recent log entries <a href="/zapret2/zapret2_log.php" class="btn btn-xs btn-default" style="margin-left:8px">Open log</a></h4>
    <pre style="max-height:200px;overflow-y:auto;font-size:12px;padding:8px 12px">{$logHtml}</pre>
  </div>
</div>
HTML;
}

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------

function zapret2_learned_channel(string $askey): string
{
    return [
        'http'    => 'HTTP',
        'tls'     => 'HTTPS',
        'quic'    => 'QUIC',
        'discord' => 'Discord voice',
    ][$askey] ?? $askey;
}

function zapret2_learned_strategy_name(string $askey, int $n): string
{
    $names = [
        'http' => [
            1 => 'fake HTTP',
            2 => 'multisplit',
            3 => 'fakedsplit',
        ],
        'tls' => [
            1 => 'hostfakesplit google.com',
            2 => 'hostfakesplit vk.com',
            3 => 'fake google + multidisorder',
            4 => 'ALT10 double fake',
            5 => 'ALT11 fake + seqovl',
            6 => 'multisplit seqovl',
            7 => 'fake + fakedsplit',
        ],
        'quic' => [
            1 => 'fake QUIC google',
            2 => 'fake QUIC vk',
            3 => 'fake QUIC default',
        ],
        'discord' => [
            1 => 'fake google, auto TTL',
            2 => 'fake QUIC vk',
        ],
    ];

    return $names[$askey][$n] ?? ('strategy ' . $n);
}

function zapret2_read_learned(): array
{
    if (!is_file(ZAPRET2_LEARNED_FILE)) {
        return [];
    }
    $lines = file(ZAPRET2_LEARNED_FILE, FILE_IGNORE_NEW_LINES);
    if ($lines === false) {
        return [];
    }

    $rows = [];
    foreach ($lines as $line) {
        $line = trim($line);
        if ($line === '' || $line[0] === '#') {
            continue;
        }
        if (!preg_match('/^([A-Za-z0-9_-]+)[ \t]+([A-Za-z0-9_.:-]+)[ \t]+(\d+)$/', $line, $m)) {
            continue;
        }
        $n = (int) $m[3];
        if ($n < 1 || $n > 64) {
            continue;
        }
        $rows[] = [
            'askey'    => $m[1],
            'host'     => $m[2],
            'strategy' => $n,
        ];
    }

    $order = ['http' => 0, 'tls' => 1, 'quic' => 2, 'discord' => 3];
    usort($rows, static function (array $a, array $b) use ($order): int {
        $byChannel = ($order[$a['askey']] ?? 9) <=> ($order[$b['askey']] ?? 9);
        return $byChannel !== 0 ? $byChannel : strcmp($a['host'], $b['host']);
    });

    return $rows;
}

function zapret2_read_learn_log(int $max = 40): array
{
    if (!is_file(ZAPRET2_LOG_FILE)) {
        return [];
    }
    $fh = fopen(ZAPRET2_LOG_FILE, 'rb');
    if ($fh === false) {
        return [];
    }
    $size = filesize(ZAPRET2_LOG_FILE);
    if ($size !== false && $size > 524288) {
        fseek($fh, -524288, SEEK_END);
        fgets($fh);
    }
    $lines = [];
    while (($line = fgets($fh)) !== false) {
        if (strpos($line, 'zapret2-learn:') === false) {
            continue;
        }
        $line = rtrim($line, "\r\n");
        if ($line !== '') {
            $lines[] = $line;
        }
    }
    fclose($fh);

    return array_slice($lines, -$max);
}

function zapret2_read_log(int $max = 400, string $filter = '', string $path = ZAPRET2_LOG_FILE): array
{
    if (!is_file($path)) {
        return [];
    }
    $fh = fopen($path, 'rb');
    if ($fh === false) {
        return [];
    }
    $size = filesize($path);
    if ($size !== false && $size > 524288) {
        fseek($fh, -524288, SEEK_END);
        fgets($fh);
    }
    $lines = [];
    while (($line = fgets($fh)) !== false) {
        $line = rtrim($line, "\r\n");
        if ($line === '') {
            continue;
        }
        if ($filter !== '' && stripos($line, $filter) === false) {
            continue;
        }
        $lines[] = $line;
    }
    fclose($fh);

    return array_slice($lines, -$max);
}

function zapret2_display_tabs(string $active): void
{
    $tabs = [
        [gettext('Settings'), $active === 'settings', '/zapret2/zapret2.php'],
        [gettext('Lists'), $active === 'lists', '/zapret2/zapret2_lists.php'],
        [gettext('Steer'), $active === 'steer', '/zapret2/zapret2_steer.php'],
        [gettext('Learned'), $active === 'learned', '/zapret2/zapret2_learned.php'],
        [gettext('Order'), $active === 'order', '/zapret2/zapret2_order.php'],
        [gettext('Diagnose'), $active === 'diag', '/zapret2/zapret2_diag.php'],
        [gettext('Log'), $active === 'log', '/zapret2/zapret2_log.php'],
    ];
    display_top_tabs($tabs);
}

function zapret2_tgproxy_tabs(string $active): void
{
    $tabs = [
        ['Настройки', $active === 'settings', '/zapret2/zapret2_tgproxy.php'],
        ['Логи', $active === 'log', '/zapret2/zapret2_tgproxy_log.php'],
        ['Диагностика', $active === 'diag', '/zapret2/zapret2_tgproxy_diag.php'],
    ];
    display_top_tabs($tabs);
}

function zapret2_clear_learned(): bool
{
    // The running process keeps the map in memory and would write it back.
    $wasRunning = zapret2_is_running();
    if ($wasRunning) {
        zapret2_stop();
    }
    @unlink(ZAPRET2_LEARNED_FILE);
    @unlink(ZAPRET2_LEARNED_FILE . '.tmp');
    zapret2_prepare_learn_state();
    zapret2_log('cleared learned strategies');
    if ($wasRunning) {
        return zapret2_start();
    }

    return true;
}

function zapret2_clear_learned_channel(string $askey): bool
{
    if (!isset(zapret2_orch_channels()[$askey])) {
        return false;
    }
    // The running process keeps the map in memory and would write it back.
    $wasRunning = zapret2_is_running();
    if ($wasRunning) {
        zapret2_stop();
    }
    $kept = [];
    if (is_file(ZAPRET2_LEARNED_FILE)) {
        foreach (file(ZAPRET2_LEARNED_FILE, FILE_IGNORE_NEW_LINES) ?: [] as $line) {
            $trim = trim($line);
            if ($trim !== '' && $trim[0] !== '#'
                && preg_match('/^([A-Za-z0-9_-]+)[ \t]/', $trim, $match)
                && $match[1] === $askey) {
                continue;
            }
            $kept[] = $line;
        }
    }
    $dir = dirname(ZAPRET2_LEARNED_FILE);
    if (!is_dir($dir)) {
        @mkdir($dir, 0755, true);
    }
    $body = implode("\n", $kept);
    if ($body === '' || !str_starts_with(ltrim($body), '#')) {
        $body = "# zapret2 learned strategies: askey hostname strategy\n" . ltrim($body, "\n");
    }
    if (!str_ends_with($body, "\n")) {
        $body .= "\n";
    }
    file_put_contents(ZAPRET2_LEARNED_FILE, $body);
    @unlink(ZAPRET2_LEARNED_FILE . '.tmp');
    zapret2_prepare_learn_state();
    zapret2_log('cleared learned strategies for ' . $askey);
    if ($wasRunning) {
        return zapret2_start();
    }

    return true;
}

/* Old strategy number to the new number of the same strategy text.
   Identical strategies are matched in the order they appear. */
function zapret2_strategy_number_map(array $oldIds, array $newIds): array
{
    $oldOcc = [];
    foreach (array_values($oldIds) as $index => $id) {
        $oldOcc[$id][] = $index + 1;
    }
    $newOcc = [];
    foreach (array_values($newIds) as $index => $id) {
        $newOcc[$id][] = $index + 1;
    }
    $move = [];
    foreach ($oldOcc as $id => $olds) {
        $news = $newOcc[$id] ?? [];
        foreach ($olds as $place => $oldNumber) {
            if (isset($news[$place])) {
                $move[$oldNumber] = $news[$place];
            }
        }
    }

    return $move;
}

/* Keep each learned site on the same strategy after the numbers move. */
function zapret2_remap_learned_channel(string $askey, array $oldIds, array $newIds): bool
{
    if (!isset(zapret2_orch_channels()[$askey])) {
        return false;
    }
    $move = zapret2_strategy_number_map($oldIds, $newIds);
    $kept = [];
    $changed = false;
    if (is_file(ZAPRET2_LEARNED_FILE)) {
        foreach (file(ZAPRET2_LEARNED_FILE, FILE_IGNORE_NEW_LINES) ?: [] as $line) {
            $trim = trim($line);
            if ($trim !== '' && $trim[0] !== '#'
                && preg_match('/^([A-Za-z0-9_-]+)[ \t]+(\S+)[ \t]+(\d+)\s*$/', $trim, $match)
                && $match[1] === $askey) {
                $oldNumber = (int) $match[3];
                if (!isset($move[$oldNumber])) {
                    $changed = true;
                    continue;
                }
                if ($move[$oldNumber] !== $oldNumber) {
                    $changed = true;
                }
                $kept[] = $match[1] . ' ' . $match[2] . ' ' . $move[$oldNumber];
                continue;
            }
            $kept[] = $line;
        }
    }
    if (!$changed) {
        if (!zapret2_is_running()) {
            return true;
        }
        zapret2_stop();
        zapret2_log('restarted after order change for ' . $askey);
        return zapret2_start();
    }
    $wasRunning = zapret2_is_running();
    if ($wasRunning) {
        zapret2_stop();
        // Stop writes the in-memory map. Read that file and apply the same map.
        $kept = [];
        foreach (file(ZAPRET2_LEARNED_FILE, FILE_IGNORE_NEW_LINES) ?: [] as $line) {
            $trim = trim($line);
            if ($trim !== '' && $trim[0] !== '#'
                && preg_match('/^([A-Za-z0-9_-]+)[ \t]+(\S+)[ \t]+(\d+)\s*$/', $trim, $match)
                && $match[1] === $askey) {
                $oldNumber = (int) $match[3];
                if (!isset($move[$oldNumber])) {
                    continue;
                }
                $kept[] = $match[1] . ' ' . $match[2] . ' ' . $move[$oldNumber];
                continue;
            }
            $kept[] = $line;
        }
    }
    $dir = dirname(ZAPRET2_LEARNED_FILE);
    if (!is_dir($dir)) {
        @mkdir($dir, 0755, true);
    }
    $body = implode("\n", $kept);
    if ($body === '' || !str_starts_with(ltrim($body), '#')) {
        $body = "# zapret2 learned strategies: askey hostname strategy\n" . ltrim($body, "\n");
    }
    if (!str_ends_with($body, "\n")) {
        $body .= "\n";
    }
    file_put_contents(ZAPRET2_LEARNED_FILE, $body);
    @unlink(ZAPRET2_LEARNED_FILE . '.tmp');
    zapret2_prepare_learn_state();
    zapret2_log('moved learned strategies for ' . $askey);
    if ($wasRunning) {
        return zapret2_start();
    }

    return true;
}

function zapret2_gzip_file(string $src, string $dst): bool
{
    $input = fopen($src, 'rb');
    $gz = gzopen($dst, 'wb9');
    if ($input === false || $gz === false) {
        if (is_resource($input)) {
            fclose($input);
        }
        if (is_resource($gz)) {
            gzclose($gz);
        }
        return false;
    }
    while (!feof($input)) {
        $chunk = fread($input, 65536);
        if ($chunk === false || $chunk === '') {
            break;
        }
        gzwrite($gz, $chunk);
    }
    fclose($input);
    gzclose($gz);
    return true;
}

function zapret2_rotate_log(string $path, int $maxBytes = 1048576, int $keep = 5, bool $keepInode = false): void
{
    if (!is_file($path) || filesize($path) < $maxBytes || $keep < 1) {
        return;
    }
    $oldest = $path . '.bak.' . $keep . '.gz';
    if (is_file($oldest)) {
        unlink($oldest);
    }
    for ($index = $keep - 1; $index >= 1; $index--) {
        $src = $path . '.bak.' . $index . '.gz';
        if (is_file($src)) {
            rename($src, $path . '.bak.' . ($index + 1) . '.gz');
        }
    }
    $archive = $path . '.bak.1.gz';
    if ($keepInode) {
        // dvtws2 keeps this file open with O_APPEND. The inode has to stay;
        // a rename would leave that process writing into the archive forever.
        $raw = $path . '.bak.1.tmp';
        if (!copy($path, $raw)) {
            return;
        }
        if (!zapret2_gzip_file($raw, $archive)) {
            return;
        }
        unlink($raw);
        $live = fopen($path, 'c+');
        if ($live === false) {
            return;
        }
        ftruncate($live, 0);
        fclose($live);
        return;
    }
    $raw = $path . '.bak.1';
    if (!rename($path, $raw)) {
        return;
    }
    if (zapret2_gzip_file($raw, $archive)) {
        unlink($raw);
    }
}

function zapret2_log(string $msg): void
{
    zapret2_rotate_log(ZAPRET2_LOG_FILE, 1048576, 5, true);
    $line = '[' . date('Y-m-d H:i:s') . '] [zapret2] ' . $msg . "\n";
    file_put_contents(ZAPRET2_LOG_FILE, $line, FILE_APPEND);
}

function zapret2_steer_log(string $msg): void
{
    zapret2_rotate_log(ZAPRET2_STEER_LOG, 1048576, 5, true);
    $line = '[' . date('Y-m-d H:i:s') . '] [steer] ' . $msg . "\n";
    file_put_contents(ZAPRET2_STEER_LOG, $line, FILE_APPEND);
}

// ---------------------------------------------------------------------------
// rc.conf.local management
// ---------------------------------------------------------------------------

function zapret2_set_rcconf(bool $enable, string $key = 'zapret2_enable'): void
{
    $rcconf = '/etc/rc.conf.local';
    $val    = $enable ? 'YES' : 'NO';

    $lines = file_exists($rcconf) ? file($rcconf, FILE_IGNORE_NEW_LINES) : [];

    $found = false;
    foreach ($lines as &$line) {
        if (preg_match('/^\s*' . preg_quote($key, '/') . '\s*=/', $line)) {
            $line  = $key . '="' . $val . '"';
            $found = true;
            break;
        }
    }
    unset($line);

    if (!$found) {
        $lines[] = $key . '="' . $val . '"';
    }

    file_put_contents($rcconf, implode("\n", $lines) . "\n");
}

// ---------------------------------------------------------------------------
// Package hooks
// ---------------------------------------------------------------------------

function zapret2_install(): void
{
    // Create config directory
    if (!is_dir(ZAPRET2_CONF_DIR)) {
        mkdir(ZAPRET2_CONF_DIR, 0755, true);
    }

    // Create empty log file
    if (!file_exists(ZAPRET2_LOG_FILE)) {
        file_put_contents(ZAPRET2_LOG_FILE, '');
        chmod(ZAPRET2_LOG_FILE, 0640);
    }

    // Make rc.d script executable
    $rcd = '/usr/local/etc/rc.d/zapret2';
    if (file_exists($rcd)) {
        chmod($rcd, 0555);
    }

    // Verify required backend files are present
    if (!file_exists(ZAPRET2_DVTWS_BIN)) {
        zapret2_log('WARNING: dvtws2 binary not found at ' . ZAPRET2_DVTWS_BIN . ' — install zapret2 backend first');
    }
    if (!file_exists(ZAPRET2_LUA_DIR . '/zapret-lib.lua')) {
        zapret2_log('WARNING: zapret-lib.lua not found in ' . ZAPRET2_LUA_DIR . ' — install zapret2 backend first');
    }
    if (!file_exists(ZAPRET2_LUA_DIR . '/zapret-antidpi.lua')) {
        zapret2_log('WARNING: zapret-antidpi.lua not found in ' . ZAPRET2_LUA_DIR . ' — install zapret2 backend first');
    }

    zapret2_register_pf_integration();
    zapret2_log('package installed');
}

function zapret2_menu_entries(): array
{
    return [
        ['Zapret2', 'Configure Zapret2 DPI bypass', 'Services', '/zapret2/zapret2.php'],
        ['Zapret2 Lists', 'Zapret2 host lists', 'Services', '/zapret2/zapret2_lists.php'],
        ['Zapret2 Steer', 'Zapret2 selective routing', 'Services', '/zapret2/zapret2_steer.php'],
        ['Zapret2 Order', 'Zapret2 strategy order', 'Services', '/zapret2/zapret2_order.php'],
        ['Telegram Proxy', 'Local MTProxy for Telegram', 'Services', '/zapret2/zapret2_tgproxy.php'],
        ['Zapret2 Learned', 'Zapret2 learned strategies', 'Status', '/zapret2/zapret2_learned.php'],
        ['Zapret2 Log', 'Zapret2 log', 'Status', '/zapret2/zapret2_log.php'],
        ['Telegram Proxy Log', 'Telegram Proxy log', 'Status', '/zapret2/zapret2_tgproxy_log.php'],
        ['Zapret2 Diagnose', 'Zapret2 domain diagnosis', 'Diagnostics', '/zapret2/zapret2_diag.php'],
        ['Telegram Proxy Diagnose', 'Telegram Proxy diagnosis', 'Diagnostics', '/zapret2/zapret2_tgproxy_diag.php'],
    ];
}

function zapret2_service_entries(): array
{
    return [
        [
            'name'        => 'zapret2',
            'rcfile'      => 'zapret2',
            'executable'  => 'dvtws2',
            'description' => 'Zapret2 DPI Bypass',
        ],
        [
            'name'        => 'zapret2_tgproxy',
            'rcfile'      => 'zapret2_tgproxy',
            'description' => 'Telegram Proxy',
            // Status → Services does not load this include. The expression
            // checks the pid file and does not match python3.11.
            'custom_php_service_status_command' =>
                '(function () { $p = "/var/run/zapret2-tgproxy.pid"; if (!is_file($p)) { return false; } $pid = (int) trim((string) @file_get_contents($p)); if ($pid <= 0) { return false; } if (function_exists("posix_kill")) { return posix_kill($pid, 0); } exec("/bin/kill -0 " . $pid . " 2>/dev/null", $o, $c); return $c === 0; })()',
        ],
    ];
}

function zapret2_dashboard_sequence_add(string $sequence): string
{
    $sequence = trim($sequence);
    if ($sequence === '') {
        return '';
    }
    foreach (explode(',', $sequence) as $item) {
        if (str_starts_with($item, 'zapret2:')) {
            return $sequence;
        }
    }

    return rtrim($sequence, ',') . ',zapret2:col2:open:0';
}

function zapret2_dashboard_sequence_strip(string $sequence): string
{
    $keep = [];
    foreach (explode(',', $sequence) as $item) {
        if ($item === '' || str_starts_with($item, 'zapret2:')) {
            continue;
        }
        $keep[] = $item;
    }

    return implode(',', $keep);
}

function zapret2_register_pf_integration(): void
{
    global $config;
    if (!function_exists('write_config') || !is_array($config)) {
        return;
    }
    if (!is_array($config['installedpackages'] ?? null)) {
        $config['installedpackages'] = [];
    }
    if (!is_array($config['installedpackages']['menu'] ?? null)) {
        $config['installedpackages']['menu'] = [];
    }
    $changed = false;
    foreach (zapret2_menu_entries() as $entry) {
        [$name, $tip, $section, $url] = $entry;
        $found = false;
        foreach ($config['installedpackages']['menu'] as &$menu) {
            if (($menu['name'] ?? '') === $name && ($menu['section'] ?? '') === $section) {
                $found = true;
                if (($menu['url'] ?? '') !== $url || ($menu['tooltiptext'] ?? '') !== $tip) {
                    $menu['url'] = $url;
                    $menu['tooltiptext'] = $tip;
                    $changed = true;
                }
                break;
            }
        }
        unset($menu);
        if (!$found) {
            $config['installedpackages']['menu'][] = [
                'name'        => $name,
                'tooltiptext' => $tip,
                'section'     => $section,
                'url'         => $url,
            ];
            $changed = true;
        }
    }

    if (!is_array($config['installedpackages']['service'] ?? null)) {
        $config['installedpackages']['service'] = [];
    }
    foreach (zapret2_service_entries() as $entry) {
        $found = false;
        foreach ($config['installedpackages']['service'] as &$service) {
            if (!is_array($service) || ($service['name'] ?? '') !== $entry['name']) {
                continue;
            }
            $found = true;
            foreach ($entry as $key => $value) {
                if (($service[$key] ?? '') !== $value) {
                    $service[$key] = $value;
                    $changed = true;
                }
            }
            if ($entry['name'] === 'zapret2_tgproxy' && isset($service['executable'])) {
                unset($service['executable']);
                $changed = true;
            }
            break;
        }
        unset($service);
        if (!$found) {
            $config['installedpackages']['service'][] = $entry;
            $changed = true;
        }
    }

    $tgBefore = $config['installedpackages']['zapret2_tgproxy']['config'][0]['enable'] ?? null;
    zapret2_sync_tgproxy_enable(zapret2_get_config());
    $tgAfter = $config['installedpackages']['zapret2_tgproxy']['config'][0]['enable'] ?? null;
    if ($tgBefore !== $tgAfter) {
        $changed = true;
    }
    if (is_array($config['installedpackages']['zapret2']['config'][0] ?? null)) {
        $enable = ($config['installedpackages']['zapret2']['config'][0]['enabled'] ?? '') === 'on' ? 'on' : 'off';
        if (($config['installedpackages']['zapret2']['config'][0]['enable'] ?? '') !== $enable) {
            $config['installedpackages']['zapret2']['config'][0]['enable'] = $enable;
            $changed = true;
        }
    }

    if (!is_array($config['widgets'] ?? null)) {
        $config['widgets'] = [];
    }
    $next = zapret2_dashboard_sequence_add((string) ($config['widgets']['sequence'] ?? ''));
    if ($next !== (string) ($config['widgets']['sequence'] ?? '')) {
        $config['widgets']['sequence'] = $next;
        $changed = true;
    }
    if (is_array($config['system']['user'] ?? null)) {
        foreach ($config['system']['user'] as &$user) {
            if (!is_array($user['widgets'] ?? null)) {
                continue;
            }
            $userNext = zapret2_dashboard_sequence_add((string) ($user['widgets']['sequence'] ?? ''));
            if ($userNext !== (string) ($user['widgets']['sequence'] ?? '')) {
                $user['widgets']['sequence'] = $userNext;
                $changed = true;
            }
        }
        unset($user);
    }

    if ($changed) {
        write_config('Zapret2: register menu and services');
    }
}

function zapret2_unregister_pf_integration(): void
{
    global $config;
    if (!is_array($config)) {
        return;
    }
    if (is_array($config['installedpackages']['menu'] ?? null)) {
        $config['installedpackages']['menu'] = array_values(array_filter(
            $config['installedpackages']['menu'],
            static function ($menu): bool {
                $url = is_array($menu) ? (string) ($menu['url'] ?? '') : '';
                return !str_starts_with($url, '/zapret2/');
            }
        ));
    }
    if (is_array($config['installedpackages']['service'] ?? null)) {
        $config['installedpackages']['service'] = array_values(array_filter(
            $config['installedpackages']['service'],
            static function ($service): bool {
                $name = is_array($service) ? (string) ($service['name'] ?? '') : '';
                return $name !== 'zapret2' && $name !== 'zapret2_tgproxy';
            }
        ));
    }
    unset($config['installedpackages']['zapret2_tgproxy']);
    if (is_array($config['widgets'] ?? null) && isset($config['widgets']['sequence'])) {
        $config['widgets']['sequence'] = zapret2_dashboard_sequence_strip((string) $config['widgets']['sequence']);
    }
    if (is_array($config['system']['user'] ?? null)) {
        foreach ($config['system']['user'] as &$user) {
            if (!is_array($user['widgets'] ?? null) || !isset($user['widgets']['sequence'])) {
                continue;
            }
            $user['widgets']['sequence'] = zapret2_dashboard_sequence_strip((string) $user['widgets']['sequence']);
        }
        unset($user);
    }
}

function zapret2_deinstall(): void
{
    zapret2_steer_deinstall(true);
    zapret2_stop();
    zapret2_set_rcconf(false);
    zapret2_unregister_pf_integration();
    if (function_exists('write_config')) {
        write_config('Zapret2: unregister menu and services');
    }
    zapret2_log('package deinstalled');
}

function zapret2_resync(): void
{
    $cfg = zapret2_get_config();
    $enabled = ($cfg['enabled'] ?? '') === 'on';

    zapret2_set_rcconf($enabled);

    if ($enabled) {
        zapret2_restart();
    } else {
        zapret2_stop();
    }

    zapret2_tgproxy_apply();
    zapret2_log('resync: enabled=' . ($enabled ? 'yes' : 'no'));
}

// ---------------------------------------------------------------------------
// Profile auto-tester
// ---------------------------------------------------------------------------

// HTTP test targets — mirrors zapret-discord-youtube targets.txt
define('ZAPRET2_HTTP_TARGETS', serialize([
    'DiscordMain'          => 'https://discord.com',
    'DiscordGateway'       => 'https://gateway.discord.gg',
    'DiscordCDN'           => 'https://cdn.discordapp.com',
    'DiscordUpdates'       => 'https://updates.discord.com',
    'YouTubeWeb'           => 'https://www.youtube.com',
    'YouTubeShort'         => 'https://youtu.be',
    'YouTubeImage'         => 'https://i.ytimg.com',
    'YouTubeVideoRedirect' => 'https://redirector.googlevideo.com',
    'GoogleMain'           => 'https://www.google.com',
    'GoogleGstatic'        => 'https://www.gstatic.com',
    'CloudflareWeb'        => 'https://www.cloudflare.com',
    'CloudflareCDN'        => 'https://cdnjs.cloudflare.com',
]));

define('ZAPRET2_PING_TARGETS', serialize([
    'CloudflareDNS1111' => '1.1.1.1',
    'CloudflareDNS1001' => '1.0.0.1',
    'GoogleDNS8888'     => '8.8.8.8',
    'GoogleDNS8844'     => '8.8.4.4',
    'Quad9DNS9999'      => '9.9.9.9',
]));

// DPI suite URL — used only if the bundled copy is missing.
define('ZAPRET2_DPI_SUITE_URL', 'https://hyperion-cs.github.io/dpi-checkers/ru/tcp-16-20/suite.v2.json');
define('ZAPRET2_DPI_SUITE_FILE', '/usr/local/share/zapret2/dpi-suite.json');

/**
 * Host list for the DPI test. The bundled file is used first: downloading it
 * while a profile is active sends that request through dvtws2, and a broken
 * strategy makes every profile look like "Failed to fetch DPI suite".
 */
function zapret2_load_dpi_suite(): array
{
    $raw = '';
    if (is_readable(ZAPRET2_DPI_SUITE_FILE)) {
        $raw = (string) file_get_contents(ZAPRET2_DPI_SUITE_FILE);
    }
    if ($raw === '') {
        $ctx = stream_context_create([
            'http' => ['timeout' => 8],
            'ssl'  => ['verify_peer' => true, 'verify_peer_name' => true],
        ]);
        $raw = (string) @file_get_contents(ZAPRET2_DPI_SUITE_URL, false, $ctx);
    }
    $suite = json_decode($raw, true);
    return is_array($suite) ? $suite : [];
}

function zapret2_test_profile(string $profile, array $cfg, string $testMode): array
{
    global $config;

    $testCfg           = $cfg;
    $testCfg['profile'] = $profile;
    $config['installedpackages']['zapret2']['config'][0] = $testCfg;

    zapret2_stop();
    sleep(1);
    $started = zapret2_start();

    $results = ['started' => $started];

    if ($started) {
        sleep(2);
        if ($testMode === 'http') {
            $results['http']  = zapret2_run_http_test();
        } elseif ($testMode === 'dpi') {
            $results['dpi']   = zapret2_run_dpi_test();
        }
    }

    $config['installedpackages']['zapret2']['config'][0] = $cfg;

    return $results;
}

function zapret2_run_http_test(): array
{
    $httpTargets = unserialize(ZAPRET2_HTTP_TARGETS);
    $pingTargets = unserialize(ZAPRET2_PING_TARGETS);
    $results     = [];

    foreach ($httpTargets as $name => $url) {
        $results[$name] = [
            'url'   => $url,
            'http'  => zapret2_curl_check($url, ''),
            'tls12' => zapret2_curl_check($url, 'tls12'),
            'tls13' => zapret2_curl_check($url, 'tls13'),
            'ping'  => zapret2_ping_check(parse_url($url, PHP_URL_HOST)),
        ];
    }

    foreach ($pingTargets as $name => $ip) {
        $results[$name] = [
            'url'  => $ip,
            'ping' => zapret2_ping_check($ip),
        ];
    }

    return $results;
}

function zapret2_curl_check(string $url, string $tlsMode): array
{
    $timeout  = 5;
    $baseArgs = '-s -I -o /dev/null -w "%{http_code}" --max-time ' . $timeout
              . ' --connect-timeout ' . $timeout;

    $tlsArgs = match ($tlsMode) {
        'tls12' => ' --tlsv1.2 --tls-max 1.2',
        'tls13' => ' --tlsv1.3 --tls-max 1.3',
        default => ' --http1.1',
    };

    $cmd    = 'curl ' . $baseArgs . $tlsArgs . ' ' . escapeshellarg($url) . ' 2>&1';
    $output = [];
    $retval = 0;
    exec($cmd, $output, $retval);

    $raw    = trim(implode('', $output));
    $code   = (int) preg_replace('/\D.*/', '', $raw);
    $stderr = preg_replace('/^\d+/', '', $raw);

    if (stripos($stderr, 'does not support') !== false
        || stripos($stderr, 'not supported') !== false
        || stripos($stderr, 'unsupported') !== false
        || $retval === 35) {
        return ['status' => 'UNSUP', 'code' => 0];
    }

    if ($retval === 0 && $code >= 100 && $code < 600) {
        return ['status' => 'OK', 'code' => $code];
    }

    return ['status' => 'FAIL', 'code' => $code];
}

function zapret2_ping_check(string $host): array
{
    $output = [];
    $retval = 0;
    exec('ping -c 1 -W 2000 ' . escapeshellarg($host) . ' 2>/dev/null', $output, $retval);

    if ($retval !== 0) {
        return ['ok' => false, 'ms' => null];
    }

    foreach ($output as $line) {
        if (preg_match('/time[=<]([\d.]+)\s*ms/i', $line, $m)) {
            return ['ok' => true, 'ms' => (int) round((float) $m[1])];
        }
    }

    return ['ok' => false, 'ms' => null];
}

function zapret2_run_dpi_test(): array
{
    $suite = zapret2_load_dpi_suite();
    if ($suite === []) {
        return ['error' => 'DPI suite is missing'];
    }

    // Write 64KB random payload to temp file
    $payloadFile = tempnam('/tmp', 'zapret2_dpi_');
    $payload     = random_bytes(65536);
    file_put_contents($payloadFile, $payload);

    $results  = [];
    $timeout  = 5;

    foreach (array_slice($suite, 0, 20) as $target) {
        $host     = $target['host'] ?? '';
        $id       = $target['id']   ?? $host;
        $provider = ($target['country'] ?? '') . ' ' . ($target['provider'] ?? '');
        if ($host === '') {
            continue;
        }

        $row = ['host' => $host, 'label' => trim($provider . ' ' . $id), 'checks' => []];

        foreach (['http' => '--http1.1', 'tls12' => '--tlsv1.2 --tls-max 1.2', 'tls13' => '--tlsv1.3 --tls-max 1.3'] as $mode => $tlsArg) {
            $cmd    = 'curl -s -X POST --data-binary @' . escapeshellarg($payloadFile)
                    . ' -w "%{http_code} %{size_upload} %{size_download} %{time_total}"'
                    . ' -o /dev/null -m ' . $timeout . ' ' . $tlsArg
                    . ' ' . escapeshellarg('https://' . $host) . ' 2>/dev/null';
            $out    = [];
            $retval = 0;
            exec($cmd, $out, $retval);

            $parts    = preg_split('/\s+/', trim(implode('', $out)));
            $code     = (int) ($parts[0] ?? 0);
            $upBytes  = (int) ($parts[1] ?? 0);
            $downBytes = (int) ($parts[2] ?? 0);
            $timeSec  = (float) str_replace(',', '.', $parts[3] ?? '0');

            // DPI freeze pattern: sent data, got nothing, timed out
            $frozen = $upBytes > 1000 && $downBytes === 0 && $timeSec >= ($timeout - 0.5) && $retval !== 0;

            if ($retval === 35 || $retval === 4) {
                $status = 'UNSUP';
            } elseif ($frozen) {
                $status = 'BLOCKED';
            } elseif ($retval === 0 && $code >= 100) {
                $status = 'OK';
            } else {
                $status = 'FAIL';
            }

            $row['checks'][$mode] = [
                'status'    => $status,
                'code'      => $code,
                'up_kb'     => round($upBytes / 1024, 1),
                'down_kb'   => round($downBytes / 1024, 1),
                'time_ms'   => (int) round($timeSec * 1000),
            ];
        }

        $results[] = $row;
    }

    @unlink($payloadFile);

    return $results;
}

// ---------------------------------------------------------------------------
// Telegram MTProxy (ZapretGUI telegram_proxy, headless)
// ---------------------------------------------------------------------------

define('ZAPRET2_TGPROXY_PORT', 1353);
define('ZAPRET2_TGPROXY_SECRET', '/usr/local/etc/zapret2/tgproxy.secret');
define('ZAPRET2_TGPROXY_JSON', '/usr/local/etc/zapret2/tgproxy.json');
define('ZAPRET2_TGPROXY_PID', '/var/run/zapret2-tgproxy.pid');
define('ZAPRET2_TGPROXY_LOG', '/var/log/zapret2-tgproxy.log');
define('ZAPRET2_TGPROXY_RC', '/usr/local/etc/rc.d/zapret2_tgproxy');
define('ZAPRET2_TGPROXY_REV', '/usr/local/share/zapret2/tgproxy-src/REVISION');
define('ZAPRET2_TGPROXY_MARK', '/usr/local/share/zapret2/tgproxy-src/telegram_proxy/wss_proxy.py');
define('ZAPRET2_TGPROXY_FETCH', '/usr/local/share/zapret2/tgproxy-fetch.sh');
define('ZAPRET2_TGPROXY_HOSTS_MARK', '# --- Telegram Proxy (auto-managed by Zapret 2 GUI) ---');
define('ZAPRET2_TGPROXY_RELAY_IP', '149.154.167.220');

function zapret2_lan_ipv4(): string
{
    global $config;
    $candidates = [];
    foreach ($config['interfaces'] ?? [] as $name => $iface) {
        if (!is_array($iface)) {
            continue;
        }
        $ip = $iface['ipaddr'] ?? '';
        if (!filter_var($ip, FILTER_VALIDATE_IP, FILTER_FLAG_IPV4)) {
            continue;
        }
        if (!filter_var($ip, FILTER_VALIDATE_IP, FILTER_FLAG_NO_PRIV_RANGE | FILTER_FLAG_NO_RES_RANGE)) {
            $candidates[] = [$name === 'lan' ? 0 : 1, str_starts_with($ip, '192.168.') ? 0 : 1, $ip];
        }
    }
    if ($candidates !== []) {
        usort($candidates, static function (array $a, array $b): int {
            return $a[0] <=> $b[0] ?: $a[1] <=> $b[1] ?: strcmp($a[2], $b[2]);
        });
        return $candidates[0][2];
    }
    return '127.0.0.1';
}

function zapret2_tgproxy_running(): bool
{
    if (!is_file(ZAPRET2_TGPROXY_PID)) {
        return false;
    }
    $pid = (int) trim((string) file_get_contents(ZAPRET2_TGPROXY_PID));
    if ($pid <= 0) {
        return false;
    }
    if (function_exists('posix_kill')) {
        return posix_kill($pid, 0);
    }
    $out = [];
    $code = 0;
    exec('/bin/kill -0 ' . $pid . ' 2>/dev/null', $out, $code);
    return $code === 0;
}

function zapret2_tgproxy_domain(string $value): string
{
    $text = strtolower(trim($value, " \t\r\n."));
    if ($text === '' || strlen($text) > 253 || !str_contains($text, '.')) {
        return '';
    }
    if (!preg_match('/^(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$/', $text)) {
        return '';
    }
    return $text;
}

function zapret2_tgproxy_domains(string $raw): array
{
    $out = [];
    foreach (preg_split('/[\r\n,;]+/', $raw) ?: [] as $line) {
        $domain = zapret2_tgproxy_domain($line);
        if ($domain !== '' && !in_array($domain, $out, true)) {
            $out[] = $domain;
        }
    }
    return $out;
}

function zapret2_tgproxy_dc_overrides(string $raw): array
{
    $out = [];
    foreach (preg_split('/[\r\n]+/', $raw) ?: [] as $line) {
        $line = trim($line);
        if ($line === '' || $line[0] === '#') {
            continue;
        }
        if (!preg_match('/^(1|2|3|4|5|203)\s*[:=]\s*(\d{1,3}(?:\.\d{1,3}){3})$/', $line, $m)) {
            continue;
        }
        if (!filter_var($m[2], FILTER_VALIDATE_IP, FILTER_FLAG_IPV4)) {
            continue;
        }
        $out[$m[1]] = $m[2];
    }
    return $out;
}

function zapret2_tgproxy_view(?array $cfg = null): array
{
    if ($cfg === null) {
        $cfg = zapret2_get_config();
    }
    $secret = strtolower(trim((string) ($cfg['tgproxy_secret'] ?? '')));
    if (!preg_match('/^[0-9a-f]{32}$/', $secret) && is_file(ZAPRET2_TGPROXY_SECRET)) {
        $secret = strtolower(trim((string) file_get_contents(ZAPRET2_TGPROXY_SECRET)));
    }
    if (!preg_match('/^[0-9a-f]{32}$/', $secret)) {
        $secret = '';
    }
    $pool = (int) ($cfg['tgproxy_pool_size'] ?? 4);
    if ($pool < 0 || $pool > 32) {
        $pool = 4;
    }
    $buffer = (int) ($cfg['tgproxy_buffer_kb'] ?? 256);
    if ($buffer < 4 || $buffer > 4096) {
        $buffer = 256;
    }
    $upstreamPort = (int) ($cfg['tgproxy_upstream_port'] ?? 1080);
    if ($upstreamPort < 1 || $upstreamPort > 65535) {
        $upstreamPort = 1080;
    }
    $dc = zapret2_tgproxy_dc_overrides((string) ($cfg['tgproxy_dc_ip'] ?? ''));

    return [
        'enabled'            => ($cfg['tgproxy_enabled'] ?? '') === 'on',
        'host'               => ($cfg['tgproxy_host'] ?? '0.0.0.0') === '127.0.0.1' ? '127.0.0.1' : '0.0.0.0',
        'port'               => zapret2_tgproxy_port($cfg),
        'mode'               => ($cfg['tgproxy_mode'] ?? 'mtproxy') === 'socks5' ? 'socks5' : 'mtproxy',
        'secret'             => $secret,
        'fake_tls_domain'    => zapret2_tgproxy_domain((string) ($cfg['tgproxy_fake_tls_domain'] ?? '')),
        'proxy_protocol'     => ($cfg['tgproxy_proxy_protocol'] ?? '') === 'on',
        'pool_size'          => $pool,
        'buffer_kb'          => $buffer,
        'upstream_enabled'   => ($cfg['tgproxy_upstream_enabled'] ?? '') === 'on',
        'upstream_mode'      => ($cfg['tgproxy_upstream_mode'] ?? 'fallback') === 'always' ? 'always' : 'fallback',
        'upstream_host'      => trim((string) ($cfg['tgproxy_upstream_host'] ?? '')),
        'upstream_port'      => $upstreamPort,
        'upstream_user'      => (string) ($cfg['tgproxy_upstream_user'] ?? ''),
        'upstream_pass'      => (string) ($cfg['tgproxy_upstream_pass'] ?? ''),
        'upstream_udp'       => ($cfg['tgproxy_upstream_udp'] ?? '') === 'on',
        'cf_enabled'         => ($cfg['tgproxy_cf_enabled'] ?? '') === 'on',
        'cf_domains'         => zapret2_tgproxy_domains((string) ($cfg['tgproxy_cf_domains'] ?? '')),
        'cf_domains_text'    => (string) ($cfg['tgproxy_cf_domains'] ?? ''),
        'cf_worker_enabled'  => ($cfg['tgproxy_cf_worker_enabled'] ?? '') === 'on',
        'cf_worker_domains'  => zapret2_tgproxy_domains((string) ($cfg['tgproxy_cf_worker_domains'] ?? '')),
        'cf_worker_text'     => (string) ($cfg['tgproxy_cf_worker_domains'] ?? ''),
        'dc_overrides'       => $dc,
        'dc_text'            => (string) ($cfg['tgproxy_dc_ip'] ?? ''),
    ];
}

function zapret2_tgproxy_config_from_post(array $base): array
{
    $port = (int) ($_POST['tgproxy_port'] ?? ZAPRET2_TGPROXY_PORT);
    if ($port < 1 || $port > 65535) {
        $port = ZAPRET2_TGPROXY_PORT;
    }
    $pool = (int) ($_POST['tgproxy_pool_size'] ?? 4);
    if ($pool < 0 || $pool > 32) {
        $pool = 4;
    }
    $buffer = (int) ($_POST['tgproxy_buffer_kb'] ?? 256);
    if ($buffer < 4 || $buffer > 4096) {
        $buffer = 256;
    }
    $upstreamPort = (int) ($_POST['tgproxy_upstream_port'] ?? 1080);
    if ($upstreamPort < 1 || $upstreamPort > 65535) {
        $upstreamPort = 1080;
    }
    $secret = strtolower(trim((string) ($_POST['tgproxy_secret'] ?? '')));
    $dc = zapret2_tgproxy_dc_overrides((string) ($_POST['tgproxy_dc_ip'] ?? ''));
    $dcText = [];
    foreach ($dc as $id => $ip) {
        $dcText[] = $id . ':' . $ip;
    }
    $upstreamHost = trim((string) ($_POST['tgproxy_upstream_host'] ?? ''));
    if (strlen($upstreamHost) > 253 || preg_match('/\s/', $upstreamHost)) {
        $upstreamHost = '';
    }

    $base['tgproxy_enabled'] = !empty($_POST['tgproxy_enabled']) ? 'on' : '';
    $base['tgproxy_host'] = ($_POST['tgproxy_host'] ?? '') === '127.0.0.1' ? '127.0.0.1' : '0.0.0.0';
    $base['tgproxy_port'] = $port;
    $base['tgproxy_mode'] = ($_POST['tgproxy_mode'] ?? '') === 'socks5' ? 'socks5' : 'mtproxy';
    $base['tgproxy_secret'] = preg_match('/^[0-9a-f]{32}$/', $secret) ? $secret : (string) ($base['tgproxy_secret'] ?? '');
    $base['tgproxy_fake_tls_domain'] = zapret2_tgproxy_domain((string) ($_POST['tgproxy_fake_tls_domain'] ?? ''));
    $base['tgproxy_proxy_protocol'] = !empty($_POST['tgproxy_proxy_protocol']) ? 'on' : '';
    $base['tgproxy_pool_size'] = $pool;
    $base['tgproxy_buffer_kb'] = $buffer;
    $base['tgproxy_upstream_enabled'] = !empty($_POST['tgproxy_upstream_enabled']) ? 'on' : '';
    $base['tgproxy_upstream_mode'] = ($_POST['tgproxy_upstream_mode'] ?? '') === 'always' ? 'always' : 'fallback';
    $base['tgproxy_upstream_host'] = $upstreamHost;
    $base['tgproxy_upstream_port'] = $upstreamPort;
    $base['tgproxy_upstream_user'] = trim((string) ($_POST['tgproxy_upstream_user'] ?? ''));
    $base['tgproxy_upstream_pass'] = (string) ($_POST['tgproxy_upstream_pass'] ?? '');
    $base['tgproxy_upstream_udp'] = !empty($_POST['tgproxy_upstream_udp']) ? 'on' : '';
    $base['tgproxy_cf_enabled'] = !empty($_POST['tgproxy_cf_enabled']) ? 'on' : '';
    $base['tgproxy_cf_domains'] = implode("\n", zapret2_tgproxy_domains((string) ($_POST['tgproxy_cf_domains'] ?? '')));
    $base['tgproxy_cf_worker_enabled'] = !empty($_POST['tgproxy_cf_worker_enabled']) ? 'on' : '';
    $base['tgproxy_cf_worker_domains'] = implode("\n", zapret2_tgproxy_domains((string) ($_POST['tgproxy_cf_worker_domains'] ?? '')));
    $base['tgproxy_dc_ip'] = implode("\n", $dcText);
    return $base;
}

function zapret2_tgproxy_link(array $view, string $server): string
{
    if ($view['mode'] === 'socks5') {
        return 'tg://socks?server=' . rawurlencode($server) . '&port=' . $view['port'];
    }
    if (!preg_match('/^[0-9a-f]{32}$/', $view['secret'])) {
        return '';
    }
    $secret = 'dd' . $view['secret'];
    if ($view['fake_tls_domain'] !== '') {
        $secret = 'ee' . $view['secret'] . bin2hex($view['fake_tls_domain']);
    }
    return 'tg://proxy?server=' . rawurlencode($server) . '&port=' . $view['port'] . '&secret=' . $secret;
}

function zapret2_tgproxy_info(): array
{
    $view   = zapret2_tgproxy_view();
    $lan    = zapret2_lan_ipv4();
    $server = $view['host'] === '127.0.0.1' ? '127.0.0.1' : $lan;

    return [
        'running'    => zapret2_tgproxy_running(),
        'ip'         => $server,
        'lan_ip'     => $lan,
        'host'       => $view['host'],
        'port'       => $view['port'],
        'mode'       => $view['mode'],
        'link'       => zapret2_tgproxy_link($view, $server),
        'local_link' => zapret2_tgproxy_link($view, '127.0.0.1'),
        'view'       => $view,
    ];
}

function zapret2_tgproxy_host_domains(): array
{
    return [
        'zws4.web.telegram.org', 'vesta.web.telegram.org', 'core.telegram.org', 'my.telegram.org',
        'oauth.telegram.org', 'vesta-1.web.telegram.org', 'venus-1.web.telegram.org', 'telegram.me',
        'telegram.dog', 'telegram.space', 'telesco.pe', 'cdn.telesco.pe', 'cdn1.telesco.pe',
        'cdn2.telesco.pe', 'cdn3.telesco.pe', 'cdn4.telesco.pe', 'cdn5.telesco.pe', 'cdn6.telesco.pe',
        'tg.dev', 'oauth.tg.dev', 'telegram.org', 'desktop.telegram.org', 'macos.telegram.org',
        't.me', 'api.telegram.org', 'td.telegram.org', 'venus.web.telegram.org', 'web.telegram.org',
        'kws2-1.web.telegram.org', 'kws2.web.telegram.org', 'kws4-1.web.telegram.org', 'kws4.web.telegram.org',
        'zws2-1.web.telegram.org', 'zws2.web.telegram.org', 'zws4-1.web.telegram.org',
    ];
}

function zapret2_tgproxy_hosts_status(): array
{
    $text = is_file('/etc/hosts') ? (string) file_get_contents('/etc/hosts') : '';
    $present = 0;
    $inBlock = false;
    foreach (preg_split('/\r\n|\n|\r/', $text) ?: [] as $line) {
        if (trim($line) === ZAPRET2_TGPROXY_HOSTS_MARK) {
            $inBlock = true;
            continue;
        }
        if (!$inBlock) {
            continue;
        }
        if (str_starts_with($line, ZAPRET2_TGPROXY_RELAY_IP . ' ')) {
            $present++;
            continue;
        }
        if (trim($line) !== '') {
            break;
        }
    }
    return ['present' => $present, 'total' => count(zapret2_tgproxy_host_domains())];
}

function zapret2_tgproxy_hosts_write(bool $add): bool
{
    $path = '/etc/hosts';
    $text = is_file($path) ? (string) file_get_contents($path) : '';
    $kept = [];
    $skip = false;
    foreach (preg_split('/\r\n|\n|\r/', $text) ?: [] as $line) {
        if (trim($line) === ZAPRET2_TGPROXY_HOSTS_MARK) {
            $skip = true;
            continue;
        }
        if ($skip) {
            if (str_starts_with($line, ZAPRET2_TGPROXY_RELAY_IP . ' ') || trim($line) === '') {
                continue;
            }
            $skip = false;
        }
        $kept[] = $line;
    }
    while ($kept !== [] && trim($kept[array_key_last($kept)]) === '') {
        array_pop($kept);
    }
    if ($add) {
        if ($kept !== []) {
            $kept[] = '';
        }
        $kept[] = ZAPRET2_TGPROXY_HOSTS_MARK;
        foreach (zapret2_tgproxy_host_domains() as $domain) {
            $kept[] = ZAPRET2_TGPROXY_RELAY_IP . ' ' . $domain;
        }
    }
    $body = implode("\n", $kept);
    if ($body !== '') {
        $body .= "\n";
    }
    return file_put_contents($path, $body) !== false;
}

function zapret2_tgproxy_nginx_config(string $domain, int $port): string
{
    $domain = zapret2_tgproxy_domain($domain);
    if ($domain === '') {
        $domain = 'front.example.com';
    }
    if ($port < 1 || $port > 65535) {
        $port = ZAPRET2_TGPROXY_PORT;
    }
    return "upstream mtproxy {\n"
        . "    server 127.0.0.1:{$port};\n"
        . "}\n\n"
        . "map \$ssl_preread_server_name \$sni_name {\n"
        . "    hostnames;\n"
        . "    {$domain} mtproxy;\n"
        . "}\n\n"
        . "server {\n"
        . "    listen 443;\n"
        . "    proxy_protocol on;\n"
        . "    set_real_ip_from unix:;\n"
        . "    proxy_pass \$sni_name;\n"
        . "    ssl_preread on;\n"
        . "}\n";
}

function zapret2_tgproxy_probe(string $ip, int $port, float $timeout = 2.0): array
{
    $errno = 0;
    $error = '';
    $started = microtime(true);
    $socket = @fsockopen($ip, $port, $errno, $error, $timeout);
    $ms = (int) round((microtime(true) - $started) * 1000);
    if (!is_resource($socket)) {
        return ['ok' => false, 'ms' => $ms, 'error' => $error !== '' ? $error : ('errno ' . $errno)];
    }
    fclose($socket);
    return ['ok' => true, 'ms' => $ms, 'error' => ''];
}

function zapret2_tgproxy_diagnose(): array
{
    $view = zapret2_tgproxy_view();
    $lines = [];
    $lines[] = 'Прокси: ' . (zapret2_tgproxy_running() ? 'работает' : 'остановлен')
        . ', ' . $view['host'] . ':' . $view['port']
        . ', режим ' . ($view['mode'] === 'mtproxy' ? 'MTProxy' : 'SOCKS5');
    $local = zapret2_tgproxy_probe('127.0.0.1', $view['port'], 1.5);
    $lines[] = 'Локальный порт 127.0.0.1:' . $view['port'] . ': '
        . ($local['ok'] ? ('OK (' . $local['ms'] . ' ms)') : ('нет ответа (' . $local['error'] . ')'));
    $lines[] = '';
    $lines[] = 'Доступность адресов Telegram (TCP 443):';
    $targets = [
        '149.154.167.220' => 'WSS relay',
        '149.154.167.50'  => 'DC2',
        '149.154.167.91'  => 'DC4',
        '149.154.175.53'  => 'DC1',
        '91.108.56.134'   => 'DC5',
        '91.105.192.100'  => 'DC203',
    ];
    $reachable = 0;
    foreach ($targets as $ip => $label) {
        $probe = zapret2_tgproxy_probe($ip, 443, 2.0);
        if ($probe['ok']) {
            $reachable++;
            $lines[] = '  ' . $ip . ' (' . $label . '): TCP OK (' . $probe['ms'] . ' ms)';
        } else {
            $lines[] = '  ' . $ip . ' (' . $label . '): TIMEOUT (' . $probe['ms'] . ' ms)';
        }
    }
    if ($reachable === 0) {
        $lines[] = '  Ни один адрес не ответил. Прокси пойдёт через Cloudflare и WSS-фронты.';
    }
    return $lines;
}

function zapret2_tgproxy_port(?array $cfg = null): int
{
    if ($cfg === null) {
        $cfg = zapret2_get_config();
    }
    $port = (int) ($cfg['tgproxy_port'] ?? ZAPRET2_TGPROXY_PORT);
    if ($port < 1 || $port > 65535) {
        return ZAPRET2_TGPROXY_PORT;
    }
    return $port;
}

function zapret2_tgproxy_write_port(?array $cfg = null): void
{
    zapret2_tgproxy_write_runtime($cfg);
}

function zapret2_tgproxy_write_runtime(?array $cfg = null): void
{
    if ($cfg === null) {
        $cfg = zapret2_get_config();
    }
    $view = zapret2_tgproxy_view($cfg);
    if ($view['secret'] === '' && $view['mode'] === 'mtproxy') {
        $view['secret'] = bin2hex(random_bytes(16));
        $cfg['tgproxy_secret'] = $view['secret'];
        zapret2_save_config($cfg);
    }
    $document = [
        'host'            => $view['host'],
        'port'            => $view['port'],
        'mode'            => $view['mode'],
        'secret'          => $view['secret'],
        'fake_tls_domain' => $view['fake_tls_domain'],
        'proxy_protocol'  => $view['proxy_protocol'],
        'pool_size'       => $view['pool_size'],
        'buffer_kb'       => $view['buffer_kb'],
        'upstream'        => $view['upstream_enabled'] && $view['upstream_host'] !== '' ? [
            'host'        => $view['upstream_host'],
            'port'        => $view['upstream_port'],
            'username'    => $view['upstream_user'],
            'password'    => $view['upstream_pass'],
            'mode'        => $view['upstream_mode'],
            'udp_enabled' => $view['upstream_udp'],
        ] : null,
        'cloudflare'      => [
            'enabled'        => $view['cf_enabled'],
            'domains'        => $view['cf_domains'],
            'worker_enabled' => $view['cf_worker_enabled'],
            'worker_domains' => $view['cf_worker_domains'],
        ],
        'dc_overrides'    => $view['dc_overrides'],
    ];
    file_put_contents(ZAPRET2_TGPROXY_JSON, json_encode($document, JSON_PRETTY_PRINT | JSON_UNESCAPED_SLASHES) . "\n");
    chmod(ZAPRET2_TGPROXY_JSON, 0600);
    if ($view['secret'] !== '') {
        file_put_contents(ZAPRET2_TGPROXY_SECRET, $view['secret'] . "\n");
        chmod(ZAPRET2_TGPROXY_SECRET, 0600);
    }
    file_put_contents('/usr/local/etc/zapret2/tgproxy.port', (string) $view['port'] . "\n");
    chmod('/usr/local/etc/zapret2/tgproxy.port', 0644);
}

function zapret2_tgproxy_rc(string $action): bool
{
    if (!in_array($action, ['onestart', 'onestop', 'onerestart'], true)) {
        return false;
    }
    if (!is_file(ZAPRET2_TGPROXY_RC)) {
        zapret2_log('tgproxy rc script missing');
        return false;
    }
    zapret2_tgproxy_write_port();
    $out  = [];
    $code = 0;
    exec('/bin/sh ' . escapeshellarg(ZAPRET2_TGPROXY_RC) . ' ' . $action . ' 2>&1', $out, $code);
    zapret2_log('tgproxy ' . $action . ' rc=' . $code . ' ' . implode(' | ', $out));
    return $code === 0;
}

function zapret2_tgproxy_apply(): bool
{
    $cfg    = zapret2_get_config();
    $enable = ($cfg['tgproxy_enabled'] ?? '') === 'on';
    zapret2_set_rcconf($enable, 'zapret2_tgproxy_enable');

    if (!is_file(ZAPRET2_TGPROXY_RC)) {
        zapret2_log('tgproxy rc script missing');
        return false;
    }

    return zapret2_tgproxy_rc($enable ? 'onerestart' : 'onestop');
}

function zapret2_revision_read(string $path): array
{
    $out = [];
    if (!is_file($path)) {
        return $out;
    }
    foreach (file($path, FILE_IGNORE_NEW_LINES) ?: [] as $line) {
        $line = trim($line);
        if ($line === '' || !str_contains($line, ' ')) {
            continue;
        }
        [$key, $value] = explode(' ', $line, 2);
        if (preg_match('/^[a-z]+$/', $key)) {
            $out[$key] = $value;
        }
    }
    return $out;
}

function zapret2_revision_short(string $commit): string
{
    if (preg_match('/^[0-9a-f]{7,}$/', $commit)) {
        return substr($commit, 0, 12);
    }
    return '';
}

function zapret2_tgproxy_sources_info(): array
{
    $rev = zapret2_revision_read(ZAPRET2_TGPROXY_REV);
    return [
        'present' => is_file(ZAPRET2_TGPROXY_MARK),
        'commit'  => (string) ($rev['commit'] ?? ''),
        'date'    => (string) ($rev['date'] ?? ''),
        'source'  => (string) ($rev['source'] ?? ''),
    ];
}

function zapret2_tgproxy_update_sources(): array
{
    set_time_limit(180);
    if (!is_file(ZAPRET2_TGPROXY_FETCH)) {
        return ['ok' => false, 'message' => 'Не найден скрипт обновления кода прокси.'];
    }
    $out = [];
    $code = 0;
    exec('/bin/sh ' . escapeshellarg(ZAPRET2_TGPROXY_FETCH) . ' --force 2>&1', $out, $code);
    $text = trim(implode("\n", $out));
    zapret2_log('tgproxy update rc=' . $code . ' ' . str_replace("\n", ' | ', $text));
    if ($code !== 0) {
        $detail = $text !== '' ? $text : 'скрипт завершился с ошибкой';
        return ['ok' => false, 'message' => 'Не удалось обновить код прокси. ' . $detail];
    }
    $info = zapret2_tgproxy_sources_info();
    $short = zapret2_revision_short($info['commit']);
    $which = $short !== '' ? (' до ' . $short) : '';
    if (zapret2_tgproxy_running()) {
        $restarted = zapret2_tgproxy_rc('onerestart');
        if (!$restarted) {
            return ['ok' => false, 'message' => 'Код прокси обновлён' . $which . ', но перезапуск не выполнился.'];
        }
        return ['ok' => true, 'message' => 'Код прокси обновлён' . $which . '. Прокси перезапущен.'];
    }
    return ['ok' => true, 'message' => 'Код прокси обновлён' . $which . '. Он подхватится при следующем запуске.'];
}

function zapret2_orch_strategy_body(string $raw): string
{
    $lines = [];
    foreach (preg_split('/\r\n|\n|\r/', $raw) ?: [] as $line) {
        $line = trim($line);
        if (str_starts_with($line, '--lua-desync=')) {
            $lines[] = $line;
        }
    }
    return implode("\n", $lines);
}

function zapret2_orch_sources_info(): array
{
    $rev = zapret2_revision_read(ZAPRET2_ORCH_REV);
    $body = is_file(ZAPRET2_ORCH_STRATEGIES)
        ? zapret2_orch_strategy_body((string) file_get_contents(ZAPRET2_ORCH_STRATEGIES))
        : '';
    $count = $body === '' ? 0 : substr_count($body, "\n") + 1;
    return [
        'present' => is_file(ZAPRET2_ORCH_STRATEGIES),
        'commit'  => (string) ($rev['commit'] ?? ''),
        'date'    => (string) ($rev['date'] ?? ''),
        'kept'    => (int) ($rev['kept'] ?? $count),
        'dropped' => (int) ($rev['dropped'] ?? 0),
        'blobs'   => (int) ($rev['blobs'] ?? 0),
        'missing' => (int) ($rev['missing'] ?? 0),
        'source'  => (string) ($rev['source'] ?? ''),
        'count'   => $count,
    ];
}

function zapret2_orch_update(): array
{
    set_time_limit(180);
    if (!is_file(ZAPRET2_ORCH_FETCH)) {
        return ['ok' => false, 'message' => 'Не найден скрипт обновления стратегий.'];
    }
    $before = is_file(ZAPRET2_ORCH_STRATEGIES)
        ? zapret2_orch_strategy_body((string) file_get_contents(ZAPRET2_ORCH_STRATEGIES))
        : '';
    $out = [];
    $code = 0;
    exec('/bin/sh ' . escapeshellarg(ZAPRET2_ORCH_FETCH) . ' 2>&1', $out, $code);
    $text = trim(implode("\n", $out));
    zapret2_log('orchestrator strategies rc=' . $code . ' ' . str_replace("\n", ' | ', $text));
    if ($code !== 0) {
        $detail = $text !== '' ? $text : 'скрипт завершился с ошибкой';
        return ['ok' => false, 'message' => 'Не удалось обновить стратегии. ' . $detail];
    }
    $after = is_file(ZAPRET2_ORCH_STRATEGIES)
        ? zapret2_orch_strategy_body((string) file_get_contents(ZAPRET2_ORCH_STRATEGIES))
        : '';
    $info = zapret2_orch_sources_info();
    $short = zapret2_revision_short($info['commit']);
    $which = $short !== '' ? (' до ' . $short) : '';
    $counts = ' Взято ' . $info['kept'] . ', отброшено ' . $info['dropped'] . ', скачано файлов ' . $info['blobs'] . '.';
    if ($before === $after) {
        return ['ok' => true, 'message' => 'Стратегии уже совпадают' . $which . '.' . $counts . ' Обучение сохранено.'];
    }
    $reset = '';
    if (is_file(ZAPRET2_LEARNED_FILE)) {
        @unlink(ZAPRET2_LEARNED_FILE . '.bak');
        if (@rename(ZAPRET2_LEARNED_FILE, ZAPRET2_LEARNED_FILE . '.bak')) {
            $reset = ' Сохранённые стратегии сброшены.';
        }
    }
    $cfg = zapret2_get_config();
    if (($cfg['profile'] ?? '') === 'fs_orch' && zapret2_is_running()) {
        if (!zapret2_restart()) {
            return ['ok' => false, 'message' => 'Стратегии обновлены' . $which . ', но Zapret2 не перезапустился.' . $counts . $reset];
        }
        return ['ok' => true, 'message' => 'Стратегии обновлены' . $which . '.' . $counts . ' Zapret2 перезапущен.' . $reset];
    }
    return ['ok' => true, 'message' => 'Стратегии обновлены' . $which . '.' . $counts . ' Список подхватится при следующем запуске.' . $reset];
}

// ---------------------------------------------------------------------------
// Host lists edited from Services → Zapret2 → Lists
// ---------------------------------------------------------------------------

function zapret2_list_catalog(): array
{
    return [
        'exclude' => [
            'file'      => 'list-exclude.txt',
            'user_file' => 'list-exclude-user.txt',
            'title'     => 'Exclusions',
            'help'      => 'Zapret does not touch these names. A name covers its subdomains, so sber.ru also covers online.sber.ru.',
            'update'    => true,
        ],
        'user' => [
            'file'   => 'list-user.txt',
            'title'  => 'My names',
            'help'   => 'These names take the YouTube strategy in Flowseal and preset profiles. They are also added when a legacy profile is limited to YouTube or Discord. The Orchestrator learns them by default, including when the same name is in Exclusions or Video CDN. Choose another profile below to pin them.',
            'update' => false,
        ],
        'google' => [
            'file'      => 'list-google.txt',
            'user_file' => 'list-google-user.txt',
            'title'     => 'Google',
            'help'      => 'YouTube and Google names. The YouTube part of a Flowseal or preset profile matches this list. The Orchestrator learns them by default. Choose a profile below to pin this list.',
            'update'    => false,
        ],
        'video' => [
            'file'      => 'list-googlevideo.txt',
            'user_file' => 'list-googlevideo-user.txt',
            'title'     => 'Video CDN',
            'help'      => 'By default the Orchestrator restores the TCP window on these names, then splits the ClientHello. The tiny SYN window is what gets past DPI. wssize_fixer puts the real window back so the video is not stuck slow. An empty list is not installed. A name that is also in My names follows the My names profile.',
            'update'    => false,
        ],
        'discord' => [
            'file'      => 'list-discord.txt',
            'user_file' => 'list-discord-user.txt',
            'title'     => 'Discord',
            'help'      => 'Discord names. The Orchestrator learns TCP to these names by default. Voice still uses the rotating UDP strategies and does not follow this choice.',
            'update'    => false,
        ],
    ];
}

function zapret2_list_user_file(string $id): string
{
    return (string) (zapret2_list_catalog()[$id]['user_file'] ?? '');
}

function zapret2_list_user_file_for(string $file): string
{
    foreach (zapret2_list_catalog() as $item) {
        if (($item['file'] ?? '') === $file) {
            return (string) ($item['user_file'] ?? '');
        }
    }
    return '';
}

function zapret2_list_file_ok(string $file): bool
{
    return (bool) preg_match('/^list-[a-z0-9]+(-[a-z0-9]+)*\.txt$/', $file);
}

function zapret2_list_profile_ids(): array
{
    return ['user', 'google', 'video', 'discord'];
}

function zapret2_list_profile_keys(): array
{
    return array_merge(zapret2_list_profile_ids(), ['other']);
}

function zapret2_list_profile_defaults(): array
{
    return [
        'user'    => 'rotate',
        'google'  => 'rotate',
        'video'   => 'window',
        'discord' => 'rotate',
        'other'   => 'rotate',
    ];
}

function zapret2_list_profiles(): array
{
    $out = zapret2_list_profile_defaults();
    $raw = str_replace("\r", '', (string) (zapret2_get_config()['list_profile'] ?? ''));
    foreach (explode("\n", $raw) as $line) {
        $line = trim($line);
        if (preg_match('/^(user|google|video|discord)=(rotate|window|[0-9a-f]{12})$/', $line, $match)) {
            $out[$match[1]] = $match[2];
        } elseif (preg_match('/^(other)=(rotate|pass|[0-9a-f]{12})$/', $line, $match)) {
            $out[$match[1]] = $match[2];
        }
    }
    return $out;
}

function zapret2_list_profile_options(): array
{
    $options = [
        'rotate' => gettext('Orchestrator — learn a strategy per site'),
        'window' => gettext('Window restore — wssize_fixer, then split'),
    ];
    foreach (zapret2_orch_order_rows('tls') as $row) {
        if ($row['id'] !== '' && $row['name'] !== '') {
            $options[$row['id']] = $row['name'];
        }
    }
    return $options;
}

function zapret2_list_other_options(): array
{
    $options = zapret2_list_profile_options();
    unset($options['window']);
    $options = ['rotate' => $options['rotate']] + ['pass' => gettext('Passed through')] + $options;
    return $options;
}

function zapret2_list_profile_option_set(string $id): array
{
    return $id === 'other' ? zapret2_list_other_options() : zapret2_list_profile_options();
}

function zapret2_list_profile_effective(string $id): string
{
    $defaults = zapret2_list_profile_defaults();
    $choice = zapret2_list_profiles()[$id] ?? ($defaults[$id] ?? 'rotate');
    if ($id === 'other') {
        if ($choice === 'rotate' || $choice === 'pass') {
            return $choice;
        }
        if (zapret2_orch_tls_strategy_lines($choice) !== []) {
            return $choice;
        }
        return 'rotate';
    }
    if ($choice === 'rotate' || $choice === 'window') {
        return $choice;
    }
    if (zapret2_orch_tls_strategy_lines($choice) !== []) {
        return $choice;
    }
    return $defaults[$id] ?? 'rotate';
}

function zapret2_list_running_text(string $id): string
{
    $profile = (string) (zapret2_get_config()['profile'] ?? 'default');
    $choice = zapret2_list_profile_effective($id);
    $label = zapret2_list_profile_option_set($id)[$choice] ?? $choice;
    if ($profile !== 'fs_orch') {
        $active = zapret2_profile_labels()[$profile] ?? $profile;
        return sprintf(gettext('Active profile is %1$s. The Orchestrator would use %2$s.'), $active, $label);
    }
    return $label;
}

function zapret2_list_save_profile(string $id, string $choice): array
{
    if (!in_array($id, zapret2_list_profile_keys(), true)) {
        return zapret2_list_fail(gettext('This list has no profile.'));
    }
    if (!isset(zapret2_list_profile_option_set($id)[$choice])) {
        return zapret2_list_fail(gettext('Unknown profile.'));
    }
    $map = zapret2_list_profiles();
    $map[$id] = $choice;
    $lines = [];
    $defaults = zapret2_list_profile_defaults();
    foreach (zapret2_list_profile_keys() as $key) {
        $lines[] = $key . '=' . ($map[$key] ?? $defaults[$key] ?? 'rotate');
    }
    $cfg = zapret2_get_config();
    $cfg['list_profile'] = implode("\n", $lines);
    zapret2_save_config($cfg);
    return zapret2_list_done(gettext('Profile saved.'), zapret2_list_reload(true));
}

function zapret2_list_token(string $raw): string
{
    $raw = strtolower(trim($raw));
    if ($raw === '' || $raw[0] === '#') {
        return '';
    }
    $raw = preg_replace('#^[a-z][a-z0-9+.-]*://#', '', $raw) ?? $raw;
    $raw = preg_replace('~[/?#].*$~', '', $raw) ?? $raw;
    if (str_contains($raw, '@')) {
        $raw = substr($raw, strrpos($raw, '@') + 1);
    }
    $raw = preg_replace('#:\d+$#', '', $raw) ?? $raw;
    $raw = rtrim($raw, '.');
    $raw = ltrim($raw, '*.');
    if ($raw === '' || strlen($raw) > 253) {
        return '';
    }
    if (preg_match('/^[0-9]{1,3}(\.[0-9]{1,3}){3}$/', $raw)) {
        foreach (explode('.', $raw) as $octet) {
            if ((int) $octet > 255) {
                return '';
            }
        }
        return $raw;
    }
    if (!preg_match('/^[a-z0-9]([a-z0-9-]*[a-z0-9])?(\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)*$/', $raw)) {
        return '';
    }
    return $raw;
}

/**
 * @return array{lines:array<int,string>,domains:array<int,string>,skipped:int}
 */
function zapret2_list_parse(string $raw): array
{
    $lines = [];
    $domains = [];
    $seen = [];
    $skipped = 0;
    $blank = false;
    foreach (preg_split('/\r\n|\n|\r/', $raw) ?: [] as $line) {
        $trim = trim($line);
        if ($trim === '') {
            $blank = true;
            continue;
        }
        if ($trim[0] === '#') {
            if ($blank && $lines !== []) {
                $lines[] = '';
            }
            $blank = false;
            $lines[] = $trim;
            continue;
        }
        foreach (preg_split('/[\s,;]+/', $trim) ?: [] as $token) {
            if ($token === '' || $token[0] === '#') {
                continue;
            }
            $domain = zapret2_list_token($token);
            if ($domain === '') {
                $skipped++;
                continue;
            }
            if (isset($seen[$domain])) {
                continue;
            }
            $seen[$domain] = true;
            $domains[] = $domain;
            if ($blank && $lines !== []) {
                $lines[] = '';
            }
            $blank = false;
            $lines[] = $domain;
        }
    }
    return ['lines' => $lines, 'domains' => $domains, 'skipped' => $skipped];
}

function zapret2_list_path(string $id): string
{
    $file = zapret2_list_catalog()[$id]['file'] ?? '';
    if ($file === '') {
        return '';
    }
    return ZAPRET2_LIST_DIR . '/' . $file;
}

function zapret2_list_ensure(string $id): void
{
    $path = zapret2_list_path($id);
    if ($path === '' || is_file($path)) {
        return;
    }
    if (!is_dir(ZAPRET2_LIST_DIR)) {
        mkdir(ZAPRET2_LIST_DIR, 0755, true);
    }
    $stock = ZAPRET2_LIST_STOCK . '/' . basename($path);
    if (is_file($stock)) {
        copy($stock, $path);
        chmod($path, 0644);
        return;
    }
    $seed = $id === 'user' ? "# Extra names, one per line.\n" : '';
    file_put_contents($path, $seed);
    chmod($path, 0644);
}

function zapret2_list_read(string $id): string
{
    zapret2_list_ensure($id);
    $path = zapret2_list_path($id);
    if ($path === '' || !is_file($path)) {
        return '';
    }
    return (string) file_get_contents($path);
}

function zapret2_list_domains_in(string $file): array
{
    $path = ZAPRET2_LIST_DIR . '/' . $file;
    if (!zapret2_list_file_ok($file) || !is_file($path)) {
        return [];
    }
    return zapret2_list_parse((string) file_get_contents($path))['domains'];
}

function zapret2_list_count(string $file): int
{
    return count(zapret2_list_domains_in($file));
}

function zapret2_hostfile_count(string $path): int
{
    if (!is_file($path)) {
        return 0;
    }
    return count(zapret2_list_parse((string) file_get_contents($path))['domains']);
}

function zapret2_list_group(array $files): array
{
    $args = [];
    foreach ($files as $file) {
        $args = array_merge($args, zapret2_list_opt('--hostlist', $file));
    }
    return $args;
}

/**
 * @return array{valid:bool,exact:string,parent:string}
 */
function zapret2_list_find(array $domains, string $query): array
{
    $token = zapret2_list_token($query);
    if ($token === '') {
        return ['valid' => false, 'exact' => '', 'parent' => ''];
    }
    $parent = '';
    foreach ($domains as $domain) {
        if ($domain === $token) {
            return ['valid' => true, 'exact' => $domain, 'parent' => ''];
        }
        if ($parent === '' && str_ends_with($token, '.' . $domain)) {
            $parent = $domain;
        }
    }
    return ['valid' => true, 'exact' => '', 'parent' => $parent];
}

function zapret2_list_read_file(string $file): string
{
    if (!zapret2_list_file_ok($file)) {
        return '';
    }
    $path = ZAPRET2_LIST_DIR . '/' . $file;
    if (!is_file($path)) {
        return '';
    }
    return (string) file_get_contents($path);
}

function zapret2_list_store_file(string $file, array $lines): bool
{
    if (!zapret2_list_file_ok($file)) {
        return false;
    }
    if (!is_dir(ZAPRET2_LIST_DIR) && !mkdir(ZAPRET2_LIST_DIR, 0755, true)) {
        return false;
    }
    $path = ZAPRET2_LIST_DIR . '/' . $file;
    $text = implode("\n", $lines);
    if ($text === '' || !str_ends_with($text, "\n")) {
        $text .= "\n";
    }
    $tmp = $path . '.tmp';
    if (file_put_contents($tmp, $text) === false) {
        return false;
    }
    chmod($tmp, 0644);
    return rename($tmp, $path);
}

function zapret2_list_store(string $id, array $lines): bool
{
    $file = zapret2_list_catalog()[$id]['file'] ?? '';
    return $file !== '' && zapret2_list_store_file($file, $lines);
}

/**
 * Older builds kept hand-added exclusions in list-exclude.keep and merged
 * them back into the downloaded file. Move that set into list-exclude-user.txt
 * once, which a download does not replace.
 */
function zapret2_list_import_keep(): void
{
    static $done = false;
    if ($done) {
        return;
    }
    $done = true;
    if (!is_file(ZAPRET2_LIST_KEEP)) {
        return;
    }
    $file = zapret2_list_user_file('exclude');
    if ($file === '') {
        return;
    }
    $keep = zapret2_list_keep_read();
    $current = zapret2_list_parse(zapret2_list_read_file($file));
    $seen = array_fill_keys($current['domains'], true);
    $lines = $current['lines'];
    foreach ($keep as $domain) {
        if (isset($seen[$domain])) {
            continue;
        }
        $seen[$domain] = true;
        $lines[] = $domain;
    }
    if (!zapret2_list_store_file($file, $lines)) {
        $done = false;
        return;
    }
    @unlink(ZAPRET2_LIST_KEEP);
    if ($keep !== []) {
        zapret2_log('lists: moved ' . count($keep) . ' kept names to ' . $file);
    }
}

function zapret2_list_keep_read(): array
{
    if (!is_file(ZAPRET2_LIST_KEEP)) {
        return [];
    }
    return zapret2_list_parse((string) file_get_contents(ZAPRET2_LIST_KEEP))['domains'];
}

function zapret2_running_cmdline(): string
{
    static $cached = null;
    if (is_string($cached)) {
        return $cached;
    }
    $cached = '';
    if (!zapret2_is_running()) {
        return $cached;
    }
    $pid = (int) trim((string) @file_get_contents(ZAPRET2_PID_FILE));
    if ($pid <= 0) {
        return $cached;
    }
    $out = [];
    $code = 0;
    exec('/usr/bin/procstat -c ' . $pid . ' 2>/dev/null', $out, $code);
    if ($code !== 0 || $out === []) {
        $out = [];
        exec('/bin/ps -ww -p ' . $pid . ' -o args=', $out, $code);
    }
    $cached = implode("\n", $out);
    return $cached;
}

/**
 * Restart only when this file must be added to or removed from the command
 * line. A file the profile does not use, and a file dvtws2 already has open,
 * are left for the process to re-read.
 */
function zapret2_list_needs_process_restart(string $file): bool
{
    if ($file === '' || !zapret2_is_running()) {
        return false;
    }
    $needle = ZAPRET2_LIST_DIR . '/' . $file;
    $wanted = str_contains(zapret2_build_command(), $needle);
    $open = str_contains(zapret2_running_cmdline(), $needle);
    return $wanted !== $open;
}

/**
 * dvtws2 re-reads a hostlist it already has open. $restart is only for a
 * command-line change: the file crossed empty, or the list profile changed.
 *
 * @return array{ok:bool,restarted:bool,hot:bool}
 */
function zapret2_list_reload(bool $restart): array
{
    if (!zapret2_is_running()) {
        return ['ok' => true, 'restarted' => false, 'hot' => false];
    }
    if (!$restart) {
        return ['ok' => true, 'restarted' => false, 'hot' => true];
    }
    return ['ok' => zapret2_restart(), 'restarted' => true, 'hot' => false];
}

function zapret2_list_reload_note(array $reload): string
{
    if (!empty($reload['hot'])) {
        return gettext('Zapret2 loads this list itself.');
    }
    if (!$reload['restarted']) {
        return gettext('Zapret2 is stopped, so this applies on the next start.');
    }
    if (!$reload['ok']) {
        return gettext('The list was saved, but Zapret2 did not restart.');
    }
    return gettext('Zapret2 restarted and is using the new list.');
}

function zapret2_list_fail(string $message): array
{
    return ['ok' => false, 'message' => $message];
}

function zapret2_list_done(string $message, array $reload): array
{
    $text = $message . ' ' . zapret2_list_reload_note($reload);
    $steer = zapret2_steer_refresh_if_enabled();
    if (is_array($steer) && ($steer['message'] ?? '') !== '') {
        $text .= ' ' . $steer['message'];
    }
    return [
        'ok'      => $reload['ok'],
        'message' => $text,
    ];
}

function zapret2_list_save_text(string $id, string $raw): array
{
    zapret2_list_import_keep();
    if (!isset(zapret2_list_catalog()[$id])) {
        return zapret2_list_fail(gettext('Unknown list.'));
    }
    $parsed = zapret2_list_parse($raw);
    if (count($parsed['domains']) > ZAPRET2_LIST_MAX) {
        return zapret2_list_fail(gettext('A list can hold at most 5000 names.'));
    }
    if (!zapret2_list_store($id, $parsed['lines'])) {
        return zapret2_list_fail(gettext('Could not write the list.'));
    }
    $file = (string) zapret2_list_catalog()[$id]['file'];
    zapret2_log('lists: saved ' . $id . ' (' . count($parsed['domains']) . ' names)');
    $skip = $parsed['skipped'] > 0
        ? ' ' . sprintf(gettext('%d lines were not names and were dropped.'), $parsed['skipped'])
        : '';
    return zapret2_list_done(
        sprintf(gettext('Saved %d names.'), count($parsed['domains'])) . $skip,
        zapret2_list_reload(zapret2_list_attach_restart($id, $file))
    );
}

function zapret2_list_save_user(string $id, string $raw): array
{
    zapret2_list_import_keep();
    $file = zapret2_list_user_file($id);
    if ($file === '' || !isset(zapret2_list_catalog()[$id])) {
        return zapret2_list_fail(gettext('This list has no separate names of yours.'));
    }
    $parsed = zapret2_list_parse($raw);
    if (count($parsed['domains']) > ZAPRET2_LIST_MAX) {
        return zapret2_list_fail(gettext('A list can hold at most 5000 names.'));
    }
    if (!zapret2_list_store_file($file, $parsed['lines'])) {
        return zapret2_list_fail(gettext('Could not write the list.'));
    }
    zapret2_log('lists: saved ' . $id . '-user (' . count($parsed['domains']) . ' names)');
    $skip = $parsed['skipped'] > 0
        ? ' ' . sprintf(gettext('%d lines were not names and were dropped.'), $parsed['skipped'])
        : '';
    return zapret2_list_done(
        sprintf(gettext('Saved %d of your names.'), count($parsed['domains'])) . $skip,
        zapret2_list_reload(zapret2_list_needs_process_restart($file))
    );
}

/**
 * The main file and the -user file. Restart when either one enters or leaves
 * the command line.
 */
function zapret2_list_attach_restart(string $id, string $file): bool
{
    return zapret2_list_needs_process_restart($file)
        || zapret2_list_needs_process_restart(zapret2_list_user_file($id));
}

function zapret2_list_add(string $id, string $raw): array
{
    zapret2_list_import_keep();
    if (!isset(zapret2_list_catalog()[$id])) {
        return zapret2_list_fail(gettext('Unknown list.'));
    }
    $incoming = zapret2_list_parse($raw);
    if ($incoming['domains'] === []) {
        return zapret2_list_fail(gettext('None of those lines are names.'));
    }
    $userFile = zapret2_list_user_file($id);
    $file = $userFile !== '' ? $userFile : (string) zapret2_list_catalog()[$id]['file'];
    $body = $userFile !== '' ? zapret2_list_read_file($userFile) : zapret2_list_read($id);
    $current = zapret2_list_parse($body);
    $seen = array_fill_keys($current['domains'], true);
    $added = [];
    foreach ($incoming['domains'] as $domain) {
        if (isset($seen[$domain])) {
            continue;
        }
        $seen[$domain] = true;
        $added[] = $domain;
    }
    if (count($current['domains']) + count($added) > ZAPRET2_LIST_MAX) {
        return zapret2_list_fail(gettext('A list can hold at most 5000 names.'));
    }
    if ($added === []) {
        return [
            'ok'      => true,
            'message' => $userFile !== ''
                ? gettext('Those names are already in your names.')
                : gettext('Those names are already in the list.'),
        ];
    }
    $lines = $current['lines'];
    foreach ($added as $domain) {
        $lines[] = $domain;
    }
    $stored = $userFile !== '' ? zapret2_list_store_file($userFile, $lines) : zapret2_list_store($id, $lines);
    if (!$stored) {
        return zapret2_list_fail(gettext('Could not write the list.'));
    }
    zapret2_log('lists: added ' . count($added) . ' to ' . ($userFile !== '' ? $id . '-user' : $id));
    $message = $userFile !== ''
        ? sprintf(gettext('Added %d names. They stay when this list is replaced.'), count($added))
        : sprintf(gettext('Added %d names.'), count($added));
    return zapret2_list_done(
        $message,
        zapret2_list_reload(zapret2_list_needs_process_restart($file))
    );
}

function zapret2_list_remove(string $id, string $raw): array
{
    zapret2_list_import_keep();
    $token = zapret2_list_token($raw);
    if ($token === '' || !isset(zapret2_list_catalog()[$id])) {
        return zapret2_list_fail(gettext('That is not a name from the list.'));
    }
    $userFile = zapret2_list_user_file($id);
    $user = $userFile === ''
        ? ['lines' => [], 'domains' => []]
        : zapret2_list_parse(zapret2_list_read_file($userFile));
    $main = zapret2_list_parse(zapret2_list_read($id));
    $inUser = $userFile !== '' && in_array($token, $user['domains'], true);
    $inMain = in_array($token, $main['domains'], true);
    if (!$inUser && !$inMain) {
        return zapret2_list_fail(gettext('That name is not in the list.'));
    }
    $restart = false;
    if ($inUser) {
        $lines = [];
        foreach ($user['lines'] as $line) {
            if ($line !== $token) {
                $lines[] = $line;
            }
        }
        if (!zapret2_list_store_file($userFile, $lines)) {
            return zapret2_list_fail(gettext('Could not write the list.'));
        }
        $restart = zapret2_list_needs_process_restart($userFile);
    }
    if ($inMain) {
        $lines = [];
        foreach ($main['lines'] as $line) {
            if ($line !== $token) {
                $lines[] = $line;
            }
        }
        if (!zapret2_list_store($id, $lines)) {
            return zapret2_list_fail(gettext('Could not write the list.'));
        }
        $mainFile = (string) zapret2_list_catalog()[$id]['file'];
        $restart = $restart || zapret2_list_needs_process_restart($mainFile);
    }
    zapret2_log('lists: removed ' . $token . ' from ' . $id . ($inUser ? '-user' : ''));
    return zapret2_list_done(
        sprintf(gettext('Removed %s.'), $token),
        zapret2_list_reload($restart)
    );
}

function zapret2_list_clear(string $id): array
{
    zapret2_list_import_keep();
    if (!isset(zapret2_list_catalog()[$id])) {
        return zapret2_list_fail(gettext('Unknown list.'));
    }
    $file = (string) zapret2_list_catalog()[$id]['file'];
    if (!zapret2_list_store($id, [])) {
        return zapret2_list_fail(gettext('Could not write the list.'));
    }
    zapret2_log('lists: cleared ' . $id);
    return zapret2_list_done(
        gettext('List cleared.'),
        zapret2_list_reload(zapret2_list_attach_restart($id, $file))
    );
}

function zapret2_list_restore(string $id): array
{
    $file = zapret2_list_catalog()[$id]['file'] ?? '';
    if ($file === '') {
        return zapret2_list_fail(gettext('Unknown list.'));
    }
    zapret2_list_import_keep();
    $stock = ZAPRET2_LIST_STOCK . '/' . $file;
    if (!is_file($stock)) {
        return zapret2_list_fail(gettext('The bundled copy of this list is not installed.'));
    }
    $parsed = zapret2_list_parse((string) file_get_contents($stock));
    if (!zapret2_list_store($id, $parsed['lines'])) {
        return zapret2_list_fail(gettext('Could not write the list.'));
    }
    zapret2_log('lists: restored ' . $id);
    return zapret2_list_done(
        gettext('Restored the bundled list.'),
        zapret2_list_reload(zapret2_list_attach_restart($id, $file))
    );
}

function zapret2_list_url(string $raw): string
{
    $raw = trim($raw);
    if ($raw === '' || preg_match('/\s/', $raw)) {
        return '';
    }
    if (!preg_match('/^https:\/\/[A-Za-z0-9._~:\/?#\[\]@!$&\'()*+,;=%-]{1,500}$/', $raw)) {
        return '';
    }
    return $raw;
}

function zapret2_list_update_settings(?array $cfg = null): array
{
    if ($cfg === null) {
        $cfg = zapret2_get_config();
    }
    $every = (int) ($cfg['lists_exclude_every'] ?? 0);
    if (!in_array($every, [0, 24, 168], true)) {
        $every = 0;
    }
    $url = zapret2_list_url((string) ($cfg['lists_exclude_url'] ?? ''));
    if ($url === '') {
        $url = ZAPRET2_LIST_EXCLUDE_URL;
    }
    return [
        'every' => $every,
        'url'   => $url,
        'lock'  => ($cfg['lists_exclude_lock'] ?? '') === 'on',
    ];
}

function zapret2_list_save_schedule(string $urlRaw, int $every, bool $lock): array
{
    if (!in_array($every, [0, 24, 168], true)) {
        $every = 0;
    }
    $typed = trim($urlRaw);
    $url = zapret2_list_url($typed);
    if ($typed !== '' && $url === '') {
        return zapret2_list_fail(gettext('The update address must be an https URL.'));
    }
    $cfg = zapret2_get_config();
    $cfg['lists_exclude_every'] = (string) $every;
    $cfg['lists_exclude_lock'] = $lock ? 'on' : '';
    $cfg['lists_exclude_url'] = ($url === '' || $url === ZAPRET2_LIST_EXCLUDE_URL) ? '' : $url;
    zapret2_save_config($cfg);
    return ['ok' => true, 'message' => gettext('Update settings saved.')];
}

function zapret2_list_fetch(string $url): array
{
    $tmp = tempnam(sys_get_temp_dir(), 'z2list');
    if ($tmp === false) {
        return ['ok' => false, 'body' => '', 'message' => gettext('Could not create a temporary file.')];
    }
    $curl = is_executable('/usr/local/bin/curl') ? '/usr/local/bin/curl' : 'curl';
    $cmd = escapeshellarg($curl)
        . ' --proto =https --proto-redir =https -fsSL --max-time 30 --max-filesize 1048576 -o '
        . escapeshellarg($tmp) . ' ' . escapeshellarg($url);
    $out = [];
    $code = 0;
    exec($cmd . ' 2>&1', $out, $code);
    $body = is_file($tmp) ? (string) file_get_contents($tmp) : '';
    @unlink($tmp);
    if ($code !== 0 || $body === '') {
        $detail = trim(implode(' ', $out));
        $detail = preg_replace('/[^\x20-\x7E]/', '', $detail) ?? '';
        if (strlen($detail) > 300) {
            $detail = substr($detail, 0, 300);
        }
        return [
            'ok'      => false,
            'body'    => '',
            'message' => gettext('Download failed.') . ($detail !== '' ? ' ' . $detail : ''),
        ];
    }
    return ['ok' => true, 'body' => $body, 'message' => ''];
}

function zapret2_list_refresh_exclude(bool $force): array
{
    $settings = zapret2_list_update_settings();
    if ($settings['lock']) {
        return [
            'ok'      => false,
            'skipped' => true,
            'message' => gettext('The exclusion list is locked, so it was not replaced.'),
        ];
    }
    if (!$force) {
        if ($settings['every'] === 0) {
            return ['ok' => true, 'skipped' => true, 'message' => 'Exclusion update is off.'];
        }
        $age = is_file(ZAPRET2_LIST_STAMP) ? time() - (int) filemtime(ZAPRET2_LIST_STAMP) : PHP_INT_MAX;
        if ($age < $settings['every'] * 3600) {
            return ['ok' => true, 'skipped' => true, 'message' => 'Exclusion update is not due yet.'];
        }
    }
    $fetched = zapret2_list_fetch($settings['url']);
    if (!$fetched['ok']) {
        zapret2_log('lists: exclude update failed: ' . $fetched['message']);
        return ['ok' => false, 'skipped' => false, 'message' => $fetched['message']];
    }
    zapret2_list_import_keep();
    $parsed = zapret2_list_parse($fetched['body']);
    if (count($parsed['domains']) < 30) {
        zapret2_log('lists: exclude update rejected, ' . count($parsed['domains']) . ' names');
        return [
            'ok'      => false,
            'skipped' => false,
            'message' => gettext('The downloaded list has fewer than 30 names, so the current list was kept.'),
        ];
    }
    if (count($parsed['domains']) > ZAPRET2_LIST_MAX) {
        return [
            'ok'      => false,
            'skipped' => false,
            'message' => gettext('A list can hold at most 5000 names.'),
        ];
    }
    if (!zapret2_list_store('exclude', $parsed['lines'])) {
        return ['ok' => false, 'skipped' => false, 'message' => gettext('Could not write the list.')];
    }
    $dir = dirname(ZAPRET2_LIST_STAMP);
    if (!is_dir($dir)) {
        mkdir($dir, 0755, true);
    }
    touch(ZAPRET2_LIST_STAMP);
    zapret2_log('lists: exclude updated, ' . count($parsed['domains']) . ' downloaded');
    $done = zapret2_list_done(
        sprintf(gettext('Exclusion list replaced: %d downloaded names. Your names were left as they are.'), count($parsed['domains'])),
        zapret2_list_reload(zapret2_list_attach_restart('exclude', 'list-exclude.txt'))
    );
    $done['skipped'] = false;
    return $done;
}

// ---------------------------------------------------------------------------
// Steer: selected names via an existing gateway, plus an optional WARP tunnel
// ---------------------------------------------------------------------------

function zapret2_steer_fail(string $message): array
{
    zapret2_steer_log('error: ' . $message);
    return ['ok' => false, 'message' => $message];
}

function zapret2_steer_ok(string $message): array
{
    return ['ok' => true, 'message' => $message];
}

function zapret2_load_pf(): void
{
    foreach ([
        '/etc/inc/globals.inc',
        '/etc/inc/config.inc',
        '/etc/inc/functions.inc',
        '/etc/inc/util.inc',
        '/etc/inc/gwlb.inc',
        '/etc/inc/interfaces.inc',
        '/etc/inc/filter.inc',
    ] as $file) {
        if (is_file($file)) {
            require_once $file;
        }
    }
}

function zapret2_filter_configure(): void
{
    zapret2_load_pf();
    if (function_exists('filter_configure')) {
        filter_configure();
    }
}

function zapret2_exec(string $cmd): array
{
    $out = [];
    $code = 0;
    exec($cmd . ' 2>&1', $out, $code);
    return ['code' => $code, 'out' => implode("\n", $out)];
}

function zapret2_redact(string $text): string
{
    $text = preg_replace('/PrivateKey\s*=\s*\S+/i', 'PrivateKey = [redacted]', $text) ?? $text;
    $text = preg_replace('/[A-Za-z0-9+\/]{42,44}={0,2}/', '[redacted]', $text) ?? $text;
    if (strlen($text) > 500) {
        $text = substr($text, 0, 500);
    }
    return trim($text);
}

function zapret2_is_list(array $node): bool
{
    if ($node === []) {
        return true;
    }
    return array_keys($node) === range(0, count($node) - 1);
}

function zapret2_as_list($node): array
{
    if (!is_array($node) || $node === []) {
        return [];
    }
    if (zapret2_is_list($node)) {
        return $node;
    }
    return [$node];
}

/**
 * @return array<int, string>
 */
function zapret2_steer_selected(?array $cfg = null): array
{
    $cfg = $cfg ?? zapret2_get_config();
    $picked = [];
    foreach (explode(',', (string) ($cfg['steer_lists'] ?? '')) as $id) {
        $id = trim($id);
        if (in_array($id, ZAPRET2_STEER_LISTS, true)) {
            $picked[] = $id;
        }
    }
    return $picked;
}

/**
 * Gateways and gateway groups the floating rule is allowed to name.
 *
 * @return array<string, array{label:string, interface:string, address:string, group:bool}>
 */
function zapret2_steer_gateway_choices(): array
{
    zapret2_load_pf();
    $choices = [];
    if (function_exists('return_gateways_array')) {
        $gateways = return_gateways_array(false, false);
        if (is_array($gateways)) {
            foreach ($gateways as $name => $gw) {
                if (!is_array($gw)) {
                    continue;
                }
                $key = (string) ($gw['name'] ?? $name);
                if ($key === '' || str_starts_with($key, 'Null')) {
                    continue;
                }
                if (($gw['ipprotocol'] ?? 'inet') !== 'inet') {
                    continue;
                }
                $descr = trim((string) ($gw['descr'] ?? ''));
                $choices[$key] = [
                    'label'     => $descr !== '' ? $descr . ' (' . $key . ')' : $key,
                    'interface' => (string) ($gw['interface'] ?? ''),
                    'address'   => (string) ($gw['gateway'] ?? ''),
                    'group'     => false,
                ];
            }
        }
    }
    if (function_exists('return_gateway_groups_array')) {
        $groups = return_gateway_groups_array();
        if (is_array($groups)) {
            foreach ($groups as $name => $group) {
                if (!is_array($group) || !is_string($name) || $name === '') {
                    continue;
                }
                $descr = trim((string) ($group['descr'] ?? ''));
                $choices[$name] = [
                    'label'     => ($descr !== '' ? $descr : $name) . ' (' . gettext('group') . ')',
                    'interface' => '',
                    'address'   => '',
                    'group'     => true,
                ];
            }
        }
    }
    return $choices;
}

/**
 * @return array<int, string>
 */
function zapret2_steer_bound_interfaces(string $gateway): array
{
    $choices = zapret2_steer_gateway_choices();
    $bound = [];
    if (isset($choices[$gateway]) && $choices[$gateway]['interface'] !== '') {
        $bound[] = $choices[$gateway]['interface'];
    }
    if (empty($choices[$gateway]['group']) || !function_exists('return_gateway_groups_array')) {
        return array_values(array_unique($bound));
    }
    $groups = return_gateway_groups_array();
    if (!isset($groups[$gateway]) || !is_array($groups[$gateway])) {
        return array_values(array_unique($bound));
    }
    foreach ($groups[$gateway] as $member) {
        if (!is_array($member)) {
            continue;
        }
        $memberName = (string) ($member['gw'] ?? $member['gateway'] ?? '');
        if ($memberName !== '' && isset($choices[$memberName]['interface']) && $choices[$memberName]['interface'] !== '') {
            $bound[] = $choices[$memberName]['interface'];
        }
    }
    return array_values(array_unique($bound));
}

/**
 * @param array<int, string> $exclude
 * @return array<int, string>
 */
function zapret2_steer_ingress(array $exclude): array
{
    global $config;
    $ingress = [];
    foreach ($config['interfaces'] ?? [] as $name => $if) {
        if (!is_string($name) || !is_array($if)) {
            continue;
        }
        if ($name === 'wan' || in_array($name, $exclude, true)) {
            continue;
        }
        if (!isset($if['enable']) || empty($if['if'])) {
            continue;
        }
        $ingress[] = $name;
    }
    return $ingress;
}

/**
 * @return array<string, true>
 */
function zapret2_steer_skip_addresses(string $gateway): array
{
    $skip = [];
    $choices = zapret2_steer_gateway_choices();
    $names = [$gateway];
    if (!empty($choices[$gateway]['group']) && function_exists('return_gateway_groups_array')) {
        $groups = return_gateway_groups_array();
        foreach ($groups[$gateway] ?? [] as $member) {
            if (is_array($member)) {
                $memberName = (string) ($member['gw'] ?? $member['gateway'] ?? '');
                if ($memberName !== '') {
                    $names[] = $memberName;
                }
            }
        }
    }
    foreach ($names as $name) {
        $address = $choices[$name]['address'] ?? '';
        if (filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_IPV4)) {
            $skip[$address] = true;
        }
    }
    if ($gateway === ZAPRET2_WARP_GW) {
        $profile = @file_get_contents(ZAPRET2_WARP_DIR . '/wgcf-profile.conf');
        if (is_string($profile) && preg_match('/^Endpoint\s*=\s*(\S+)/m', $profile, $match)) {
            $host = preg_replace('/:\d+$/', '', $match[1]) ?? $match[1];
            $host = trim($host, '[]');
            if (filter_var($host, FILTER_VALIDATE_IP, FILTER_FLAG_IPV4)) {
                $skip[$host] = true;
            } else {
                $records = @dns_get_record($host, DNS_A);
                if (is_array($records)) {
                    foreach ($records as $record) {
                        $ip = (string) ($record['ip'] ?? '');
                        if (filter_var($ip, FILTER_VALIDATE_IP, FILTER_FLAG_IPV4)) {
                            $skip[$ip] = true;
                        }
                    }
                }
            }
        }
    }
    return $skip;
}

function zapret2_steer_ip_ok(string $ip, array $skip): bool
{
    if (!filter_var($ip, FILTER_VALIDATE_IP, FILTER_FLAG_IPV4 | FILTER_FLAG_NO_PRIV_RANGE | FILTER_FLAG_NO_RES_RANGE)) {
        return false;
    }
    return !isset($skip[$ip]);
}

function zapret2_steer_table_path(): string
{
    zapret2_load_pf();
    if (function_exists('alias_get_path')) {
        $path = alias_get_path(ZAPRET2_STEER_ALIAS, '.txt');
        if (is_string($path) && $path !== '') {
            return $path;
        }
    }
    return ZAPRET2_STEER_TABLE;
}

function zapret2_steer_write_status(array $status): void
{
    $dir = dirname(ZAPRET2_STEER_STATUS);
    if (!is_dir($dir)) {
        mkdir($dir, 0755, true);
    }
    file_put_contents(ZAPRET2_STEER_STATUS, json_encode($status));
    chmod(ZAPRET2_STEER_STATUS, 0644);
}

function zapret2_steer_read_status(): array
{
    if (!is_file(ZAPRET2_STEER_STATUS)) {
        return [];
    }
    $decoded = json_decode((string) file_get_contents(ZAPRET2_STEER_STATUS), true);
    return is_array($decoded) ? $decoded : [];
}

function zapret2_steer_refresh(): array
{
    $cfg = zapret2_get_config();
    if (($cfg['steer_enabled'] ?? '') !== 'on') {
        return zapret2_steer_ok(gettext('Steer is off, so the address table was left unchanged.'));
    }
    $selected = zapret2_steer_selected($cfg);
    $names = [];
    foreach ($selected as $id) {
        $chunks = [zapret2_list_read($id)];
        $userFile = zapret2_list_user_file($id);
        if ($userFile !== '') {
            $chunks[] = zapret2_list_read_file($userFile);
        }
        foreach ($chunks as $chunk) {
            foreach (zapret2_list_parse($chunk)['domains'] as $domain) {
                $names[$domain] = true;
            }
        }
    }
    $domainList = array_keys($names);
    $truncatedDomains = count($domainList) > ZAPRET2_STEER_DOMAINS;
    if ($truncatedDomains) {
        $domainList = array_slice($domainList, 0, ZAPRET2_STEER_DOMAINS);
    }
    $skip = zapret2_steer_skip_addresses((string) ($cfg['steer_gateway'] ?? ''));
    $addresses = [];
    $truncatedAddresses = false;
    $missCount = 0;
    $missSample = [];
    foreach ($domainList as $name) {
        if (count($addresses) >= ZAPRET2_STEER_ADDRS) {
            $truncatedAddresses = true;
            break;
        }
        if (filter_var($name, FILTER_VALIDATE_IP, FILTER_FLAG_IPV4)) {
            if (zapret2_steer_ip_ok($name, $skip)) {
                $addresses[$name] = true;
            }
            continue;
        }
        $records = @dns_get_record($name, DNS_A);
        if (!is_array($records) || $records === []) {
            $missCount++;
            if (count($missSample) < 8) {
                $missSample[] = $name;
            }
            continue;
        }
        foreach ($records as $record) {
            $ip = (string) ($record['ip'] ?? '');
            if (!zapret2_steer_ip_ok($ip, $skip)) {
                continue;
            }
            $addresses[$ip] = true;
            if (count($addresses) >= ZAPRET2_STEER_ADDRS) {
                $truncatedAddresses = true;
                break;
            }
        }
    }
    $ips = array_keys($addresses);
    sort($ips, SORT_STRING);
    $path = zapret2_steer_table_path();
    $dir = dirname($path);
    if (!is_dir($dir) && !mkdir($dir, 0755, true) && !is_dir($dir)) {
        return zapret2_steer_fail(gettext('Could not create the alias table directory.'));
    }
    // pfSense emits a urltable only when its URL is valid and the file is non-empty.
    // 192.0.2.1 is documentation space, used so an empty result still loads.
    $stored = $ips === [] ? [ZAPRET2_STEER_PLACEHOLDER] : $ips;
    file_put_contents($path, implode("\n", $stored) . "\n");
    chmod($path, 0644);
    $replace = zapret2_exec('/sbin/pfctl -t ' . escapeshellarg(ZAPRET2_STEER_ALIAS) . ' -T replace -f ' . escapeshellarg($path));
    $message = sprintf(
        gettext('Steer resolved %1$d names to %2$d addresses.'),
        count($domainList),
        count($ips)
    );
    if ($truncatedDomains || $truncatedAddresses) {
        $message .= ' ' . gettext('The list was cut at the limit.');
    }
    if ($replace['code'] !== 0) {
        $message .= ' ' . gettext('The live table updates on the next firewall reload.');
    }
    zapret2_steer_write_status([
        'time'                 => time(),
        'domains'              => count($domainList),
        'addresses'            => count($ips),
        'truncated_domains'    => $truncatedDomains,
        'truncated_addresses'  => $truncatedAddresses,
        'ok'                   => true,
        'message'              => $message,
    ]);
    $logged = 'refresh names=' . count($domainList) . ' addresses=' . count($ips) . ' pfctl=' . $replace['code'];
    if ($truncatedDomains || $truncatedAddresses) {
        $logged .= ' truncated';
    }
    if ($missCount > 0) {
        $logged .= ' unresolved=' . $missCount;
        if ($missSample !== []) {
            $logged .= ' ' . implode(',', $missSample);
        }
    }
    zapret2_steer_log($logged);
    return zapret2_steer_ok($message);
}

function zapret2_steer_refresh_if_enabled(): ?array
{
    $cfg = zapret2_get_config();
    if (($cfg['steer_enabled'] ?? '') !== 'on') {
        return null;
    }
    return zapret2_steer_refresh();
}

function zapret2_steer_cron(bool $active): void
{
    zapret2_load_pf();
    if (function_exists('install_cron_job')) {
        install_cron_job(ZAPRET2_STEER_CRON, $active, '*/5', '*', '*', '*', '*', 'root');
    }
}

function zapret2_steer_find_alias(): int
{
    global $config;
    foreach (zapret2_as_list($config['aliases']['alias'] ?? null) as $index => $alias) {
        if (is_array($alias) && ($alias['name'] ?? '') === ZAPRET2_STEER_ALIAS) {
            return $index;
        }
    }
    return -1;
}

function zapret2_steer_find_rule(): int
{
    global $config;
    foreach (zapret2_as_list($config['filter']['rule'] ?? null) as $index => $rule) {
        if (!is_array($rule)) {
            continue;
        }
        if (($rule['descr'] ?? '') === ZAPRET2_STEER_RULE && ($rule['floating'] ?? '') === 'yes') {
            return $index;
        }
    }
    return -1;
}

function zapret2_steer_upsert_alias(): void
{
    global $config;
    $alias = [
        'name'        => ZAPRET2_STEER_ALIAS,
        'type'        => 'urltable',
        'url'         => 'https://127.0.0.1/zapret2-steer',
        'updatefreq'  => '',
        'address'     => '',
        'descr'       => ZAPRET2_STEER_RULE,
        'detail'      => '',
    ];
    $items = zapret2_as_list($config['aliases']['alias'] ?? null);
    $index = zapret2_steer_find_alias();
    if ($index >= 0) {
        $items[$index] = array_merge($items[$index], $alias);
    } else {
        $items[] = $alias;
    }
    if (!isset($config['aliases']) || !is_array($config['aliases'])) {
        $config['aliases'] = [];
    }
    $config['aliases']['alias'] = array_values($items);
}

function zapret2_steer_upsert_rule(string $gateway, array $ingress): void
{
    global $config;
    $items = zapret2_as_list($config['filter']['rule'] ?? null);
    $index = zapret2_steer_find_rule();
    $now = time();
    $existing = ($index >= 0 && is_array($items[$index])) ? $items[$index] : [];
    $rule = [
        'id'           => '',
        'tracker'      => (string) ($existing['tracker'] ?? $now),
        'type'         => 'pass',
        'interface'    => implode(',', $ingress),
        'floating'     => 'yes',
        'quick'        => 'yes',
        'direction'    => 'in',
        'ipprotocol'   => 'inet',
        'protocol'     => 'any',
        'statetype'    => 'keep state',
        'source'       => ['any' => ''],
        'destination'  => ['address' => ZAPRET2_STEER_ALIAS],
        'gateway'      => $gateway,
        'descr'        => ZAPRET2_STEER_RULE,
        'created'      => $existing['created'] ?? ['time' => $now, 'username' => 'zapret2'],
        'updated'      => ['time' => $now, 'username' => 'zapret2'],
    ];
    if ($index >= 0) {
        $items[$index] = $rule;
    } else {
        $items[] = $rule;
    }
    if (!isset($config['filter']) || !is_array($config['filter'])) {
        $config['filter'] = [];
    }
    $config['filter']['rule'] = array_values($items);
}

function zapret2_steer_remove_objects(): void
{
    global $config;
    $aliases = [];
    foreach (zapret2_as_list($config['aliases']['alias'] ?? null) as $alias) {
        if (is_array($alias) && ($alias['name'] ?? '') === ZAPRET2_STEER_ALIAS) {
            continue;
        }
        $aliases[] = $alias;
    }
    if (isset($config['aliases']) && is_array($config['aliases'])) {
        $config['aliases']['alias'] = array_values($aliases);
    }
    $rules = [];
    foreach (zapret2_as_list($config['filter']['rule'] ?? null) as $rule) {
        if (is_array($rule) && ($rule['descr'] ?? '') === ZAPRET2_STEER_RULE && ($rule['floating'] ?? '') === 'yes') {
            continue;
        }
        $rules[] = $rule;
    }
    if (isset($config['filter']) && is_array($config['filter'])) {
        $config['filter']['rule'] = array_values($rules);
    }
}

function zapret2_steer_apply(array $cfg): array
{
    zapret2_load_pf();
    $gateway = trim((string) ($cfg['steer_gateway'] ?? ''));
    $choices = zapret2_steer_gateway_choices();
    if ($gateway === '' || !isset($choices[$gateway])) {
        return zapret2_steer_fail(gettext('Choose a gateway that already exists on this firewall.'));
    }
    if (zapret2_steer_selected($cfg) === []) {
        return zapret2_steer_fail(gettext('Choose at least one list.'));
    }
    $ingress = zapret2_steer_ingress(zapret2_steer_bound_interfaces($gateway));
    if ($ingress === []) {
        return zapret2_steer_fail(gettext('No LAN or OPT interface is left to match. The WAN and the gateway interface are skipped.'));
    }
    $previous = zapret2_get_config();
    $cfg['steer_enabled'] = 'on';
    $cfg['steer_gateway'] = $gateway;
    $cfg['steer_lists'] = implode(',', zapret2_steer_selected($cfg));
    $ruleIndex = zapret2_steer_find_rule();
    $previousInterfaces = '';
    if ($ruleIndex >= 0) {
        global $config;
        $currentRules = zapret2_as_list($config['filter']['rule'] ?? null);
        $previousInterfaces = (string) ($currentRules[$ruleIndex]['interface'] ?? '');
    }
    zapret2_steer_upsert_alias();
    zapret2_steer_upsert_rule($gateway, $ingress);
    zapret2_save_config($cfg);
    $gatewayChanged = ($previous['steer_enabled'] ?? '') !== 'on'
        || ($previous['steer_gateway'] ?? '') !== $gateway
        || $previousInterfaces !== implode(',', $ingress);
    zapret2_steer_cron(true);
    $refreshed = zapret2_steer_refresh();
    if ($gatewayChanged) {
        zapret2_filter_configure();
    }
    zapret2_steer_log(
        'on gateway=' . $gateway
        . ' lists=' . $cfg['steer_lists']
        . ' if=' . implode(',', $ingress)
        . ($gatewayChanged ? ' filter-reload' : '')
    );
    $message = gettext('Steer is sending the selected lists through the gateway. New connections take the new path; open ones keep theirs until they close.');
    if (($refreshed['message'] ?? '') !== '') {
        $message .= ' ' . $refreshed['message'];
    }
    return zapret2_steer_ok($message);
}

function zapret2_steer_disable(array $cfg): array
{
    zapret2_load_pf();
    $cfg['steer_enabled'] = '';
    zapret2_steer_remove_objects();
    zapret2_save_config($cfg);
    zapret2_steer_cron(false);
    $path = zapret2_steer_table_path();
    if (is_file($path)) {
        file_put_contents($path, '');
    }
    zapret2_exec('/sbin/pfctl -t ' . escapeshellarg(ZAPRET2_STEER_ALIAS) . ' -T flush 2>/dev/null; true');
    zapret2_filter_configure();
    zapret2_steer_log('off');
    return zapret2_steer_ok(gettext('Steer is off. The floating rule and the address alias were removed.'));
}

function zapret2_steer_gateway_status(string $name): string
{
    zapret2_load_pf();
    if ($name === '' || !function_exists('return_gateways_status')) {
        return '';
    }
    $status = return_gateways_status(true);
    if (!is_array($status) || !isset($status[$name])) {
        return '';
    }
    $row = $status[$name];
    if (is_array($row)) {
        return (string) ($row['status'] ?? '');
    }
    return is_string($row) ? $row : '';
}

function zapret2_wg_get(string $kind): array
{
    global $config;
    return zapret2_as_list($config['installedpackages']['wireguard'][$kind]['item'] ?? null);
}

function zapret2_wg_set(string $kind, array $items): void
{
    global $config;
    if (!isset($config['installedpackages']['wireguard']) || !is_array($config['installedpackages']['wireguard'])) {
        $config['installedpackages']['wireguard'] = [];
    }
    $config['installedpackages']['wireguard'][$kind]['item'] = array_values($items);
}

function zapret2_warp_find_tunnel(): array
{
    foreach (zapret2_wg_get('tunnels') as $index => $tunnel) {
        if (is_array($tunnel) && ($tunnel['descr'] ?? '') === ZAPRET2_WARP_DESCR) {
            return [$index, $tunnel];
        }
    }
    return [-1, []];
}

function zapret2_warp_dir(): string
{
    if (!is_dir(ZAPRET2_WARP_DIR)) {
        mkdir(ZAPRET2_WARP_DIR, 0700, true);
    }
    chmod(ZAPRET2_WARP_DIR, 0700);
    return ZAPRET2_WARP_DIR;
}

function zapret2_wgcf_ensure(): array
{
    if (is_file(ZAPRET2_WGCF_BIN) && hash_file('sha256', ZAPRET2_WGCF_BIN) === ZAPRET2_WGCF_SHA) {
        return zapret2_steer_ok(ZAPRET2_WGCF_BIN);
    }
    $tmp = ZAPRET2_WARP_DIR . '/wgcf.download';
    zapret2_warp_dir();
    $fetch = zapret2_exec('/usr/local/bin/curl -fsSL --max-time 180 ' . escapeshellarg(ZAPRET2_WGCF_URL) . ' -o ' . escapeshellarg($tmp));
    if ($fetch['code'] !== 0 || !is_file($tmp)) {
        @unlink($tmp);
        return zapret2_steer_fail(gettext('Could not download wgcf.') . ' ' . zapret2_redact($fetch['out']));
    }
    $hash = hash_file('sha256', $tmp);
    if ($hash !== ZAPRET2_WGCF_SHA) {
        @unlink($tmp);
        return zapret2_steer_fail(gettext('The downloaded wgcf file did not match the expected checksum.'));
    }
    if (!rename($tmp, ZAPRET2_WGCF_BIN)) {
        @unlink($tmp);
        return zapret2_steer_fail(gettext('Could not install wgcf.'));
    }
    chmod(ZAPRET2_WGCF_BIN, 0555);
    file_put_contents(ZAPRET2_WARP_DIR . '/installed-wgcf', "wgcf 2.3.1\n");
    chmod(ZAPRET2_WARP_DIR . '/installed-wgcf', 0600);
    return zapret2_steer_ok(ZAPRET2_WGCF_BIN);
}

/**
 * @return array{ok:bool, message?:string, private?:string, address?:string, peer?:string, host?:string, port?:string}
 */
function zapret2_warp_parse_profile(string $text): array
{
    $private = '';
    $address = '';
    $peer = '';
    $host = 'engage.cloudflareclient.com';
    $port = '2408';
    foreach (preg_split('/\r\n|\n|\r/', $text) as $line) {
        if (!str_contains($line, '=')) {
            continue;
        }
        [$key, $value] = array_map('trim', explode('=', $line, 2));
        if ($key === 'PrivateKey') {
            $private = $value;
        } elseif ($key === 'Address' && $address === '') {
            foreach (explode(',', $value) as $one) {
                $one = trim($one);
                if (preg_match('/^(\d+\.\d+\.\d+\.\d+)\/(\d+)$/', $one, $match)) {
                    $address = $match[1];
                    break;
                }
            }
        } elseif ($key === 'PublicKey') {
            $peer = $value;
        } elseif ($key === 'Endpoint') {
            if (preg_match('/^(.+):(\d+)$/', $value, $match)) {
                $host = trim($match[1], '[]');
                $port = $match[2];
            }
        }
    }
    $keyOk = static function (string $value): bool {
        return (bool) preg_match('/^[A-Za-z0-9+\/]{42,44}={0,2}$/', $value);
    };
    if (!$keyOk($private) || !$keyOk($peer) || !filter_var($address, FILTER_VALIDATE_IP, FILTER_FLAG_IPV4)) {
        return zapret2_steer_fail(gettext('The WARP profile did not contain an IPv4 address and a key pair.'));
    }
    if (!preg_match('/^\d+$/', $port) || (int) $port < 1 || (int) $port > 65535) {
        return zapret2_steer_fail(gettext('The WARP profile has no usable endpoint port.'));
    }
    return [
        'ok'      => true,
        'private' => $private,
        'address' => $address,
        'peer'    => $peer,
        'host'    => $host,
        'port'    => $port,
    ];
}

function zapret2_wg_pubkey(string $private): string
{
    foreach (['/usr/bin/wg', '/usr/local/bin/wg'] as $bin) {
        if (!is_executable($bin)) {
            continue;
        }
        $spec = [0 => ['pipe', 'r'], 1 => ['pipe', 'w'], 2 => ['pipe', 'w']];
        $proc = proc_open(escapeshellarg($bin) . ' pubkey', $spec, $pipes);
        if (!is_resource($proc)) {
            continue;
        }
        fwrite($pipes[0], $private);
        fclose($pipes[0]);
        $public = trim((string) stream_get_contents($pipes[1]));
        fclose($pipes[1]);
        fclose($pipes[2]);
        proc_close($proc);
        if (preg_match('/^[A-Za-z0-9+\/]{42,44}={0,2}$/', $public)) {
            return $public;
        }
    }
    return '';
}

function zapret2_default_interface(): string
{
    $out = shell_exec('/sbin/route -n get -inet default 2>/dev/null');
    if (!is_string($out)) {
        return '';
    }
    if (preg_match('/^\s*interface:\s*(\S+)/m', $out, $match)) {
        return $match[1];
    }
    return '';
}

function zapret2_warp_listen_port(array $tunnels, int $keep): string
{
    if ($keep > 0) {
        return (string) $keep;
    }
    $used = [];
    foreach ($tunnels as $tunnel) {
        if (is_array($tunnel) && !empty($tunnel['listenport'])) {
            $used[(int) $tunnel['listenport']] = true;
        }
    }
    for ($port = 51820; $port < 51920; $port++) {
        if (!isset($used[$port])) {
            return (string) $port;
        }
    }
    return '51829';
}

function zapret2_warp_find_interface(string $tun): string
{
    global $config;
    foreach ($config['interfaces'] ?? [] as $name => $if) {
        if (!is_array($if)) {
            continue;
        }
        if (($if['descr'] ?? '') === ZAPRET2_WARP_DESCR) {
            return (string) $name;
        }
        if ($tun !== '' && ($if['if'] ?? '') === $tun) {
            return (string) $name;
        }
    }
    return '';
}

function zapret2_next_opt(): string
{
    global $config;
    for ($n = 1; $n < 1000; $n++) {
        if (!isset($config['interfaces']['opt' . $n])) {
            return 'opt' . $n;
        }
    }
    return '';
}

function zapret2_warp_write(array $profile, string $public): array
{
    global $config;
    foreach (zapret2_as_list($config['gateways']['gateway_item'] ?? null) as $gw) {
        if (is_array($gw) && ($gw['name'] ?? '') === ZAPRET2_WARP_GW && ($gw['descr'] ?? '') !== ZAPRET2_WARP_DESCR) {
            return zapret2_steer_fail(gettext('A gateway named ZAPRET2_WARP already exists.'));
        }
    }
    [$index, $existing] = zapret2_warp_find_tunnel();
    $tunnels = zapret2_wg_get('tunnels');
    $tun = (string) ($existing['name'] ?? '');
    if ($tun === '') {
        if (function_exists('next_wg_if')) {
            $tun = (string) next_wg_if();
        }
        if ($tun === '') {
            $used = [];
            foreach ($tunnels as $tunnel) {
                if (is_array($tunnel) && preg_match('/^tun_wg(\d+)$/', (string) ($tunnel['name'] ?? ''), $match)) {
                    $used[(int) $match[1]] = true;
                }
            }
            for ($n = 0; $n < 100; $n++) {
                if (!isset($used[$n])) {
                    $tun = 'tun_wg' . $n;
                    break;
                }
            }
        }
    }
    if ($tun === '') {
        return zapret2_steer_fail(gettext('No free WireGuard tunnel name is left.'));
    }
    $listen = zapret2_warp_listen_port($tunnels, (int) ($existing['listenport'] ?? 0));
    $tunnel = [
        'enabled'    => 'yes',
        'name'       => $tun,
        'descr'      => ZAPRET2_WARP_DESCR,
        'listenport' => $listen,
        'privatekey' => $profile['private'],
        'publickey'  => $public,
        'mtu'        => '1280',
        'addresses'  => [
            'row' => [
                ['address' => $profile['address'], 'mask' => '32', 'descr' => ZAPRET2_WARP_DESCR],
            ],
        ],
    ];
    if ($index >= 0) {
        $tunnels[$index] = $tunnel;
    } else {
        $tunnels[] = $tunnel;
    }
    zapret2_wg_set('tunnels', $tunnels);

    $peers = array_values(array_filter(zapret2_wg_get('peers'), static function ($peer): bool {
        return !(is_array($peer) && ($peer['descr'] ?? '') === ZAPRET2_WARP_DESCR);
    }));
    $peers[] = [
        'enabled'             => 'yes',
        'tun'                 => $tun,
        'descr'               => ZAPRET2_WARP_DESCR,
        'publickey'           => $profile['peer'],
        'presharedkey'        => '',
        'persistentkeepalive' => '25',
        'endpoint'            => $profile['host'],
        'port'                => $profile['port'],
        'allowedips'          => [
            'row' => [
                ['address' => '0.0.0.0', 'mask' => '0', 'descr' => ZAPRET2_WARP_DESCR],
            ],
        ],
    ];
    zapret2_wg_set('peers', $peers);

    if (!isset($config['installedpackages']['wireguard']['config'][0]) || !is_array($config['installedpackages']['wireguard']['config'][0])) {
        $config['installedpackages']['wireguard']['config'][0] = [];
    }
    $config['installedpackages']['wireguard']['config'][0]['enable'] = 'on';

    $opt = zapret2_warp_find_interface($tun);
    if ($opt === '') {
        $opt = zapret2_next_opt();
    }
    if ($opt === '') {
        return zapret2_steer_fail(gettext('No free OPT interface is left.'));
    }
    $config['interfaces'][$opt] = [
        'enable'   => true,
        'descr'    => ZAPRET2_WARP_DESCR,
        'if'       => $tun,
        'ipaddr'   => $profile['address'],
        'subnet'   => '32',
        'ipaddrv6' => 'none',
        'gateway'  => ZAPRET2_WARP_GW,
        'mtu'      => '1280',
        'spoofmac' => '',
    ];

    $gateways = zapret2_as_list($config['gateways']['gateway_item'] ?? null);
    $gwIndex = -1;
    foreach ($gateways as $i => $gw) {
        if (!is_array($gw)) {
            continue;
        }
        if (($gw['name'] ?? '') === ZAPRET2_WARP_GW) {
            $gwIndex = $i;
        }
    }
    $gateway = [
        'interface'    => $opt,
        'gateway'      => $profile['address'],
        'name'         => ZAPRET2_WARP_GW,
        'weight'       => '1',
        'ipprotocol'   => 'inet',
        'descr'        => ZAPRET2_WARP_DESCR,
        'monitor'      => '1.1.1.1',
        'interval'     => '',
        'alert_interval' => '',
    ];
    if ($gwIndex >= 0) {
        $gateways[$gwIndex] = array_merge($gateways[$gwIndex], $gateway);
    } else {
        $gateways[] = $gateway;
    }
    if (!isset($config['gateways']) || !is_array($config['gateways'])) {
        $config['gateways'] = [];
    }
    $config['gateways']['gateway_item'] = array_values($gateways);

    zapret2_warp_nat($opt);
    return ['ok' => true, 'tun' => $tun, 'opt' => $opt, 'message' => ''];
}

function zapret2_warp_nat(string $opt): void
{
    global $config;
    $mode = (string) ($config['nat']['outbound']['mode'] ?? 'automatic');
    if ($mode === 'automatic' || $mode === 'disabled') {
        return;
    }
    $rules = array_values(array_filter(zapret2_as_list($config['nat']['outbound']['rule'] ?? null), static function ($rule): bool {
        return !(is_array($rule) && ($rule['descr'] ?? '') === ZAPRET2_WARP_DESCR);
    }));
    $sources = zapret2_steer_ingress([$opt]);
    if ($sources === []) {
        $sources = ['any'];
    }
    $now = time();
    foreach ($sources as $source) {
        $rules[] = [
            'interface'     => $opt,
            'source'        => $source === 'any' ? ['any' => ''] : ['network' => $source],
            'destination'   => ['any' => ''],
            'ipprotocol'    => 'inet',
            'protocol'      => 'any',
            'target'        => '',
            'targetip'      => '',
            'sourceport'    => '',
            'natport'       => '',
            'staticnatport' => '',
            'descr'         => ZAPRET2_WARP_DESCR,
            'created'       => ['time' => $now, 'username' => 'zapret2'],
            'updated'       => ['time' => $now, 'username' => 'zapret2'],
        ];
    }
    if (!isset($config['nat']['outbound']) || !is_array($config['nat']['outbound'])) {
        $config['nat']['outbound'] = ['mode' => $mode];
    }
    $config['nat']['outbound']['rule'] = array_values($rules);
}

function zapret2_warp_remove_objects(): array
{
    global $config;
    [$index, $tunnel] = zapret2_warp_find_tunnel();
    $tun = (string) ($tunnel['name'] ?? '');
    if ($index >= 0) {
        $tunnels = zapret2_wg_get('tunnels');
        unset($tunnels[$index]);
        zapret2_wg_set('tunnels', $tunnels);
    }
    zapret2_wg_set('peers', array_values(array_filter(zapret2_wg_get('peers'), static function ($peer): bool {
        return !(is_array($peer) && ($peer['descr'] ?? '') === ZAPRET2_WARP_DESCR);
    })));
    $opt = zapret2_warp_find_interface($tun);
    if ($opt !== '') {
        if (function_exists('interface_bring_down')) {
            interface_bring_down($opt);
        }
        unset($config['interfaces'][$opt]);
    }
    $gateways = [];
    foreach (zapret2_as_list($config['gateways']['gateway_item'] ?? null) as $gw) {
        if (is_array($gw) && ($gw['name'] ?? '') === ZAPRET2_WARP_GW && ($gw['descr'] ?? '') === ZAPRET2_WARP_DESCR) {
            continue;
        }
        $gateways[] = $gw;
    }
    if (isset($config['gateways']) && is_array($config['gateways'])) {
        $config['gateways']['gateway_item'] = array_values($gateways);
    }
    if (isset($config['nat']['outbound']['rule'])) {
        $config['nat']['outbound']['rule'] = array_values(array_filter(
            zapret2_as_list($config['nat']['outbound']['rule']),
            static function ($rule): bool {
                return !(is_array($rule) && ($rule['descr'] ?? '') === ZAPRET2_WARP_DESCR);
            }
        ));
    }
    return ['tun' => $tun, 'opt' => $opt];
}

function zapret2_warp_sync(): void
{
    if (function_exists('wg_resync')) {
        wg_resync();
    }
    if (function_exists('system_routing_configure')) {
        system_routing_configure();
    }
    if (function_exists('setup_gateways_monitor')) {
        setup_gateways_monitor();
    }
    zapret2_filter_configure();
}

function zapret2_warp_forget(): void
{
    $stamp = ZAPRET2_WARP_DIR . '/installed-wgcf';
    $ours = is_file($stamp);
    if (is_dir(ZAPRET2_WARP_DIR)) {
        foreach (scandir(ZAPRET2_WARP_DIR) ?: [] as $name) {
            if ($name === '.' || $name === '..') {
                continue;
            }
            $path = ZAPRET2_WARP_DIR . '/' . $name;
            if (is_file($path)) {
                unlink($path);
            }
        }
        @rmdir(ZAPRET2_WARP_DIR);
    }
    if ($ours && is_file(ZAPRET2_WGCF_BIN)) {
        unlink(ZAPRET2_WGCF_BIN);
    }
}

function zapret2_warp_up(): array
{
    global $config;
    zapret2_load_pf();
    if (!is_file(ZAPRET2_WG_INC)) {
        return zapret2_steer_fail(gettext('Install the WireGuard package from System → Package Manager first. Steer does not install it.'));
    }
    require_once ZAPRET2_WG_INC;
    if (!function_exists('wg_resync')) {
        return zapret2_steer_fail(gettext('WireGuard is installed, but it has no wg_resync(). Update that package.'));
    }
    $binary = zapret2_wgcf_ensure();
    if (empty($binary['ok'])) {
        return $binary;
    }
    $bin = ZAPRET2_WGCF_BIN;
    $help = zapret2_exec(escapeshellarg($bin) . ' register --help');
    if (!str_contains($help['out'], '--accept-tos')) {
        return zapret2_steer_fail(gettext('This wgcf build cannot accept the terms on its own, so registration was not started.'));
    }
    $dir = zapret2_warp_dir();
    if (!is_file($dir . '/wgcf-account.toml')) {
        $reg = zapret2_exec('cd ' . escapeshellarg($dir) . ' && ' . escapeshellarg($bin) . ' register --accept-tos');
        if ($reg['code'] !== 0 || !is_file($dir . '/wgcf-account.toml')) {
            return zapret2_steer_fail(gettext('WARP registration failed.') . ' ' . zapret2_redact($reg['out']));
        }
        chmod($dir . '/wgcf-account.toml', 0600);
        zapret2_steer_log('warp: registered a new device');
    } else {
        zapret2_steer_log('warp: reused the saved account');
    }
    $genHelp = zapret2_exec(escapeshellarg($bin) . ' generate --help');
    $keepalive = str_contains($genHelp['out'], 'keepalive') ? ' --keepalive=25' : '';
    $gen = zapret2_exec('cd ' . escapeshellarg($dir) . ' && ' . escapeshellarg($bin) . ' generate' . $keepalive);
    $profilePath = $dir . '/wgcf-profile.conf';
    if ($gen['code'] !== 0 || !is_file($profilePath)) {
        return zapret2_steer_fail(gettext('WARP did not produce a WireGuard profile.') . ' ' . zapret2_redact($gen['out']));
    }
    chmod($profilePath, 0600);
    $profile = zapret2_warp_parse_profile((string) file_get_contents($profilePath));
    if (empty($profile['ok'])) {
        return $profile;
    }
    $public = zapret2_wg_pubkey($profile['private']);
    if ($public === '') {
        return zapret2_steer_fail(gettext('Could not derive the WireGuard public key. The WireGuard tools are not installed.'));
    }
    $before = zapret2_default_interface();
    $savedDefault = $config['gateways']['defaultgw4'] ?? '';
    $written = zapret2_warp_write($profile, $public);
    if (empty($written['ok'])) {
        return $written;
    }
    if ($savedDefault !== '') {
        $config['gateways']['defaultgw4'] = $savedDefault;
    }
    $cfg = zapret2_get_config();
    $cfg['steer_gateway'] = ZAPRET2_WARP_GW;
    if (!isset($config['installedpackages']['zapret2']['config'][0]) || !is_array($config['installedpackages']['zapret2']['config'][0])) {
        $config['installedpackages']['zapret2']['config'][0] = [];
    }
    $config['installedpackages']['zapret2']['config'][0] = $cfg;
    if (function_exists('write_config')) {
        write_config('Zapret2: bring up WARP');
    }
    $opt = (string) $written['opt'];
    wg_resync();
    if ($opt !== '' && function_exists('interface_configure')) {
        interface_configure($opt);
    }
    zapret2_warp_sync();
    $after = zapret2_default_interface();
    if ($after === (string) $written['tun'] && $after !== $before) {
        zapret2_warp_remove_objects();
        if (function_exists('write_config')) {
            write_config('Zapret2: roll back WARP');
        }
        zapret2_warp_sync();
        return zapret2_steer_fail(gettext('WARP took over the default route, so the tunnel was removed. The WAN route is unchanged.'));
    }
    $mode = (string) ($config['nat']['outbound']['mode'] ?? 'automatic');
    $message = gettext('WARP is up. The gateway ZAPRET2_WARP is selected for Steer.');
    if ($mode === 'disabled') {
        $message .= ' ' . gettext('Outbound NAT is disabled, so clients still need a NAT rule on this interface.');
    }
    zapret2_steer_log('warp: up tun=' . $written['tun'] . ' if=' . $opt . ' default=' . $after . ' nat=' . $mode);
    return zapret2_steer_ok($message);
}

function zapret2_warp_down(): array
{
    zapret2_load_pf();
    if (is_file(ZAPRET2_WG_INC)) {
        require_once ZAPRET2_WG_INC;
    }
    global $config;
    zapret2_warp_remove_objects();
    $cfg = zapret2_get_config();
    $cleared = false;
    if (($cfg['steer_gateway'] ?? '') === ZAPRET2_WARP_GW) {
        $cfg['steer_gateway'] = '';
        $cfg['steer_enabled'] = '';
        zapret2_steer_remove_objects();
        zapret2_steer_cron(false);
        $cleared = true;
    }
    if (!isset($config['installedpackages']['zapret2']['config'][0]) || !is_array($config['installedpackages']['zapret2']['config'][0])) {
        $config['installedpackages']['zapret2']['config'][0] = [];
    }
    $config['installedpackages']['zapret2']['config'][0] = $cfg;
    if (function_exists('write_config')) {
        write_config('Zapret2: remove WARP');
    }
    zapret2_warp_sync();
    $message = gettext('The WARP tunnel, interface, gateway, and NAT rule were removed. The account file was kept.');
    if ($cleared) {
        $message .= ' ' . gettext('Steer was turned off because it was using that gateway.');
    }
    zapret2_steer_log('warp: removed' . ($cleared ? ' steer-off' : ''));
    return zapret2_steer_ok($message);
}

function zapret2_warp_status(): array
{
    [$index] = zapret2_warp_find_tunnel();
    $gateways = zapret2_as_list($GLOBALS['config']['gateways']['gateway_item'] ?? null);
    $hasGw = false;
    foreach ($gateways as $gw) {
        if (is_array($gw) && ($gw['name'] ?? '') === ZAPRET2_WARP_GW) {
            $hasGw = true;
        }
    }
    return [
        'wireguard' => is_file(ZAPRET2_WG_INC),
        'account'   => is_file(ZAPRET2_WARP_DIR . '/wgcf-account.toml'),
        'tunnel'    => $index >= 0,
        'gateway'   => $hasGw,
    ];
}

function zapret2_steer_deinstall(bool $forgetAccount): void
{
    zapret2_load_pf();
    if (is_file(ZAPRET2_WG_INC)) {
        require_once ZAPRET2_WG_INC;
    }
    zapret2_steer_cron(false);
    zapret2_steer_remove_objects();
    zapret2_warp_remove_objects();
    $path = zapret2_steer_table_path();
    if (is_file($path)) {
        @unlink($path);
    }
    if (is_file(ZAPRET2_STEER_STATUS)) {
        @unlink(ZAPRET2_STEER_STATUS);
    }
    if ($forgetAccount && is_file(ZAPRET2_STEER_LOG)) {
        @unlink(ZAPRET2_STEER_LOG);
    }
    if ($forgetAccount) {
        zapret2_warp_forget();
    }
    if (function_exists('write_config')) {
        write_config('Zapret2: remove steer');
    }
    zapret2_warp_sync();
}

// ---------------------------------------------------------------------------
// Domain diagnosis (Services → Zapret2 → Diagnose)
// ---------------------------------------------------------------------------

function zapret2_ipv4_in_cidr(string $ip, string $cidr): bool
{
    if (!str_contains($cidr, '/')) {
        return $ip === $cidr;
    }
    [$net, $bits] = explode('/', $cidr, 2);
    $ipLong = ip2long($ip);
    $netLong = ip2long($net);
    $bits = (int) $bits;
    if ($ipLong === false || $netLong === false || $bits < 0 || $bits > 32) {
        return false;
    }
    if ($bits === 0) {
        return true;
    }
    $mask = -1 << (32 - $bits);
    return ($ipLong & $mask) === ($netLong & $mask);
}

function zapret2_ipv4_is_local(string $ip): bool
{
    foreach (zapret2_local_cidrs() as $cidr) {
        if (!str_contains($cidr, ':') && zapret2_ipv4_in_cidr($ip, $cidr)) {
            return true;
        }
    }
    return false;
}

function zapret2_ipv4_is_cloudflare(string $ip): bool
{
    $ranges = [
        '173.245.48.0/20', '103.21.244.0/22', '103.22.200.0/22', '103.31.4.0/22',
        '141.101.64.0/18', '108.162.192.0/18', '190.93.240.0/20', '188.114.96.0/20',
        '197.234.240.0/22', '198.41.128.0/17', '162.158.0.0/15', '104.16.0.0/13',
        '104.24.0.0/14', '172.64.0.0/13', '131.0.72.0/22',
    ];
    foreach ($ranges as $cidr) {
        if (zapret2_ipv4_in_cidr($ip, $cidr)) {
            return true;
        }
    }
    return false;
}

function zapret2_hostfile_cover(string $path, string $host): string
{
    if ($path === '' || !is_file($path)) {
        return '';
    }
    $domains = zapret2_list_parse((string) file_get_contents($path))['domains'];
    $found = zapret2_list_find($domains, $host);
    if ($found['exact'] !== '') {
        return $found['exact'];
    }
    return $found['parent'];
}

/**
 * @return array<int, array{askey:string, strategy:int}>
 */
function zapret2_learned_host_rows(string $host): array
{
    if (!is_file(ZAPRET2_LEARNED_FILE)) {
        return [];
    }
    $rows = [];
    foreach (file(ZAPRET2_LEARNED_FILE, FILE_IGNORE_NEW_LINES) ?: [] as $line) {
        $line = trim($line);
        if ($line === '' || $line[0] === '#') {
            continue;
        }
        if (!preg_match('/^([A-Za-z0-9_-]+)[ \t]+(\S+)[ \t]+(\d+)$/', $line, $match)) {
            continue;
        }
        if (strcasecmp($match[2], $host) !== 0) {
            continue;
        }
        $n = (int) $match[3];
        if ($n < 1 || $n > 64) {
            continue;
        }
        $rows[] = ['askey' => $match[1], 'strategy' => $n];
    }
    return $rows;
}

function zapret2_orch_strategy_brief(string $channel, int $n): string
{
    $verbs = [];
    foreach (zapret2_orch_channel($channel) as $line) {
        if (!preg_match('/(?:^|:)strategy=' . $n . '(?::|$)/', $line)) {
            continue;
        }
        if (preg_match('/^--lua-desync=([a-z_]+)/', $line, $match)) {
            $verbs[$match[1]] = true;
        }
    }
    return implode(' + ', array_keys($verbs));
}

/**
 * @return array{a:array<int, string>, aaaa:array<int, string>}
 */
function zapret2_domain_lookup(string $host): array
{
    $a = [];
    $aaaa = [];
    if (filter_var($host, FILTER_VALIDATE_IP, FILTER_FLAG_IPV4)) {
        return ['a' => [$host], 'aaaa' => []];
    }
    foreach (['A' => 'address', 'AAAA' => 'IPv6 address'] as $type => $label) {
        $out = [];
        $hostBin = is_executable('/usr/bin/host') ? '/usr/bin/host' : 'host';
        exec($hostBin . ' -t ' . $type . ' ' . escapeshellarg($host) . ' 2>/dev/null', $out);
        foreach ($out as $line) {
            if (!preg_match('/has ' . $label . ' ([0-9a-fA-F.:]+)/', $line, $match)) {
                continue;
            }
            if ($type === 'A') {
                $a[] = $match[1];
            } else {
                $aaaa[] = $match[1];
            }
        }
    }
    return ['a' => $a, 'aaaa' => $aaaa];
}

/**
 * @return array{ok:bool, code:int, http:int, bytes:int, ip:string, seconds:string, detail:string}
 */
function zapret2_domain_probe(string $host, bool $ipv6): array
{
    $curl = is_executable('/usr/local/bin/curl') ? '/usr/local/bin/curl' : 'curl';
    $flag = $ipv6 ? '-6' : '-4';
    $cmd = escapeshellarg($curl)
        . ' ' . $flag . ' -sS -o /dev/null --http1.1 --max-time 8 --connect-timeout 5'
        . ' -w ' . escapeshellarg('http=%{http_code} bytes=%{size_download} ip=%{remote_ip} time=%{time_total}')
        . ' ' . escapeshellarg('https://' . $host . '/');
    $out = [];
    $code = 0;
    exec($cmd . ' 2>&1', $out, $code);
    $text = trim(implode(' ', $out));
    $http = 0;
    $bytes = 0;
    $ip = '';
    $seconds = '';
    if (preg_match('/http=(\d+)/', $text, $match)) {
        $http = (int) $match[1];
    }
    if (preg_match('/bytes=(\d+)/', $text, $match)) {
        $bytes = (int) $match[1];
    }
    if (preg_match('/ip=([0-9a-fA-F.:]*)/', $text, $match)) {
        $ip = $match[1];
    }
    if (preg_match('/time=([0-9.]+)/', $text, $match)) {
        $seconds = $match[1];
    }
    $detail = preg_replace('/http=\d+ bytes=\d+ ip=\S* time=[0-9.]+/', '', $text) ?? '';
    $detail = trim(preg_replace('/[^\x20-\x7E]/', '', $detail) ?? '');
    if (strlen($detail) > 180) {
        $detail = substr($detail, 0, 180);
    }
    return [
        'ok'      => $code === 0 && $http !== 0,
        'code'    => $code,
        'http'    => $http,
        'bytes'   => $bytes,
        'ip'      => $ip,
        'seconds' => $seconds,
        'detail'  => $detail,
    ];
}

/**
 * Explain how the running profile treats one name, and whether the firewall
 * itself can finish an HTTPS request to it.
 *
 * @return array{host:string, level:string, summary:string, lines:array<int, string>}
 */
function zapret2_domain_diagnose(string $raw): array
{
    $host = zapret2_list_token($raw);
    if ($host === '') {
        return [
            'host'    => '',
            'level'   => 'danger',
            'summary' => gettext('That is not a domain or an IPv4 address.'),
            'lines'   => [],
        ];
    }

    $cfg = zapret2_get_config();
    $profile = (string) ($cfg['profile'] ?? 'default');
    $labels = zapret2_profile_labels();
    $profileName = $labels[$profile] ?? $profile;
    $running = zapret2_is_running();
    $spec = zapret2_flowseal_specs()[$profile] ?? null;
    $mode = $spec['mode'] ?? 'legacy';

    $cover = [];
    foreach (zapret2_list_catalog() as $id => $meta) {
        $hit = zapret2_hostfile_cover(zapret2_list_path($id), $host);
        if ($hit === '') {
            $userFile = zapret2_list_user_file($id);
            if ($userFile !== '') {
                $hit = zapret2_hostfile_cover(ZAPRET2_LIST_DIR . '/' . $userFile, $host);
            }
        }
        $cover[$id] = $hit;
    }
    $lookup = zapret2_domain_lookup($host);
    $localAddresses = array_values(array_filter($lookup['a'], 'zapret2_ipv4_is_local'));
    $cloudflare = array_values(array_filter($lookup['a'], 'zapret2_ipv4_is_cloudflare'));

    $lines = [];
    $lines[] = sprintf(gettext('Profile: %s.'), $profileName);
    $lines[] = $running
        ? gettext('Zapret2 is running.')
        : gettext('Zapret2 is not running.');
    $listed = [];
    foreach (zapret2_list_catalog() as $id => $meta) {
        if ($cover[$id] !== '') {
            $listed[] = gettext($meta['title']) . ' (' . $cover[$id] . ')';
        }
    }
    $lines[] = $listed === []
        ? gettext('Not on Exclusions, My names, Google, Video CDN, or Discord.')
        : sprintf(gettext('Lists: %s.'), implode(', ', $listed));
    if ($mode === 'orchestrator' && $cover['user'] !== '' && zapret2_list_profile_effective('user') === 'rotate') {
        $lines[] = gettext('My names keeps this host on the rotating strategy, even when it is also on Exclusions or Video CDN.');
    }
    if ($mode === 'orchestrator' && zapret2_list_profile_effective('video') !== 'rotate' && zapret2_list_opt('--hostlist', 'list-googlevideo.txt') === []) {
        $lines[] = gettext('Video CDN list is empty, so the fixed strategy is not installed.');
    }
    if ($lookup['a'] === [] && $lookup['aaaa'] === []) {
        $lines[] = gettext('The name does not resolve.');
    } else {
        $addr = implode(', ', $lookup['a']);
        if ($cloudflare !== []) {
            $addr .= ' (' . gettext('Cloudflare') . ')';
        }
        if ($lookup['aaaa'] !== []) {
            $addr .= ($addr !== '' ? ', ' : '') . sprintf(gettext('IPv6 %s'), implode(', ', $lookup['aaaa']));
        }
        $lines[] = sprintf(gettext('Addresses: %s.'), $addr);
    }

    $summary = '';
    $level = 'success';
    $lockedSend = false;
    $videoVerbs = [];
    foreach (zapret2_orch_channel('video') as $strategyLine) {
        if (preg_match('/^--lua-desync=([a-z_]+)/', $strategyLine, $match)) {
            $videoVerbs[$match[1]] = true;
        }
    }
    if ($videoVerbs === []) {
        $videoVerbs = ['fake' => true, 'multidisorder' => true];
    }
    $videoText = implode(' + ', array_keys($videoVerbs));
    if ($mode === 'orchestrator') {
        $videoText = zapret2_list_running_text('video');
    }
    $youtubeCdn = $cover['video'] === 'googlevideo.com';

    if ($lookup['a'] === [] && $lookup['aaaa'] === []) {
        $summary = gettext('This name does not resolve, so clients never open a connection for Zapret2 to rewrite.');
        $level = 'danger';
    } elseif ($lookup['a'] !== [] && count($localAddresses) === count($lookup['a'])) {
        $summary = gettext('Every address is local, loopback, or link-local. Those destinations are never diverted, so Zapret2 does not rewrite this name.');
        $level = 'danger';
    } elseif ($mode === 'orchestrator' && $cover['exclude'] !== '' && $cover['user'] === '') {
        $summary = sprintf(
            gettext('Zapret2 does not modify this name. Exclusions cover it (%s), and that profile matches before Video CDN and the rotating strategies.'),
            $cover['exclude']
        );
        $level = 'danger';
    } elseif ($mode === 'orchestrator' && $cover['video'] !== '' && $cover['user'] === '' && !$youtubeCdn && zapret2_list_profile_effective('video') !== 'rotate') {
        $summary = sprintf(
            gettext('This name is on the Video CDN list (%1$s). The Orchestrator does not rotate strategies for it. TCP is pinned to %2$s, and QUIC is pinned to one Google fake. A saved HTTPS strategy is ignored. Remove the name from Video CDN if the site itself does not open. That list is for a page that already opens while the video stalls.'),
            $cover['video'],
            $videoText
        );
        $videoChoice = zapret2_list_profile_effective('video');
        if ($videoChoice === 'window') {
            $summary .= ' ' . gettext('The SYN goes out with window size 1. wssize_fixer restores the real window after the ClientHello, so the download is not left slow.');
        } elseif ($videoChoice !== 'rotate') {
            $summary .= ' ' . sprintf(gettext('This list is pinned to %s.'), zapret2_list_running_text('video'));
        }
        if ($cloudflare !== []) {
            $summary .= ' ' . gettext('The addresses are Cloudflare. That YouTube strategy is a poor fit for them.');
        }
        foreach (zapret2_learned_host_rows($host) as $row) {
            $brief = zapret2_orch_strategy_brief($row['askey'], $row['strategy']);
            if ($brief === '') {
                $brief = zapret2_learned_strategy_name($row['askey'], $row['strategy']);
            }
            $lines[] = sprintf(
                gettext('Saved %1$s strategy %2$d (%3$s) is not applied.'),
                zapret2_learned_channel($row['askey']),
                $row['strategy'],
                $brief
            );
        }
        $level = 'danger';
    } elseif ($mode === 'orchestrator' && $cover['video'] !== '' && $cover['user'] === '' && zapret2_list_profile_effective('video') !== 'rotate') {
        $summary = sprintf(
            gettext('This is a YouTube CDN name (%s), so the fixed Video CDN strategy is the one the Orchestrator means to use: %s. It does not rotate.'),
            $cover['video'],
            $videoText
        );
        $level = 'info';
    } elseif ($mode === 'orchestrator' && $cover['user'] !== '' && zapret2_list_profile_effective('user') !== 'rotate') {
        $summary = sprintf(
            gettext('My names covers this host (%1$s). TLS is pinned to %2$s and does not rotate.'),
            $cover['user'],
            zapret2_list_running_text('user')
        );
        $level = 'info';
    } elseif ($mode === 'orchestrator' && $cover['user'] === '' && $cover['google'] !== '' && zapret2_list_profile_effective('google') !== 'rotate') {
        $summary = sprintf(
            gettext('Google covers this host (%1$s). TLS is pinned to %2$s and does not rotate.'),
            $cover['google'],
            zapret2_list_running_text('google')
        );
        $level = 'info';
    } elseif ($mode === 'orchestrator' && $cover['user'] === '' && $cover['discord'] !== '' && zapret2_list_profile_effective('discord') !== 'rotate') {
        $summary = sprintf(
            gettext('Discord covers this host (%1$s). TLS is pinned to %2$s and does not rotate. Voice still uses the rotating UDP strategies.'),
            $cover['discord'],
            zapret2_list_running_text('discord')
        );
        $level = 'info';
    } elseif (
        $mode === 'orchestrator'
        && $cover['user'] === '' && $cover['google'] === '' && $cover['video'] === '' && $cover['discord'] === ''
        && zapret2_list_profile_effective('other') !== 'rotate'
    ) {
        $otherChoice = zapret2_list_profile_effective('other');
        if ($otherChoice === 'pass') {
            $summary = gettext('This name is not on a list. Zapret2 passes it through and does not learn a strategy. HTTP and QUIC are passed through too. Discord voice still rotates.');
        } else {
            $summary = sprintf(
                gettext('This name is not on a list. TLS is pinned to %s and does not rotate. HTTP and QUIC are passed through. Discord voice still rotates.'),
                zapret2_list_running_text('other')
            );
        }
        $level = 'info';
    } elseif ($mode === 'orchestrator') {
        $saved = [];
        foreach (zapret2_learned_host_rows($host) as $row) {
            $brief = zapret2_orch_strategy_brief($row['askey'], $row['strategy']);
            if ($brief === '') {
                $brief = zapret2_learned_strategy_name($row['askey'], $row['strategy']);
            }
            $saved[] = zapret2_learned_channel($row['askey']) . ' ' . $row['strategy'] . ' (' . $brief . ')';
            if ($row['askey'] === 'tls' && $brief === 'send') {
                $lockedSend = true;
            }
        }
        if ($saved === []) {
            $summary = gettext('The Orchestrator rotates strategies for this name. Nothing is saved yet, so the next connection starts at the first strategy.');
        } else {
            $summary = sprintf(
                gettext('The Orchestrator rotates this name and has a saved strategy: %s. It keeps using that strategy until several connections fail.'),
                implode('; ', $saved)
            );
        }
        $level = 'success';
    } elseif ($mode === 'combo' || $mode === 'wiki') {
        if ($cover['discord'] !== '' && $mode === 'combo') {
            $summary = sprintf(
                gettext('The Discord strategy of this profile applies, because the Discord list covers the name (%s).'),
                $cover['discord']
            );
        } elseif ($cover['google'] !== '' || $cover['user'] !== '') {
            $which = $cover['user'] !== '' ? $cover['user'] : $cover['google'];
            $summary = sprintf(
                gettext('The YouTube strategy of this profile applies, because My names or Google covers the name (%s).'),
                $which
            );
        } elseif ($cover['exclude'] !== '') {
            $summary = sprintf(
                gettext('Zapret2 does not modify this name. Exclusions cover it (%s).'),
                $cover['exclude']
            );
            $level = 'danger';
        } else {
            $summary = gettext('The ordinary TLS strategy of this profile applies. The name is not on Discord, Google, or My names.');
        }
        if ($cover['video'] !== '') {
            $summary .= ' ' . sprintf(
                gettext('Video CDN lists %s, but only the Orchestrator uses that list.'),
                $cover['video']
            );
            if ($level === 'success') {
                $level = 'warning';
            }
        }
    } elseif ($mode === 'voice' || $mode === 'circular') {
        if ($cover['discord'] !== '') {
            $summary = sprintf(
                gettext('This profile only rewrites Discord, and the Discord list covers the name (%s).'),
                $cover['discord']
            );
        } else {
            $summary = gettext('This profile only rewrites Discord names. This host is not on that list, so Zapret2 leaves it alone.');
            $level = 'danger';
        }
    } else {
        $discordOn = ($cfg['discord_enabled'] ?? '') === 'on';
        $youtubeOn = ($cfg['youtube_enabled'] ?? '') === 'on';
        $user = $cover['user'];
        $yt = $youtubeOn ? zapret2_hostfile_cover(ZAPRET2_YOUTUBE_HOSTLIST, $host) : '';
        $dc = $discordOn ? zapret2_hostfile_cover(ZAPRET2_DISCORD_HOSTLIST, $host) : '';
        if ($discordOn || $youtubeOn) {
            if ($user !== '' || $yt !== '' || $dc !== '') {
                $hit = $user !== '' ? $user : ($yt !== '' ? $yt : $dc);
                $summary = sprintf(
                    gettext('This legacy profile rewrites the name, because a host list covers it (%s). One strategy is used: %s.'),
                    $hit,
                    $profileName
                );
            } else {
                $summary = gettext('This legacy profile only rewrites YouTube, Discord, and My names. This host is not on those lists, so Zapret2 leaves it alone.');
                $level = 'danger';
            }
        } else {
            $summary = sprintf(
                gettext('This legacy profile uses one strategy for every TCP 80/443 connection: %s. Host lists do not filter it.'),
                $profileName
            );
            $alias = trim((string) ($cfg['alias_name'] ?? ''));
            if ($alias !== '') {
                $rules = [];
                exec('ipfw list 2>/dev/null', $rules);
                $limited = false;
                foreach ($rules as $rule) {
                    if (preg_match('/\b100\b/', $rule) && str_contains($rule, 'table(1)')) {
                        $limited = true;
                    }
                }
                $inTable = false;
                foreach ($lookup['a'] as $ip) {
                    if (zapret2_alias_has_ip($ip)) {
                        $inTable = true;
                    }
                }
                if ($limited && $lookup['a'] !== [] && !$inTable) {
                    $summary = sprintf(
                        gettext('The divert is limited to alias %s. None of the addresses are in that alias, so Zapret2 does not see this name.'),
                        $alias
                    );
                    $level = 'danger';
                } elseif ($limited) {
                    $lines[] = sprintf(gettext('The divert is limited to alias %s.'), $alias);
                }
            }
        }
    }

    if (!$running) {
        $summary .= ' ' . gettext('Zapret2 is not running, so nothing is rewritten until it is started.');
        if ($level === 'success' || $level === 'info') {
            $level = 'warning';
        }
    }

    $skipProbe = ($lookup['a'] === [] && $lookup['aaaa'] === [])
        || ($lookup['a'] !== [] && count($localAddresses) === count($lookup['a']));
    if (!$skipProbe) {
        $probe = zapret2_domain_probe($host, $lookup['a'] === []);
        $answered = $probe['http'] !== 0 && ($probe['ok'] || $probe['bytes'] >= 2048);
        $tlsReached = in_array($probe['code'], [51, 60], true);
        if ($tlsReached && !$answered) {
            $lines[] = gettext('Firewall check: TLS reached the server. The certificate is for a different name, which is normal for a CDN name used only as a suffix.');
        } elseif ($answered) {
            $lines[] = sprintf(
                gettext('Firewall check: HTTP %1$d from %2$s, %3$d bytes.'),
                $probe['http'],
                $probe['ip'] !== '' ? $probe['ip'] : gettext('the server'),
                $probe['bytes']
            );
            if ($level === 'danger') {
                $level = 'warning';
            }
        } elseif ($probe['http'] !== 0) {
            $lines[] = sprintf(
                gettext('Firewall check: HTTP %1$d, then the transfer stopped after %2$d bytes.'),
                $probe['http'],
                $probe['bytes']
            );
            $summary .= ' ' . gettext('The server answered, and then the transfer stalled.');
            if ($level === 'success' || $level === 'info') {
                $level = 'warning';
            }
        } else {
            $lines[] = gettext('Firewall check: no HTTP response before the timeout.');
            $summary .= ' ' . gettext('A request from the firewall to this name got no HTTP response.');
            if ($lockedSend) {
                $summary .= ' ' . gettext('The saved HTTPS strategy only sends the original packet again, so DPI still sees the real ClientHello.');
            }
            if ($level === 'success' || $level === 'info') {
                $level = 'warning';
            }
        }
    }

    $logLines = [];
    $hostPattern = '/(^|[^A-Za-z0-9.-])' . preg_quote($host, '/') . '([^A-Za-z0-9.-]|$)/i';
    foreach (zapret2_read_log(80, $host) as $logLine) {
        if (preg_match($hostPattern, $logLine)) {
            $logLines[] = $logLine;
        }
    }
    foreach (array_slice($logLines, -5) as $logLine) {
        $lines[] = $logLine;
    }

    return [
        'host'    => $host,
        'level'   => $level,
        'summary' => trim($summary),
        'lines'   => $lines,
    ];
}

function zapret2_alias_has_ip(string $ip): bool
{
    $out = [];
    exec('ipfw table 1 list 2>/dev/null', $out);
    foreach ($out as $line) {
        if (!preg_match('/^([0-9.]+)(?:\/(\d+))?/', trim($line), $match)) {
            continue;
        }
        $bits = $match[2] ?? '32';
        if (zapret2_ipv4_in_cidr($ip, $match[1] . '/' . $bits)) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// CLI entry point (when invoked directly as: php zapret2.inc <cmd>)
// ---------------------------------------------------------------------------

if (php_sapi_name() === 'cli' && isset($argv[0]) && basename($argv[0]) === 'zapret2.inc') {
    // Load pfSense environment
    if (file_exists('/etc/inc/globals.inc')) {
        require_once('/etc/inc/globals.inc');
        require_once('/etc/inc/config.inc');
        require_once('/etc/inc/functions.inc');
    }

    $cmd = $argv[1] ?? 'status';
    switch ($cmd) {
        case 'start':
            exit(zapret2_start() ? 0 : 1);
        case 'stop':
            exit(zapret2_stop() ? 0 : 1);
        case 'restart':
            exit(zapret2_restart() ? 0 : 1);
        case 'status':
            $s = zapret2_get_status();
            echo 'enabled: '      . ($s['enabled'] ? 'yes' : 'no') . "\n";
            echo 'running: '      . ($s['running'] ? 'yes' : 'no') . "\n";
            echo 'profile: '      . $s['profile'] . "\n";
            echo 'divert_port: '  . $s['divert_port'] . "\n";
            $allPids = [];
            foreach ($s['pids'] as $proc => $pidList) {
                $allPids[] = $proc . ':' . implode(',', $pidList);
            }
            echo 'pids: ' . (implode(' ', $allPids) ?: 'none') . "\n";
            exit(0);
        case 'configtest':
            $exitCode = 0;
            if (!file_exists(ZAPRET2_DVTWS_BIN)) {
                fwrite(STDERR, 'ERROR: dvtws2 not found at ' . ZAPRET2_DVTWS_BIN . "\n");
                $exitCode = 1;
            } elseif (!is_executable(ZAPRET2_DVTWS_BIN)) {
                fwrite(STDERR, 'ERROR: dvtws2 is not executable at ' . ZAPRET2_DVTWS_BIN . "\n");
                $exitCode = 1;
            }
            if (!file_exists(ZAPRET2_LUA_DIR . '/zapret-lib.lua')) {
                fwrite(STDERR, 'ERROR: zapret-lib.lua not found in ' . ZAPRET2_LUA_DIR . "\n");
                $exitCode = 1;
            }
            if (!file_exists(ZAPRET2_LUA_DIR . '/zapret-antidpi.lua')) {
                fwrite(STDERR, 'ERROR: zapret-antidpi.lua not found in ' . ZAPRET2_LUA_DIR . "\n");
                $exitCode = 1;
            }
            if ($exitCode !== 0) {
                exit($exitCode);
            }
            echo 'OK: ' . zapret2_build_command_dry() . "\n";
            exit(0);
        case 'lists-update':
            $result = zapret2_list_refresh_exclude(false);
            echo ($result['message'] ?? '') . "\n";
            exit(!empty($result['ok']) ? 0 : 1);
        case 'steer-refresh':
            $result = zapret2_steer_refresh();
            echo ($result['message'] ?? '') . "\n";
            exit(!empty($result['ok']) ? 0 : 1);
        default:
            fwrite(STDERR, "Usage: zapret2.inc [start|stop|restart|status|configtest|lists-update|steer-refresh]\n");
            exit(1);
    }
}
