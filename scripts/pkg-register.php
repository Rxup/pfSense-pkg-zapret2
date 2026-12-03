<?php
/*
 * Menu registration for pkg add / pkg delete.
 *   php pkg-register.php
 *   php pkg-register.php --remove
 */

require_once('/etc/inc/globals.inc');
require_once('/etc/inc/config.inc');
require_once('/etc/inc/functions.inc');

global $config;

$remove = in_array('--remove', $argv ?? [], true);

if (!is_array($config['installedpackages'] ?? null)) {
    $config['installedpackages'] = [];
}
if (!is_array($config['installedpackages']['menu'] ?? null)) {
    $config['installedpackages']['menu'] = [];
}

if ($remove) {
    if (is_file('/usr/local/pkg/zapret2/includes/zapret2.inc')) {
        require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');
        if (function_exists('zapret2_deinstall')) {
            zapret2_deinstall();
        }
    }
    $config['installedpackages']['menu'] = array_values(array_filter(
        $config['installedpackages']['menu'],
        static function ($entry): bool {
            $name = $entry['name'] ?? '';
            return $name !== 'Zapret2' && $name !== 'Telegram Proxy';
        }
    ));
    unset($config['installedpackages']['zapret2']);
    write_config('Zapret2: package removed');
    echo "Zapret2 package removed from config\n";
    exit(0);
}

$menus = [
    ['Zapret2', 'Configure Zapret2 DPI bypass', '/zapret2/zapret2.php'],
    ['Telegram Proxy', 'Local MTProxy for Telegram', '/zapret2/zapret2_tgproxy.php'],
];
foreach ($menus as [$name, $tip, $url]) {
    $found = false;
    foreach ($config['installedpackages']['menu'] as $entry) {
        if (($entry['name'] ?? '') === $name) {
            $found = true;
            break;
        }
    }
    if (!$found) {
        $config['installedpackages']['menu'][] = [
            'name'        => $name,
            'tooltiptext' => $tip,
            'section'     => 'Services',
            'url'         => $url,
        ];
        echo "Menu registered: {$name}\n";
    }
}
write_config('Zapret2: package installed');

require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');
zapret2_install();
echo "Zapret2 install hook done\n";
