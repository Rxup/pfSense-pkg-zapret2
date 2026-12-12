<?php
/*
 * zapret2_diag.php — why one name is or is not rewritten
 */

##|+PRIV
##|*IDENT=page-services-zapret2-diag
##|*NAME=Services: Zapret2: Diagnose
##|*DESCR=Allow access to the Zapret2 domain diagnosis page.
##|*MATCH=zapret2_diag.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$host = trim((string) ($_POST['host'] ?? ''));
if (strlen($host) > 300) {
    $host = substr($host, 0, 300);
}
$report = null;
if ($_SERVER['REQUEST_METHOD'] === 'POST' && $host !== '') {
    set_time_limit(30);
    $report = zapret2_domain_diagnose($host);
    if (($report['host'] ?? '') !== '') {
        $host = $report['host'];
    }
}

$pgtitle = [gettext('Services'), gettext('Zapret2'), gettext('Diagnose')];
$pglinks = ['', '/zapret2/zapret2.php', '@self'];
$shortcut_section = 'zapret2';

include('head.inc');
zapret2_display_tabs('diag');

$panels = [
    'danger'  => 'panel-danger',
    'warning' => 'panel-warning',
    'success' => 'panel-success',
    'info'    => 'panel-info',
];
$panel = $panels[$report['level'] ?? ''] ?? 'panel-default';
?>

<div class="panel panel-default">
    <div class="panel-heading"><h2 class="panel-title"><?= gettext('Diagnose a name') ?></h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted"><?= gettext('Enter a site name. The page says which strategy applies, and then requests https from the firewall itself. That request is diverted like LAN traffic and can take about eight seconds.') ?></p>
        <form method="post" action="/zapret2/zapret2_diag.php" class="form-inline">
            <input type="text" name="host" class="form-control" style="min-width:320px" value="<?= htmlspecialchars($host) ?>" placeholder="video.example.com" autofocus>
            <button type="submit" class="btn btn-primary" style="margin-left:6px">
                <i class="fa fa-stethoscope icon-embed-btn"></i>
                <?= gettext('Check') ?>
            </button>
        </form>
    </div>
</div>

<?php if (is_array($report)): ?>
<div class="panel <?= htmlspecialchars($panel) ?>">
    <div class="panel-heading"><h2 class="panel-title"><?= htmlspecialchars($report['host'] !== '' ? $report['host'] : gettext('Result')) ?></h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <p style="font-size:15px"><?= htmlspecialchars($report['summary']) ?></p>
        <?php if ($report['lines'] !== []): ?>
            <ul style="margin-bottom:0">
                <?php foreach ($report['lines'] as $line): ?>
                    <li><?= htmlspecialchars($line) ?></li>
                <?php endforeach; ?>
            </ul>
        <?php endif; ?>
        <?php if ($report['host'] !== ''): ?>
            <p style="margin:12px 0 0">
                <a href="/zapret2/zapret2_lists.php?list=video&amp;q=<?= rawurlencode($report['host']) ?>"><?= gettext('Video CDN') ?></a>
                ·
                <a href="/zapret2/zapret2_lists.php?list=exclude&amp;q=<?= rawurlencode($report['host']) ?>"><?= gettext('Exclusions') ?></a>
            </p>
        <?php endif; ?>
    </div>
</div>
<?php endif; ?>

<?php
include('foot.inc');
