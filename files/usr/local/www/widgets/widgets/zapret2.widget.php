<?php
/*
 * zapret2.widget.php — Dashboard status for Zapret2 and Telegram Proxy
 */

require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$cfg = zapret2_get_config();
$labels = zapret2_profile_labels();
$profile = $labels[$cfg['profile'] ?? ''] ?? (string) ($cfg['profile'] ?? '');
$zapretRunning = zapret2_is_running();
$proxyRunning = zapret2_tgproxy_running();

$state = static function (bool $on): string {
    if ($on) {
        return '<span class="text-success">' . gettext('Running') . '</span>';
    }
    return '<span class="text-danger">' . gettext('Stopped') . '</span>';
};
?>
<div class="table-responsive">
    <table class="table table-striped table-condensed">
        <tbody>
            <tr>
                <td><a href="/zapret2/zapret2.php"><?= gettext('Zapret2') ?></a></td>
                <td><?= $state($zapretRunning) ?></td>
                <td><?= htmlspecialchars($profile) ?></td>
            </tr>
            <tr>
                <td><a href="/zapret2/zapret2_tgproxy.php"><?= gettext('Telegram Proxy') ?></a></td>
                <td><?= $state($proxyRunning) ?></td>
                <td></td>
            </tr>
        </tbody>
    </table>
</div>
<?php if (($cfg['profile'] ?? '') === 'fs_orch'): ?>
    <table class="table table-condensed" style="margin-bottom:0">
        <thead>
            <tr>
                <th><?= gettext('Channel') ?></th>
                <th><?= gettext('Starts at') ?></th>
                <th><?= gettext('Learned') ?></th>
            </tr>
        </thead>
        <tbody>
        <?php foreach (zapret2_orch_channels() as $key => $label): ?>
            <?php
            $rows = zapret2_orch_order_rows($key);
            $learned = 0;
            $start = '';
            foreach ($rows as $row) {
                $learned += (int) $row['hosts'];
                if ($row['start']) {
                    $start = (string) $row['n'] . ' ' . $row['name'];
                }
            }
            if ($start === '' && $rows !== []) {
                $start = '1 ' . $rows[0]['name'];
            }
            ?>
            <tr>
                <td><a href="/zapret2/zapret2_order.php?channel=<?= htmlspecialchars($key) ?>"><?= htmlspecialchars(gettext($label)) ?></a></td>
                <td><?= $start === '' ? '—' : htmlspecialchars($start) ?></td>
                <td><?= (int) $learned ?></td>
            </tr>
        <?php endforeach; ?>
        </tbody>
    </table>
<?php endif; ?>
