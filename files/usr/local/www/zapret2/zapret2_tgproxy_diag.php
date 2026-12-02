<?php
/*
 * zapret2_tgproxy_diag.php — Services → Telegram Proxy → Диагностика
 */

##|+PRIV
##|*IDENT=page-services-zapret2-tgproxy-diag
##|*NAME=Services: Telegram Proxy: Diagnostics
##|*DESCR=Allow access to the Telegram Proxy diagnostics.
##|*MATCH=zapret2_tgproxy_diag.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$report = [];
if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    set_time_limit(60);
    $report = zapret2_tgproxy_diagnose();
}
$tg = zapret2_tgproxy_info();

$pgtitle = [gettext('Services'), 'Telegram Proxy', 'Диагностика'];
$pglinks = ['', '/zapret2/zapret2_tgproxy.php', '@self'];
$shortcut_section = 'tgproxy';

include('head.inc');
zapret2_tgproxy_tabs('diag');

$badge = $tg['running']
    ? '<span class="badge bg-success">Работает</span>'
    : '<span class="badge bg-secondary">Остановлен</span>';
?>

<div class="panel panel-default">
    <div class="panel-heading"><h2 class="panel-title">Диагностика</h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <p><?= $badge ?> <?= htmlspecialchars($tg['host']) ?>:<?= (int) $tg['port'] ?></p>
        <p class="text-muted">Проверяет, слушает ли прокси локальный порт и отвечают ли адреса датацентров Telegram по TCP 443. Это не полная проверка WSS из Windows-приложения: та завязана на сам клиент Windows.</p>
        <form method="post">
            <button type="submit" class="btn btn-primary" name="act" value="run"><i class="fa fa-stethoscope icon-embed-btn"></i> Запустить диагностику</button>
        </form>
        <?php if ($report !== []): ?>
            <pre style="margin:15px 0 0;white-space:pre-wrap;font-size:12px"><?= htmlspecialchars(implode("\n", $report)) ?></pre>
        <?php endif; ?>
    </div>
</div>

<?php
include('foot.inc');
