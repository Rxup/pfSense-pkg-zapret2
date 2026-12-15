<?php
/*
 * zapret2_order.php — order of Orchestrator strategies
 */

##|+PRIV
##|*IDENT=page-services-zapret2-order
##|*NAME=Services: Zapret2: Order
##|*DESCR=Allow access to the Zapret2 strategy order page.
##|*MATCH=zapret2_order.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$channels = zapret2_orch_channels();
$channel = (string) ($_REQUEST['channel'] ?? 'tls');
if (!isset($channels[$channel])) {
    $channel = 'tls';
}

$input_errors = [];
$saved_note = '';

if ($_POST) {
    $act = (string) ($_POST['act'] ?? '');
    $postedChannel = (string) ($_POST['channel'] ?? '');
    if (!isset($channels[$postedChannel])) {
        $input_errors[] = gettext('Unknown channel.');
    } else {
        $channel = $postedChannel;
        $rows = zapret2_orch_order_rows($channel);
        $knownCount = [];
        $current = [];
        foreach ($rows as $row) {
            $knownCount[$row['id']] = ($knownCount[$row['id']] ?? 0) + 1;
            $current[] = $row['id'];
        }
        $map = zapret2_orch_saved_ids();
        if ($rows === []) {
            $input_errors[] = gettext('The strategy file is not downloaded yet, so this list cannot be reordered.');
        } elseif ($act === 'reset') {
            if (($map[$channel] ?? []) === []) {
                $saved_note = gettext('This channel is already using the default order.');
            } else {
                $map[$channel] = [];
                $cfg = zapret2_get_config();
                $cfg['orch_order'] = zapret2_orch_order_string($map);
                zapret2_save_config($cfg);
                $fresh = [];
                foreach (zapret2_orch_order_rows($channel) as $row) {
                    $fresh[] = $row['id'];
                }
                if (zapret2_remap_learned_channel($channel, $current, $fresh)) {
                    $saved_note = gettext('Default order restored. Learned sites stayed on the same strategies and Zapret2 restarted.');
                } else {
                    $input_errors[] = gettext('The order was restored, but Zapret2 did not start again.');
                }
            }
        } elseif ($act === 'save') {
            $posted = [];
            $seen = [];
            foreach (explode(',', (string) ($_POST['order'] ?? '')) as $id) {
                $id = trim($id);
                if ($id === '' || !isset($knownCount[$id])) {
                    continue;
                }
                $seen[$id] = ($seen[$id] ?? 0) + 1;
                if ($seen[$id] <= $knownCount[$id]) {
                    $posted[] = $id;
                }
            }
            $left = $knownCount;
            foreach ($posted as $id) {
                $left[$id]--;
            }
            foreach ($current as $id) {
                if (($left[$id] ?? 0) > 0) {
                    $posted[] = $id;
                    $left[$id]--;
                }
            }
            if ($posted === $current) {
                if (($map[$channel] ?? []) !== [] && $map[$channel] !== $posted) {
                    $map[$channel] = $posted;
                    $cfg = zapret2_get_config();
                    $cfg['orch_order'] = zapret2_orch_order_string($map);
                    zapret2_save_config($cfg);
                }
                $saved_note = gettext('The order is unchanged.');
            } else {
                $map[$channel] = $posted;
                $cfg = zapret2_get_config();
                $cfg['orch_order'] = zapret2_orch_order_string($map);
                zapret2_save_config($cfg);
                if (zapret2_remap_learned_channel($channel, $current, $posted)) {
                    $saved_note = gettext('Order saved. Learned sites stayed on the same strategies and Zapret2 restarted.');
                } else {
                    $input_errors[] = gettext('The order was saved, but Zapret2 did not start again.');
                }
            }
        }
    }
}

$rows = zapret2_orch_order_rows($channel);
$usingDefault = (zapret2_orch_saved_ids()[$channel] ?? []) === [];
$ids = [];
foreach ($rows as $row) {
    $ids[] = $row['id'];
}

$pgtitle = [gettext('Services'), gettext('Zapret2'), gettext('Order')];
$pglinks = ['', '/zapret2/zapret2.php', '@self'];
$shortcut_section = 'zapret2';

include('head.inc');
zapret2_display_tabs('order');

if (!empty($input_errors)) {
    print_input_errors($input_errors);
}
if ($saved_note !== '') {
    print_info_box($saved_note, 'success');
}
?>

