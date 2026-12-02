<?php
/*
 * zapret2_tgproxy.php — Services → Telegram Proxy → Настройки
 */

##|+PRIV
##|*IDENT=page-services-zapret2-tgproxy
##|*NAME=Services: Telegram Proxy
##|*DESCR=Allow access to the Telegram Proxy page.
##|*MATCH=zapret2_tgproxy.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$pconfig = zapret2_get_config();
$input_errors = [];
$save_success = false;
$action_message = '';
$nginx_config = '';

if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $act = htmlspecialchars($_POST['act'] ?? '');

    if ($act === 'save' || $act === 'apply') {
        $raw_port = (int) ($_POST['tgproxy_port'] ?? ZAPRET2_TGPROXY_PORT);
        if ($raw_port < 1 || $raw_port > 65535) {
            $input_errors[] = gettext('Port must be an integer between 1 and 65535.');
        }
        if (empty($input_errors)) {
            $cfg = zapret2_tgproxy_config_from_post(zapret2_get_config());
            zapret2_save_config($cfg);
            $pconfig = $cfg;
            $save_success = true;
            if ($act === 'apply') {
                $ok = zapret2_tgproxy_apply();
                $action_message = $ok
                    ? 'Настройки прокси применены.'
                    : 'Прокси не применился. Смотрите вкладку Логи.';
                $pconfig = zapret2_get_config();
            }
        }
    } elseif ($act === 'newsecret') {
        $cfg = zapret2_tgproxy_config_from_post(zapret2_get_config());
        $cfg['tgproxy_secret'] = bin2hex(random_bytes(16));
        zapret2_save_config($cfg);
        $pconfig = $cfg;
        $action_message = 'Новый секрет создан. Нажмите Apply, чтобы прокси начал его использовать.';
    } elseif ($act === 'nginx') {
        $pconfig = zapret2_tgproxy_config_from_post($pconfig);
        $view = zapret2_tgproxy_view($pconfig);
        $nginx_config = zapret2_tgproxy_nginx_config($view['fake_tls_domain'], $view['port']);
    } elseif ($act === 'hosts_add' || $act === 'hosts_del') {
        $pconfig = zapret2_tgproxy_config_from_post($pconfig);
        $ok = zapret2_tgproxy_hosts_write($act === 'hosts_add');
        $action_message = !$ok
            ? 'Не удалось записать /etc/hosts.'
            : ($act === 'hosts_add'
                ? 'Записи Telegram прописаны в /etc/hosts.'
                : 'Записи Telegram убраны из /etc/hosts.');
    } elseif ($act === 'update_sources') {
        $result = zapret2_tgproxy_update_sources();
        $action_message = $result['message'];
        $pconfig = zapret2_get_config();
    } elseif (in_array($act, ['start', 'stop', 'restart'], true)) {
        $map = ['start' => 'onestart', 'stop' => 'onestop', 'restart' => 'onerestart'];
        $ok = zapret2_tgproxy_rc($map[$act]);
        $labels = [
            'start'   => 'Telegram Proxy запущен.',
            'stop'    => 'Telegram Proxy остановлен.',
            'restart' => 'Telegram Proxy перезапущен.',
        ];
        $action_message = $ok ? $labels[$act] : 'Команда не выполнилась. Смотрите вкладку Логи.';
        $pconfig = zapret2_get_config();
    }
}

$view = zapret2_tgproxy_view($pconfig);
$tg = zapret2_tgproxy_info();
$sources = zapret2_tgproxy_sources_info();
if (($_SERVER['REQUEST_METHOD'] ?? '') === 'POST' && in_array($_POST['act'] ?? '', ['nginx', 'hosts_add', 'hosts_del'], true)) {
    $phone = $view['host'] === '127.0.0.1' ? '127.0.0.1' : zapret2_lan_ipv4();
    $tg['link'] = zapret2_tgproxy_link($view, $phone);
    $tg['local_link'] = zapret2_tgproxy_link($view, '127.0.0.1');
    $tg['host'] = $view['host'];
    $tg['port'] = $view['port'];
    $tg['mode'] = $view['mode'];
}
$hosts = zapret2_tgproxy_hosts_status();

$pgtitle = [gettext('Services'), 'Telegram Proxy'];
$pglinks = ['', '@self'];
$shortcut_section = 'tgproxy';

