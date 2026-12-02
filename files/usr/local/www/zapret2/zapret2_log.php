<?php
/*
 * zapret2_log.php — /var/log/zapret2.log
 */

##|+PRIV
##|*IDENT=page-services-zapret2-log
##|*NAME=Services: Zapret2: Log
##|*DESCR=Allow access to the Zapret2 log page.
##|*MATCH=zapret2_log.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$filter = trim((string) ($_GET['filter'] ?? ''));
if (strlen($filter) > 200) {
    $filter = substr($filter, 0, 200);
}
$lines = zapret2_read_log(500, $filter);
$size = is_file(ZAPRET2_LOG_FILE) ? (int) filesize(ZAPRET2_LOG_FILE) : 0;

$pgtitle = [gettext('Services'), gettext('Zapret2'), gettext('Log')];
$pglinks = ['', '/zapret2/zapret2.php', '@self'];
$shortcut_section = 'zapret2';

include('head.inc');
zapret2_display_tabs('log');
?>

<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= gettext('Log') ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <form method="get" class="form-inline" style="margin-bottom:12px">
            <input type="text" name="filter" class="form-control" style="min-width:280px" value="<?= htmlspecialchars($filter) ?>" placeholder="<?= htmlspecialchars(gettext('Text to find')) ?>">
            <button type="submit" class="btn btn-primary" style="margin-left:6px">
                <i class="fa fa-filter icon-embed-btn"></i>
                <?= gettext('Filter') ?>
            </button>
            <a class="btn btn-default" style="margin-left:6px" href="/zapret2/zapret2_log.php?filter=zapret2-learn"><?= gettext('Learning only') ?></a>
            <a class="btn btn-default" style="margin-left:6px" href="/zapret2/zapret2_log.php"><?= gettext('Refresh') ?></a>
        </form>
        <p class="text-muted" style="margin-bottom:8px">
            <?= htmlspecialchars(ZAPRET2_LOG_FILE) ?>,
            <?= number_format($size) ?> <?= gettext('bytes') ?>.
            <?= gettext('Last 500 matching lines. The newest line is at the bottom.') ?>
            <?= gettext('The file is cut after 1 MB. Up to five compressed older parts are kept beside it.') ?>
        </p>
        <?php if ($lines === []): ?>
            <p style="margin-bottom:0"><em><?= gettext('Nothing to show.') ?></em></p>
        <?php else: ?>
            <pre id="zapret2-log" style="max-height:640px;overflow-y:auto;font-size:12px;padding:8px 12px;margin-bottom:0"><?php
            foreach ($lines as $line) {
                echo htmlspecialchars($line) . "\n";
            }
            ?></pre>
            <script type="text/javascript">
            //<![CDATA[
            var box = document.getElementById('zapret2-log');
            if (box) { box.scrollTop = box.scrollHeight; }
            //]]>
            </script>
        <?php endif; ?>
    </div>
</div>

<?php
include('foot.inc');
