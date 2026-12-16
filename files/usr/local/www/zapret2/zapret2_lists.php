<?php
/*
 * zapret2_lists.php — edit the host lists dvtws2 reads
 */

##|+PRIV
##|*IDENT=page-services-zapret2-lists
##|*NAME=Services: Zapret2: Lists
##|*DESCR=Allow access to the Zapret2 host list editor.
##|*MATCH=zapret2_lists.php*
##|-PRIV

require_once('functions.inc');
require_once('guiconfig.inc');
require_once('/usr/local/pkg/zapret2/includes/zapret2.inc');

$catalog = zapret2_list_catalog();
$listId = (string) ($_POST['list'] ?? $_GET['list'] ?? 'exclude');
if (!isset($catalog[$listId])) {
    $listId = 'exclude';
}
$meta = $catalog[$listId];

$input_errors = [];
$action_message = '';
$action_ok = false;

if ($_SERVER['REQUEST_METHOD'] === 'POST') {
    $act = (string) ($_POST['act'] ?? '');
    if ($act === 'save') {
        $result = zapret2_list_save_text($listId, (string) ($_POST['body'] ?? ''));
    } elseif ($act === 'save-user') {
        $result = zapret2_list_save_user($listId, (string) ($_POST['user_body'] ?? ''));
    } elseif ($act === 'add') {
        $result = zapret2_list_add($listId, (string) ($_POST['names'] ?? ''));
    } elseif ($act === 'remove') {
        $result = zapret2_list_remove($listId, (string) ($_POST['name'] ?? ''));
    } elseif ($act === 'clear') {
        $result = zapret2_list_clear($listId);
    } elseif ($act === 'restore') {
        $result = zapret2_list_restore($listId);
    } elseif ($act === 'schedule') {
        $every = (int) ($_POST['every'] ?? 0);
        $result = zapret2_list_save_schedule(
            (string) ($_POST['url'] ?? ''),
            $every,
            !empty($_POST['lock'])
        );
    } elseif ($act === 'update') {
        $result = zapret2_list_refresh_exclude(true);
    } elseif ($act === 'profile') {
        $profileId = (string) ($_POST['profile_id'] ?? $listId);
        $result = zapret2_list_save_profile($profileId, (string) ($_POST['profile'] ?? ''));
    } else {
        $result = ['ok' => false, 'message' => gettext('Unknown action.')];
    }
    if (!empty($result['ok'])) {
        $action_ok = true;
        $action_message = (string) ($result['message'] ?? '');
    } else {
        $input_errors[] = (string) ($result['message'] ?? gettext('The list was not changed.'));
    }
}

$body = zapret2_list_read($listId);
$parsed = zapret2_list_parse($body);
$huge = strlen($body) > 262144;
$userFile = zapret2_list_user_file($listId);
$userBody = $userFile !== '' ? zapret2_list_read_file($userFile) : '';
$userParsed = zapret2_list_parse($userBody);
$query = trim((string) ($_GET['q'] ?? ''));
if (strlen($query) > 300) {
    $query = substr($query, 0, 300);
}
$foundMain = $query !== '' ? zapret2_list_find($parsed['domains'], $query) : null;
$foundUser = ($query !== '' && $userFile !== '') ? zapret2_list_find($userParsed['domains'], $query) : null;
$schedule = zapret2_list_update_settings();
$updatedAt = is_file(ZAPRET2_LIST_STAMP) ? (int) filemtime(ZAPRET2_LIST_STAMP) : 0;
$self = '/zapret2/zapret2_lists.php?list=' . rawurlencode($listId);

$pgtitle = [gettext('Services'), gettext('Zapret2'), gettext('Lists')];
$pglinks = ['', '/zapret2/zapret2.php', '@self'];
$shortcut_section = 'zapret2';

include('head.inc');
zapret2_display_tabs('lists');

if (!empty($input_errors)) {
    print_input_errors($input_errors);
}
if ($action_ok && $action_message !== '') {
    print_info_box($action_message, 'success');
}
?>

<ul class="nav nav-tabs" style="margin-bottom:15px">
<?php foreach ($catalog as $id => $item): ?>
    <li class="<?= $id === $listId ? 'active' : '' ?>">
        <a href="/zapret2/zapret2_lists.php?list=<?= htmlspecialchars($id) ?>"><?= htmlspecialchars(gettext($item['title'])) ?></a>
    </li>
