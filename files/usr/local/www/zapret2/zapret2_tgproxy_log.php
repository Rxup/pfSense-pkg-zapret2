<?php
/*
 * zapret2_tgproxy_log.php — Services → Telegram Proxy → Логи
 */

##|+PRIV
##|*IDENT=page-services-zapret2-tgproxy-log
##|*NAME=Services: Telegram Proxy: Log
##|*DESCR=Allow access to the Telegram Proxy log.
##|*MATCH=zapret2_tgproxy_log.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$filter = trim((string) ($_GET['filter'] ?? ''));
if (strlen($filter) > 200) {
    $filter = substr($filter, 0, 200);
}
$lines = zapret2_read_log(500, $filter, ZAPRET2_TGPROXY_LOG);
$size = is_file(ZAPRET2_TGPROXY_LOG) ? (int) filesize(ZAPRET2_TGPROXY_LOG) : 0;

$pgtitle = [gettext('Services'), 'Telegram Proxy', 'Логи'];
$pglinks = ['', '/zapret2/zapret2_tgproxy.php', '@self'];
$shortcut_section = 'tgproxy';

include('head.inc');
zapret2_tgproxy_tabs('log');
?>

<div class="panel panel-default">
    <div class="panel-heading"><h2 class="panel-title">Логи</h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <form method="get" class="form-inline" style="margin-bottom:12px">
            <input type="text" name="filter" class="form-control" style="min-width:280px" value="<?= htmlspecialchars($filter) ?>" placeholder="Текст">
            <button type="submit" class="btn btn-primary" style="margin-left:6px"><i class="fa fa-filter icon-embed-btn"></i> Фильтр</button>
            <a class="btn btn-default" style="margin-left:6px" href="/zapret2/zapret2_tgproxy_log.php">Обновить</a>
        </form>
        <p class="text-muted" style="margin-bottom:8px">
            <?= htmlspecialchars(ZAPRET2_TGPROXY_LOG) ?>, <?= number_format($size) ?> байт.
            Последние 500 подходящих строк, новые внизу.
            Файл режется сам, когда становится больше 1 МБ. Рядом хранится до пяти сжатых предыдущих частей.
        </p>
        <?php if ($lines === []): ?>
            <p style="margin-bottom:0"><em>Пока пусто.</em></p>
        <?php else: ?>
            <pre id="tgproxy-log" style="max-height:640px;overflow-y:auto;font-size:12px;padding:8px 12px;margin-bottom:0"><?php
            foreach ($lines as $line) {
                echo htmlspecialchars($line) . "\n";
            }
            ?></pre>
            <script type="text/javascript">
            //<![CDATA[
            var box = document.getElementById('tgproxy-log');
            if (box) { box.scrollTop = box.scrollHeight; }
            //]]>
            </script>
        <?php endif; ?>
    </div>
</div>

<?php
include('foot.inc');
