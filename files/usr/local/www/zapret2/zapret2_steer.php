<?php
/*
 * zapret2_steer.php — send selected host lists through an existing gateway
 */

##|+PRIV
##|*IDENT=page-services-zapret2-steer
##|*NAME=Services: Zapret2: Steer
##|*DESCR=Allow access to Zapret2 selective routing.
##|*MATCH=zapret2_steer.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$input_errors = [];
$action_message = '';
$action_ok = false;

if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $act = (string) ($_POST['act'] ?? '');
    if ($act === 'save') {
        $cfg = zapret2_get_config();
        $picked = [];
        foreach ((array) ($_POST['lists'] ?? []) as $id) {
            $id = (string) $id;
            if (in_array($id, ZAPRET2_STEER_LISTS, true)) {
                $picked[] = $id;
            }
        }
        $cfg['steer_lists'] = implode(',', $picked);
        $cfg['steer_gateway'] = trim((string) ($_POST['gateway'] ?? ''));
        if (!empty($_POST['enabled'])) {
            $result = zapret2_steer_apply($cfg);
        } else {
            $result = zapret2_steer_disable($cfg);
        }
    } elseif ($act === 'refresh') {
        $result = zapret2_steer_refresh();
    } elseif ($act === 'warp-up') {
        $result = zapret2_warp_up();
    } elseif ($act === 'warp-down') {
        $result = zapret2_warp_down();
    } else {
        $result = ['ok' => false, 'message' => gettext('Unknown action.')];
    }
    if (!empty($result['ok'])) {
        $action_ok = true;
        $action_message = (string) ($result['message'] ?? '');
    } else {
        $input_errors[] = (string) ($result['message'] ?? gettext('Steer was not changed.'));
    }
}

$cfg = zapret2_get_config();
$choices = zapret2_steer_gateway_choices();
$selected = zapret2_steer_selected($cfg);
$gateway = (string) ($cfg['steer_gateway'] ?? '');
$status = zapret2_steer_read_status();
$gwStatus = zapret2_steer_gateway_status($gateway);
$warp = zapret2_warp_status();
$catalog = zapret2_list_catalog();
$enabled = ($cfg['steer_enabled'] ?? '') === 'on';
$logLines = zapret2_read_log(40, '', ZAPRET2_STEER_LOG);

$pgtitle = [gettext('Services'), gettext('Zapret2'), gettext('Steer')];
$pglinks = ['', '/zapret2/zapret2.php', '@self'];
$shortcut_section = 'zapret2';

include('head.inc');
zapret2_display_tabs('steer');

if (!empty($input_errors)) {
    print_input_errors($input_errors);
}
if ($action_ok && $action_message !== '') {
    print_info_box($action_message, 'success');
}
?>

<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= gettext('Selected names through a gateway') ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted">
            <?= gettext('Names in the lists below are resolved to addresses. A floating rule sends those addresses to the gateway you pick. Everything else stays on the normal path and can still be handled by Zapret2. A resolved name does not include every subdomain, so youtube.com does not pull in each googlevideo address. A client that resolves names somewhere else can get addresses this table does not have.') ?>
        </p>
        <p>
            <?php if (!empty($status['time'])): ?>
                <?= sprintf(
                    gettext('Last refresh: %1$s, %2$d names, %3$d addresses.'),
                    date('Y-m-d H:i', (int) $status['time']),
                    (int) ($status['domains'] ?? 0),
                    (int) ($status['addresses'] ?? 0)
                ) ?>
            <?php else: ?>
                <?= gettext('The address table has not been built yet.') ?>
            <?php endif; ?>
            <?php if ($gateway !== ''): ?>
                <?= ' ' . sprintf(gettext('Gateway %s.'), htmlspecialchars($gwStatus !== '' ? $gwStatus : gettext('has no status yet'))) ?>
            <?php endif; ?>
        </p>

        <form method="post" action="/zapret2/zapret2_steer.php" class="zapret2-post">
            <input type="hidden" name="act" value="save">
            <div class="checkbox">
                <label>
                    <input type="checkbox" name="enabled" value="yes" <?= $enabled ? 'checked' : '' ?>>
                    <?= gettext('Enable Steer') ?>
                </label>
            </div>
            <div class="form-group">
                <label for="gateway"><?= gettext('Gateway') ?></label>
                <select name="gateway" id="gateway" class="form-control">
                    <option value=""><?= gettext('Choose a gateway') ?></option>
                    <?php foreach ($choices as $name => $choice): ?>
                        <option value="<?= htmlspecialchars($name) ?>" <?= $gateway === $name ? 'selected' : '' ?>>
                            <?= htmlspecialchars($choice['label']) ?>
                        </option>
                    <?php endforeach; ?>
                </select>
            </div>
            <div class="form-group">
                <label><?= gettext('Lists') ?></label>
                <?php foreach (ZAPRET2_STEER_LISTS as $id): ?>
                    <div class="checkbox">
                        <label>
                            <input type="checkbox" name="lists[]" value="<?= htmlspecialchars($id) ?>" <?= in_array($id, $selected, true) ? 'checked' : '' ?>>
                            <?= htmlspecialchars(gettext($catalog[$id]['title'] ?? $id)) ?>
                        </label>
                    </div>
                <?php endforeach; ?>
            </div>
            <button type="submit" class="btn btn-primary"><?= gettext('Apply') ?></button>
        </form>
        <form method="post" action="/zapret2/zapret2_steer.php" class="zapret2-post" style="margin-top:12px">
            <input type="hidden" name="act" value="refresh">
            <button type="submit" class="btn btn-default" <?= $enabled ? '' : 'disabled' ?>><?= gettext('Refresh addresses') ?></button>
        </form>
    </div>