<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= gettext('Strategy order') ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted" style="margin-bottom:12px">
            <?= gettext('The Orchestrator tries these strategies from the top. On HTTPS the default starts with Flowseal Domain TLS, then a fake ClientHello plus a split, then other handshake changes, then a bare resend. The row marked best is where a new site starts: the strategy already saved for the most sites, or position 1 when nothing is saved. Saving a different order keeps each learned site on the same strategy and restarts Zapret2.') ?>
        </p>
        <p style="margin-bottom:12px">
            <?php foreach ($channels as $key => $label): ?>
                <?php if ($key === $channel): ?>
                    <strong><?= htmlspecialchars(gettext($label)) ?></strong>
                <?php else: ?>
                    <a href="?channel=<?= htmlspecialchars($key) ?>"><?= htmlspecialchars(gettext($label)) ?></a>
                <?php endif; ?>
                <?php if ($key !== 'discord'): ?> · <?php endif; ?>
            <?php endforeach; ?>
        </p>
        <?php if ($rows === []): ?>
            <p><em><?= gettext('No downloaded strategy list yet. The Orchestrator is using its built-in strategies, in a fixed order. Use Update strategies on the Settings page first.') ?></em></p>
        <?php else: ?>
            <p>
                <?php if ($usingDefault): ?>
                    <span class="label label-info"><?= gettext('Default order') ?></span>
                <?php else: ?>
                    <span class="label label-warning"><?= gettext('Custom order') ?></span>
                <?php endif; ?>
            </p>
            <form method="post" id="order-form">
                <input type="hidden" name="channel" value="<?= htmlspecialchars($channel) ?>">
                <input type="hidden" name="order" id="order-ids" value="<?= htmlspecialchars(implode(',', $ids)) ?>">
                <table class="table table-striped table-condensed" style="margin-bottom:12px">
                    <thead>
                        <tr>
                            <th><?= gettext('Position') ?></th>
                            <th><?= gettext('Strategy') ?></th>
                            <th><?= gettext('Sites') ?></th>
                            <th style="width:1%"></th>
                        </tr>
                    </thead>
                    <tbody id="order-body">
                    <?php foreach ($rows as $index => $row): ?>
                        <tr data-id="<?= htmlspecialchars($row['id']) ?>">
                            <td class="z2-pos"><?= (int) ($index + 1) ?></td>
                            <td>
                                <?= htmlspecialchars($row['name']) ?>
                                <?php if ($row['start']): ?>
                                    <span class="label label-success"><?= gettext('best') ?></span>
                                <?php endif; ?>
                                <?php if ($row['detail'] !== '' && $row['detail'] !== $row['name']): ?>
                                    <div class="text-muted" style="white-space:normal; overflow-wrap:anywhere"><?= htmlspecialchars($row['detail']) ?></div>
                                <?php endif; ?>
                            </td>
                            <td><?= (int) $row['hosts'] ?></td>
                            <td style="white-space:nowrap; width:1%">
                                <button type="button" class="btn btn-default btn-xs" onclick="z2Move(this, -1)"><?= gettext('Up') ?></button>
                                <button type="button" class="btn btn-default btn-xs" onclick="z2Move(this, 1)"><?= gettext('Down') ?></button>
                            </td>
                        </tr>
                    <?php endforeach; ?>
                    </tbody>
                </table>
                <button type="submit" name="act" value="save" class="btn btn-primary">
                    <i class="fa-solid fa-save icon-embed-btn"></i>
                    <?= gettext('Save') ?>
                </button>
                <button type="submit" name="act" value="reset" class="btn btn-default">
                    <?= gettext('Reset to default') ?>
                </button>
            </form>
            <script type="text/javascript">
            //<![CDATA[
            function z2Move(btn, dir) {
                var row = btn.closest('tr');
                var body = row.parentNode;
                if (dir < 0 && row.previousElementSibling) {
                    body.insertBefore(row, row.previousElementSibling);
                }
                if (dir > 0 && row.nextElementSibling) {
                    body.insertBefore(row.nextElementSibling, row);
                }
                var ids = [];
                var pos = 1;
                Array.prototype.forEach.call(body.querySelectorAll('tr'), function (tr) {
                    var cell = tr.querySelector('.z2-pos');
                    if (cell) {
                        cell.textContent = String(pos);
                    }
                    pos += 1;
                    ids.push(tr.getAttribute('data-id'));
                });
                document.getElementById('order-ids').value = ids.join(',');
            }
            document.getElementById('order-form').addEventListener('submit', function () {
                if (typeof csrfMagicName !== 'undefined' && !this.querySelector('[name="' + csrfMagicName + '"]')) {
                    var token = document.createElement('input');
                    token.type = 'hidden';
                    token.name = csrfMagicName;
                    token.value = csrfMagicToken;
                    this.appendChild(token);
                }
            });
            //]]>
            </script>
        <?php endif; ?>
    </div>
</div>

<?php
include('foot.inc');