include('head.inc');
zapret2_tgproxy_tabs('settings');

if ($input_errors) {
    print_input_errors($input_errors);
}
if ($save_success) {
    print_info_box('Настройки сохранены.', 'success');
}
if ($action_message !== '') {
    $level = str_contains($action_message, 'Не ') || str_contains($action_message, 'не ') ? 'danger' : 'info';
    print_info_box($action_message, $level);
}

$badge = $tg['running']
    ? '<span class="badge bg-success">Работает</span>'
    : '<span class="badge bg-secondary">Остановлен</span>';
?>

<div class="panel panel-default">
    <div class="panel-heading"><h2 class="panel-title">Telegram Proxy</h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <p style="margin-bottom:0"><?= $badge ?> <?= htmlspecialchars($tg['host']) ?>:<?= (int) $tg['port'] ?>,
            <?= $tg['mode'] === 'socks5' ? 'SOCKS5' : 'MTProxy' ?></p>
    </div>
</div>

<?php
$source_short = zapret2_revision_short($sources['commit']);
if (!$sources['present']) {
    $source_text = 'Код прокси ещё не скачан. Он скачается при первом запуске.';
} elseif ($sources['source'] === 'local') {
    $source_text = 'Локальная копия' . ($sources['date'] !== '' ? (', ' . $sources['date']) : '') . '.';
} elseif ($source_short !== '') {
    $source_text = $source_short . ($sources['date'] !== '' ? (' от ' . $sources['date']) : '') . '.';
} else {
    $source_text = 'Скачан, ревизия неизвестна.';
}
?>
<div class="panel panel-default">
    <div class="panel-heading"><h2 class="panel-title">Код прокси</h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <p><?= htmlspecialchars($source_text) ?></p>
        <form method="post" style="margin-bottom:0">
            <button type="submit" class="btn btn-default" name="act" value="update_sources">Обновить</button>
        </form>
        <p class="text-muted" style="margin:8px 0 0">Забирает текущую версию исходников и перезапускает прокси, если он уже работает.</p>
    </div>
</div>

<?php
$form = new Form(false);
$form->addGlobal(new Form_Input('act', null, 'hidden', 'save', ['id' => 'hidden_act']));

$section = new Form_Section('Основные настройки');
$section->addInput(new Form_Checkbox(
    'tgproxy_enabled',
    'Запуск',
    'Запускать при загрузке роутера',
    $view['enabled']
));
$section->addInput(new Form_Select(
    'tgproxy_host',
    'Адрес',
    $view['host'],
    [
        '127.0.0.1' => '127.0.0.1 — только этот роутер',
        '0.0.0.0'   => '0.0.0.0 — вся сеть',
    ]
))->setHelp('127.0.0.1 слушает только роутер. 0.0.0.0 принимает телефоны и компьютеры из домашней сети. С интернета порт закрыт правилами pfSense.');
$section->addInput(new Form_Input(
    'tgproxy_port',
    'Порт',
    'number',
    (string) $view['port']
))->setHelp('Порт MTProxy или SOCKS5. По умолчанию 1353.')
  ->setAttribute('min', '1')
  ->setAttribute('max', '65535')
  ->setAttribute('id', 'tgproxy_port');
$section->addInput(new Form_Select(
    'tgproxy_mode',
    'Режим прокси',
    $view['mode'],
    [
        'socks5'  => 'SOCKS5 — обычный прокси',
        'mtproxy' => 'MTProxy (продвинутый)',
    ]
))->setHelp('MTProxy — подключение с секретом. Его можно замаскировать под обычный сайт, если заполнен домен Fake TLS.');
$section->addInput(new Form_Input(
    'tgproxy_secret',
    'Secret MTProxy',
    'text',
    $view['secret']
))->setHelp('32 шестнадцатеричных символа. В ссылке для Telegram к нему добавляется префикс dd, а при Fake TLS — ee.')
  ->setAttribute('id', 'tgproxy_secret')
  ->setAttribute('spellcheck', 'false')
  ->setAttribute('autocomplete', 'off');
$section->addInput(new Form_Input(
    'tgproxy_fake_tls_domain',
    'Домен Fake TLS',
    'text',
    $view['fake_tls_domain']
))->setHelp('Только для своего домена с Nginx. Пустое поле оставляет обычный секрет dd.')
  ->setAttribute('placeholder', 'front.example.com');
