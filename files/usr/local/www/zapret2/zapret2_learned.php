<?php
/*
 * zapret2_learned.php — strategies the Orchestrator has settled on
 */

##|+PRIV
##|*IDENT=page-services-zapret2-learned
##|*NAME=Services: Zapret2: Learned
##|*DESCR=Allow access to the Zapret2 learned strategies page.
##|*MATCH=zapret2_learned.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$pconfig = zapret2_get_config();
$input_errors = [];
$learned_cleared = false;

if ($_POST) {
    $act = $_POST['act'] ?? '';
    if ($act === 'clear_learned') {
        if (zapret2_clear_learned()) {
            $learned_cleared = true;
        } else {
            $input_errors[] = gettext('Learned strategies were erased, but Zapret2 did not start again.');
        }
    }
}

$pgtitle = [gettext('Services'), gettext('Zapret2'), gettext('Learned')];
$pglinks = ['', '/zapret2/zapret2.php', '@self'];
$shortcut_section = 'zapret2';

include('head.inc');
zapret2_display_tabs('learned');

if (!empty($input_errors)) {
    print_input_errors($input_errors);
}
if ($learned_cleared) {
    print_info_box(gettext('Learned strategies cleared. Zapret2 restarted and will learn again.'), 'success');
}

$learned = zapret2_read_learned();
$learn_on = ($pconfig['profile'] ?? '') === 'fs_orch';
$confirm = json_encode(gettext('Forget every learned site and restart Zapret2?'));
?>

<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= gettext('Learned strategies') ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted" style="margin-bottom:12px">
            <?= gettext('The Orchestrator profile stores the strategy it settled on for each site or IP address. The list is kept across a restart. Clearing it forgets every entry and restarts Zapret2, so learning starts from the first strategy again.') ?>
            <a href="/zapret2/zapret2_log.php?filter=zapret2-learn"><?= gettext('Learning lines are in the log.') ?></a>
        </p>
        <?php if (!$learn_on): ?>
            <p><em><?= gettext('Learning runs only while the Orchestrator profile is selected.') ?></em></p>
        <?php endif; ?>
        <?php if ($learned === []): ?>
            <p><em><?= gettext('Nothing learned yet. A site or an IP address is saved after the configured number of clean connections (client ACK of server data, or enough outbound UDP). Open a few sites, then check the log for pass/saved lines.') ?></em></p>
        <?php else: ?>
            <table class="table table-striped table-condensed" style="margin-bottom:12px">
                <thead>
                    <tr>
                        <th><?= gettext('Site') ?></th>
                        <th><?= gettext('Traffic') ?></th>
                        <th><?= gettext('Strategy') ?></th>
                    </tr>
                </thead>
                <tbody>
                <?php foreach ($learned as $row): ?>
                    <tr>
                        <td><code><?= htmlspecialchars($row['host']) ?></code></td>
                        <td><?= htmlspecialchars(zapret2_learned_channel($row['askey'])) ?></td>
                        <?php
                        $brief = zapret2_orch_strategy_brief($row['askey'], $row['strategy']);
                        if ($brief === '') {
                            $brief = zapret2_learned_strategy_name($row['askey'], $row['strategy']);
                        }
                        ?>
                        <td><?= htmlspecialchars((string) $row['strategy'] . ' — ' . $brief) ?></td>
                    </tr>
                <?php endforeach; ?>
                </tbody>
            </table>
            <form method="post" id="clear-learned">
                <input type="hidden" name="act" value="clear_learned">
                <button type="submit" class="btn btn-danger" onclick="return confirm(<?= htmlspecialchars($confirm, ENT_QUOTES) ?>)">
                    <i class="fa fa-eraser icon-embed-btn"></i>
                    <?= gettext('Clear learning') ?>
                </button>
            </form>
            <script type="text/javascript">
            //<![CDATA[
            document.getElementById('clear-learned').addEventListener('submit', function() {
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