</div>

<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= gettext('Cloudflare WARP') ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted">
            <?= gettext('This registers one free Cloudflare WARP device and accepts Cloudflare’s terms. The client is the unofficial wgcf tool, not a Cloudflare product. It creates a WireGuard tunnel, an interface, the gateway ZAPRET2_WARP, and outbound NAT when NAT is hybrid or manual. The private key is stored in the firewall configuration, the same way as any other WireGuard tunnel. Install the WireGuard package first. If the tunnel would replace the default route, it is removed again. There is no AmneziaWG obfuscation: a provider that blocks UDP 2408 leaves the gateway down.') ?>
        </p>
        <p>
            <?= $warp['wireguard'] ? gettext('WireGuard package: installed.') : gettext('WireGuard package: not installed.') ?>
            <?= ' ' . ($warp['account'] ? gettext('WARP account: saved.') : gettext('WARP account: none yet.')) ?>
            <?= ' ' . ($warp['tunnel'] ? gettext('Tunnel: present.') : gettext('Tunnel: absent.')) ?>
        </p>
        <form method="post" action="/zapret2/zapret2_steer.php" class="zapret2-post" id="warp-up" style="display:inline-block">
            <input type="hidden" name="act" value="warp-up">
            <button type="submit" class="btn btn-primary"><?= gettext('Bring up WARP') ?></button>
        </form>
        <form method="post" action="/zapret2/zapret2_steer.php" class="zapret2-post" id="warp-down" style="display:inline-block;margin-left:6px">
            <input type="hidden" name="act" value="warp-down">
            <button type="submit" class="btn btn-danger" <?= $warp['tunnel'] || $warp['gateway'] ? '' : 'disabled' ?>><?= gettext('Remove WARP') ?></button>
        </form>
    </div>
</div>

<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= gettext('Log') ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted" style="margin-bottom:8px">
            <?= htmlspecialchars(ZAPRET2_STEER_LOG) ?>.
            <?= gettext('Last 40 lines. A refresh writes one line every five minutes: how many names resolved, how many did not, and whether the firewall table accepted them. Enable, disable, and WARP steps are here too. Keys are not written.') ?>
        </p>
        <?php if ($logLines === []): ?>
            <p style="margin-bottom:0"><em><?= gettext('Nothing here yet.') ?></em></p>
        <?php else: ?>
            <pre id="zapret2-steer-log" style="max-height:320px;overflow-y:auto;font-size:12px;padding:8px 12px;margin-bottom:0"><?php
            foreach ($logLines as $line) {
                echo htmlspecialchars($line) . "\n";
            }
            ?></pre>
            <script type="text/javascript">
            //<![CDATA[
            var steerLog = document.getElementById('zapret2-steer-log');
            if (steerLog) { steerLog.scrollTop = steerLog.scrollHeight; }
            //]]>
            </script>
        <?php endif; ?>
    </div>
</div>

<script type="text/javascript">
//<![CDATA[
document.querySelectorAll('form.zapret2-post').forEach(function(form) {
    form.addEventListener('submit', function() {
        if (typeof csrfMagicName !== 'undefined' && !form.querySelector('[name="' + csrfMagicName + '"]')) {
            var token = document.createElement('input');
            token.type = 'hidden';
            token.name = csrfMagicName;
            token.value = csrfMagicToken;
            form.appendChild(token);
        }
    });
});
var warpUp = document.getElementById('warp-up');
if (warpUp) {
    warpUp.addEventListener('submit', function(event) {
        if (!confirm(<?= json_encode(gettext('Register a free Cloudflare WARP device and create a WireGuard tunnel? This accepts Cloudflare’s terms.')) ?>)) {
            event.preventDefault();
        }
    });
}
var warpDown = document.getElementById('warp-down');
if (warpDown) {
    warpDown.addEventListener('submit', function(event) {
        if (!confirm(<?= json_encode(gettext('Remove the WARP tunnel and gateway? The account file is kept.')) ?>)) {
            event.preventDefault();
        }
    });
}
//]]>
</script>

<?php
include('foot.inc');