$section->addInput(new Form_Checkbox(
    'tgproxy_proxy_protocol',
    'Proxy protocol для Nginx',
    'Включать, только если Nginx передаёт MTProxy через proxy_protocol',
    $view['proxy_protocol']
));
$form->add($section);

$section = new Form_Section('Продвинутые настройки');
$section->addInput(new Form_Checkbox(
    'tgproxy_upstream_enabled',
    'Внешний SOCKS5',
    'Использовать внешний SOCKS5 как запасной путь',
    $view['upstream_enabled']
))->setHelp('Запасной путь, если WSS и фронты Cloudflare молчат. В сборке ZapretGUI для Windows список серверов вшит; здесь указывается свой.');
$section->addInput(new Form_Select(
    'tgproxy_upstream_mode',
    'Когда использовать SOCKS5',
    $view['upstream_mode'],
    [
        'fallback' => 'Только если прямой путь молчит',
        'always'   => 'Всегда',
    ]
));
$section->addInput(new Form_Input(
    'tgproxy_upstream_host',
    'Сервер SOCKS5',
    'text',
    $view['upstream_host']
))->setAttribute('placeholder', 'proxy.example.com');
$section->addInput(new Form_Input(
    'tgproxy_upstream_port',
    'Порт SOCKS5',
    'number',
    (string) $view['upstream_port']
))->setAttribute('min', '1')->setAttribute('max', '65535');
$section->addInput(new Form_Input(
    'tgproxy_upstream_user',
    'Логин SOCKS5',
    'text',
    $view['upstream_user']
));
$section->addInput(new Form_Input(
    'tgproxy_upstream_pass',
    'Пароль SOCKS5',
    'text',
    $view['upstream_pass']
))->setAttribute('autocomplete', 'off');
$section->addInput(new Form_Checkbox(
    'tgproxy_upstream_udp',
    'Звонки через SOCKS5 UDP',
    'Экспериментально: сервер должен поддерживать UDP',
    $view['upstream_udp']
))->setHelp('Голос Telegram идёт по UDP. WSS-путь звонки не перевозит. Этот переключатель пускает их через внешний SOCKS5, только если выше включён внешний прокси и он умеет UDP.');
$section->addInput(new Form_Checkbox(
    'tgproxy_cf_enabled',
    'Cloudflare',
    'Добавить свои домены фронтов Cloudflare',
    $view['cf_enabled']
))->setHelp('Встроенные фронты используются всегда. Здесь — дополнительные домены. Если включено и список пуст, берутся встроенные домены.');
$section->addInput(new Form_Textarea(
    'tgproxy_cf_domains',
    'Домены Cloudflare',
    $view['cf_domains_text']
))->setAttribute('rows', '4')->setAttribute('placeholder', "cdn.example.com\nwww.example.net");
$section->addInput(new Form_Checkbox(
    'tgproxy_cf_worker_enabled',
    'Cloudflare Worker',
    'Ходить через свои Worker-домены',
    $view['cf_worker_enabled']
));
$section->addInput(new Form_Textarea(
    'tgproxy_cf_worker_domains',
    'Домены Worker',
    $view['cf_worker_text']
))->setAttribute('rows', '3')->setAttribute('placeholder', 'name.workers.dev');
$section->addInput(new Form_Textarea(
    'tgproxy_dc_ip',
    'DC IP',
    $view['dc_text']
))->setHelp('Необязательная замена адреса датацентра. Одна строка: номер и IP, например 4:149.154.167.91.')
  ->setAttribute('rows', '4')
  ->setAttribute('placeholder', "2:149.154.167.51\n4:149.154.167.91");
$section->addInput(new Form_Input(
    'tgproxy_pool_size',
    'Пул соединений',
    'number',
    (string) $view['pool_size']
))->setHelp('Сколько запасных WSS-соединений держать на датацентр. 0 выключает пул. Обычное значение 4.')
  ->setAttribute('min', '0')->setAttribute('max', '32');
$section->addInput(new Form_Input(
    'tgproxy_buffer_kb',
    'Буфер, КБ',
    'number',
    (string) $view['buffer_kb']
))->setHelp('Размер буфера сокета. Обычное значение 256.')
  ->setAttribute('min', '4')->setAttribute('max', '4096');