<?php endforeach; ?>
</ul>

<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= gettext('Profile for each list') ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted"><?= gettext('Exclusions are passed through and have no profile. Each list shows the profile the Orchestrator runs for those names. Other traffic is every name that is not on a list.') ?></p>
        <table class="table table-striped table-condensed" style="margin-bottom:15px">
            <thead>
                <tr>
                    <th><?= gettext('List') ?></th>
                    <th><?= gettext('Running profile') ?></th>
                </tr>
            </thead>
            <tbody>
                <tr>
                    <td><?= htmlspecialchars(gettext($catalog['exclude']['title'])) ?></td>
                    <td><?= gettext('Passed through') ?></td>
                </tr>
                <?php foreach (zapret2_list_profile_ids() as $profileList): ?>
                <tr>
                    <td><a href="/zapret2/zapret2_lists.php?list=<?= htmlspecialchars($profileList) ?>"><?= htmlspecialchars(gettext($catalog[$profileList]['title'])) ?></a></td>
                    <td><?= htmlspecialchars(zapret2_list_running_text($profileList)) ?></td>
                </tr>
                <?php endforeach; ?>
                <tr>
                    <td><?= gettext('Other traffic') ?></td>
                    <td><?= htmlspecialchars(zapret2_list_running_text('other')) ?></td>
                </tr>
            </tbody>
        </table>
        <?php
            $otherOptions = zapret2_list_other_options();
            $otherChoice = zapret2_list_profile_effective('other');
        ?>
        <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post" style="margin-bottom:0">
            <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
            <input type="hidden" name="act" value="profile">
            <input type="hidden" name="profile_id" value="other">
            <label for="other_profile"><?= gettext('Other traffic') ?></label>
            <p class="text-muted"><?= gettext('Orchestrator learns a strategy, as it does now. A chosen profile pins TLS for these names. Passed through leaves them alone. HTTP and QUIC follow that choice: they keep rotating only while Orchestrator is selected, and are passed through otherwise. Discord voice keeps rotating. A list profile still wins for names on that list. Until the name is known, the Orchestrator handles the connection, so a listed name is not caught by this setting.') ?></p>
            <div>
                <select name="profile" id="other_profile" class="form-control" style="max-width:520px;display:inline-block">
                    <?php foreach ($otherOptions as $value => $label): ?>
                        <option value="<?= htmlspecialchars($value) ?>" <?= $value === $otherChoice ? 'selected' : '' ?>><?= htmlspecialchars($label) ?></option>
                    <?php endforeach; ?>
                </select>
                <button type="submit" class="btn btn-primary" style="margin-left:6px"><?= gettext('Save profile') ?></button>
            </div>
        </form>
    </div>
</div>

<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= htmlspecialchars(gettext($meta['title'])) ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted" style="margin-bottom:12px"><?= htmlspecialchars(gettext($meta['help'])) ?></p>
        <?php if ($listId !== 'exclude'):
            $profileOptions = zapret2_list_profile_options();
            $profileChoice = zapret2_list_profile_effective($listId);
        ?>
        <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post" style="margin-bottom:15px">
            <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
            <input type="hidden" name="act" value="profile">
            <label for="profile"><?= gettext('Profile') ?></label>
            <div>
                <select name="profile" id="profile" class="form-control" style="max-width:520px;display:inline-block">
                    <?php foreach ($profileOptions as $value => $label): ?>
                        <option value="<?= htmlspecialchars($value) ?>" <?= $value === $profileChoice ? 'selected' : '' ?>><?= htmlspecialchars($label) ?></option>
                    <?php endforeach; ?>
                </select>
                <button type="submit" class="btn btn-primary" style="margin-left:6px"><?= gettext('Save profile') ?></button>
            </div>
        </form>
        <?php endif; ?>
        <p style="margin-bottom:12px">
            <?= sprintf(gettext('%s names.'), number_format(count($parsed['domains']))) ?>
            <?php if ($userFile !== ''): ?>
                <?= sprintf(gettext('%s of your names stay when this list is replaced.'), number_format(count($userParsed['domains']))) ?>
            <?php endif; ?>
        </p>

        <form method="get" action="/zapret2/zapret2_lists.php" class="form-inline" style="margin-bottom:12px">
            <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
            <input type="text" name="q" class="form-control" style="min-width:280px" value="<?= htmlspecialchars($query) ?>" placeholder="<?= htmlspecialchars(gettext('Name to look up')) ?>">
            <button type="submit" class="btn btn-default" style="margin-left:6px"><?= gettext('Check') ?></button>
        </form>
        <?php if ($foundMain !== null): ?>
            <?php
            $hitUser = $foundUser !== null && ($foundUser['exact'] !== '' || $foundUser['parent'] !== '');
            $hitMain = $foundMain['exact'] !== '' || $foundMain['parent'] !== '';
            $exact = ($foundUser['exact'] ?? '') !== '' ? $foundUser['exact'] : $foundMain['exact'];
            $parent = '';
            if ($exact === '') {
                $parent = ($foundUser['parent'] ?? '') !== '' ? $foundUser['parent'] : $foundMain['parent'];
            }
            ?>
            <p>
                <?php if (!$foundMain['valid']): ?>
                    <?= gettext('That is not a domain or an address.') ?>
                <?php elseif ($exact !== '' && $hitUser): ?>
                    <code><?= htmlspecialchars($exact) ?></code> <?= gettext('is in your names.') ?>
                <?php elseif ($exact !== ''): ?>
                    <code><?= htmlspecialchars($exact) ?></code> <?= gettext('is in the list.') ?>
                <?php elseif ($parent !== '' && $hitUser && ($foundUser['parent'] ?? '') === $parent): ?>
                    <?= gettext('Covered by') ?> <code><?= htmlspecialchars($parent) ?></code> <?= gettext('in your names.') ?>
                <?php elseif ($parent !== ''): ?>
                    <?= gettext('Covered by') ?> <code><?= htmlspecialchars($parent) ?></code>.
                <?php else: ?>
                    <code><?= htmlspecialchars(zapret2_list_token($query)) ?></code> <?= gettext('is not in the list.') ?>
                <?php endif; ?>
            </p>
            <?php
            $removeName = $exact !== '' ? $exact : $parent;
            if ($foundMain['valid'] && ($hitUser || $hitMain) && $removeName !== ''):
            ?>
            <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post" style="margin-bottom:15px">
                <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
                <input type="hidden" name="act" value="remove">
                <input type="hidden" name="name" value="<?= htmlspecialchars($removeName) ?>">
                <button type="submit" class="btn btn-warning btn-sm">
                    <?= htmlspecialchars(sprintf(gettext('Remove %s'), $removeName)) ?>
                </button>
            </form>
            <?php endif; ?>
        <?php endif; ?>

        <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post" style="margin-bottom:15px">
            <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
            <input type="hidden" name="act" value="add">
            <label for="names"><?= gettext('Add names') ?></label>
            <textarea name="names" id="names" class="form-control" rows="4" style="font-family:monospace;margin:6px 0" placeholder="<?= htmlspecialchars(gettext("One name per line. example.com covers its subdomains. A pasted link is reduced to the name.")) ?>"></textarea>
            <button type="submit" class="btn btn-primary"><?= gettext('Add') ?></button>
            <?php if ($userFile !== ''): ?>
                <span class="text-muted" style="margin-left:8px"><?= gettext('Names added here stay when this list is downloaded or restored.') ?></span>
            <?php endif; ?>
        </form>

        <?php if ($userFile !== ''): ?>
        <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post" style="margin-bottom:15px">
            <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
            <input type="hidden" name="act" value="save-user">
            <label for="user_body"><?= gettext('Your names') ?></label>
            <textarea name="user_body" id="user_body" class="form-control" rows="6" style="font-family:monospace;margin:6px 0"><?= htmlspecialchars($userBody) ?></textarea>
            <button type="submit" class="btn btn-primary"><?= gettext('Save your names') ?></button>
            <span class="text-muted" style="margin-left:8px"><?= htmlspecialchars($userFile) ?></span>
        </form>
        <?php endif; ?>

        <?php if ($huge): ?>
            <p><?= gettext('This list is too large to edit as a whole. Add names above, or remove one with Check.') ?></p>
        <?php else: ?>
            <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post">
                <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
                <input type="hidden" name="act" value="save">
                <label for="body"><?= gettext(!empty($meta['update']) ? 'Downloaded list' : 'Whole list') ?></label>
                <textarea name="body" id="body" class="form-control" rows="16" style="font-family:monospace;margin:6px 0"><?= htmlspecialchars($body) ?></textarea>
                <button type="submit" class="btn btn-primary"><?= gettext('Save') ?></button>
            </form>
        <?php endif; ?>

        <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post" style="display:inline-block;margin-top:12px" id="clear-list">
            <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
            <input type="hidden" name="act" value="clear">
            <button type="submit" class="btn btn-danger"><?= gettext('Clear list') ?></button>
        </form>
        <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post" style="display:inline-block;margin:12px 0 0 6px" id="restore-list">
            <input type="hidden" name="list" value="<?= htmlspecialchars($listId) ?>">
            <input type="hidden" name="act" value="restore">
            <button type="submit" class="btn btn-default"><?= gettext('Restore bundled list') ?></button>
        </form>
    </div>