$form->add($section);
print($form);

$link = $tg['link'] !== '' ? $tg['link'] : '';
$localLink = $tg['local_link'] !== '' ? $tg['local_link'] : '';
?>

<div class="panel panel-default">
    <div class="panel-heading"><h2 class="panel-title">Подключить Telegram</h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <?php if ($link === ''): ?>
            <p>Ссылка появится после сохранения секрета MTProxy. Для SOCKS5 она есть сразу.</p>
        <?php else: ?>
            <p style="word-break:break-all"><a href="<?= htmlspecialchars($link) ?>">Открыть</a>
                <code id="tgproxy-link"><?= htmlspecialchars($view['host'] === '0.0.0.0' ? $link : $localLink) ?></code></p>
            <p class="text-muted">Телефон в той же сети Wi-Fi: <?= htmlspecialchars($tg['lan_ip']) ?>:<?= (int) $view['port'] ?>.
                <?php if ($view['host'] === '0.0.0.0'): ?>
                    Ссылка для телефона: <code><?= htmlspecialchars($link) ?></code>
                <?php else: ?>
                    Сейчас прокси слушает только 127.0.0.1, телефон к нему не подключится. Выберите адрес 0.0.0.0 и нажмите Apply.
                <?php endif; ?>
            </p>
        <?php endif; ?>
        <p class="text-muted" style="margin-bottom:0">Сообщения и медиа идут по WSS. Звонки — только если включены «Звонки через SOCKS5 UDP» и внешний SOCKS5 действительно принимает UDP.</p>
    </div>
</div>

<div class="panel panel-default">
    <div class="panel-heading"><h2 class="panel-title">Сайты Telegram в hosts</h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <p>Прописано <?= (int) $hosts['present'] ?> из <?= (int) $hosts['total'] ?>.
            Записи ведут web.telegram.org, t.me и telegram.org на <?= htmlspecialchars(ZAPRET2_TGPROXY_RELAY_IP) ?>.
            Самому прокси они не нужны. pfSense может переписать /etc/hosts при следующей настройке сети.</p>
        <button type="button" class="btn btn-default" onclick="submitAction('hosts_add')">Прописать</button>
        <button type="button" class="btn btn-default" onclick="submitAction('hosts_del')">Убрать</button>
    </div>
</div>

<?php if ($nginx_config !== ''): ?>
<div class="panel panel-default">
    <div class="panel-heading"><h2 class="panel-title">Nginx для Fake TLS</h2></div>
    <div class="panel-body" style="padding:15px 20px">
        <pre style="margin-bottom:0"><?= htmlspecialchars($nginx_config) ?></pre>
    </div>
</div>
<?php endif; ?>

<nav class="action-buttons">
    <button type="button" class="btn btn-primary" onclick="submitAction('save')"><i class="fa fa-save icon-embed-btn"></i> Сохранить</button>
    <button type="button" class="btn btn-success" onclick="submitAction('apply')"><i class="fa fa-check icon-embed-btn"></i> Apply</button>
    <button type="button" class="btn btn-info" onclick="submitAction('start')"><i class="fa fa-play icon-embed-btn"></i> Запустить</button>
    <button type="button" class="btn btn-warning" onclick="submitAction('stop')"><i class="fa fa-stop icon-embed-btn"></i> Остановить</button>
    <button type="button" class="btn btn-info" onclick="submitAction('restart')"><i class="fa fa-refresh icon-embed-btn"></i> Перезапустить</button>
    <button type="button" class="btn btn-default" onclick="submitAction('newsecret')">Создать секрет</button>
    <button type="button" class="btn btn-default" onclick="submitAction('nginx')">Nginx</button>
</nav>

<script>
function submitAction(act) {
    var el = document.getElementById('hidden_act');
    if (el) { el.value = act; }
    var frm = document.getElementById('tgproxy-form') || document.querySelector('form.form-horizontal');
    if (frm) { frm.submit(); }
}
document.addEventListener('DOMContentLoaded', function() {
    var frm = document.querySelector('form.form-horizontal');
    if (frm) { frm.id = 'tgproxy-form'; }
});
</script>

<?php
include('foot.inc');