</div>

<?php if (!empty($meta['update'])): ?>
<div class="panel panel-default">
    <div class="panel-heading">
        <h2 class="panel-title"><?= gettext('Download exclusions') ?></h2>
    </div>
    <div class="panel-body" style="padding:15px 20px">
        <p class="text-muted">
            <?= gettext('Replace the downloaded list. Names you added stay in their own file. A name that is only in the download comes back if you delete it there. A download with fewer than 30 names is ignored. Lock the list to skip both the button and the schedule.') ?>
        </p>
        <?php if ($updatedAt > 0): ?>
            <p><?= sprintf(gettext('Last download: %s.'), date('Y-m-d H:i', $updatedAt)) ?></p>
        <?php endif; ?>
        <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post">
            <input type="hidden" name="list" value="exclude">
            <input type="hidden" name="act" value="schedule">
            <div class="form-group">
                <label for="every"><?= gettext('Schedule') ?></label>
                <select name="every" id="every" class="form-control" style="max-width:240px">
                    <option value="0" <?= $schedule['every'] === 0 ? 'selected' : '' ?>><?= gettext('Off') ?></option>
                    <option value="24" <?= $schedule['every'] === 24 ? 'selected' : '' ?>><?= gettext('Daily') ?></option>
                    <option value="168" <?= $schedule['every'] === 168 ? 'selected' : '' ?>><?= gettext('Weekly') ?></option>
                </select>
            </div>
            <div class="form-group">
                <label for="url"><?= gettext('Address') ?></label>
                <input type="text" name="url" id="url" class="form-control" value="<?= htmlspecialchars($schedule['url']) ?>">
            </div>
            <div class="checkbox">
                <label>
                    <input type="checkbox" name="lock" value="on" <?= $schedule['lock'] ? 'checked' : '' ?>>
                    <?= gettext('Lock this list') ?>
                </label>
            </div>
            <button type="submit" class="btn btn-primary"><?= gettext('Save') ?></button>
        </form>
        <form method="post" action="<?= htmlspecialchars($self) ?>" class="zapret2-post" style="margin-top:12px" id="update-list">
            <input type="hidden" name="list" value="exclude">
            <input type="hidden" name="act" value="update">
            <button type="submit" class="btn btn-default" <?= $schedule['lock'] ? 'disabled' : '' ?>><?= gettext('Download now') ?></button>
        </form>
    </div>
</div>
<?php endif; ?>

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
var clearForm = document.getElementById('clear-list');
if (clearForm) {
    clearForm.addEventListener('submit', function(event) {
        if (!confirm(<?= json_encode($userFile !== '' ? gettext('Remove every name from this list? Names you added are kept.') : gettext('Remove every name from this list?')) ?>)) {
            event.preventDefault();
        }
    });
}
var restoreForm = document.getElementById('restore-list');
if (restoreForm) {
    restoreForm.addEventListener('submit', function(event) {
        if (!confirm(<?= json_encode($userFile !== '' ? gettext('Replace this list with the bundled copy? Names you added are kept.') : gettext('Replace this list with the bundled copy?')) ?>)) {
            event.preventDefault();
        }
    });
}
var updateForm = document.getElementById('update-list');
if (updateForm) {
    updateForm.addEventListener('submit', function(event) {
        if (!confirm(<?= json_encode(gettext('Replace the exclusion list with the downloaded one? Names you added are kept.')) ?>)) {
            event.preventDefault();
        }
    });
}
//]]>
</script>

<?php
include('foot.inc');
