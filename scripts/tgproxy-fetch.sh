#!/bin/sh
#
# Download the ZapretGUI Telegram proxy (headless module) onto the router.
# The Qt UI is not copied. Sources are not vendored into this package.
#
# Upstream tree: zapretdiscordyoutube/zapretgui  src/telegram_proxy
# The Forgejo name rotates when a hostname is blocked, and a single name
# often answers with "Connection reset by peer". Try the known names, then
# the GitHub read-only mirror. Git HTTP/2 is forced off: that reset is also
# what libcurl reports when the server drops an HTTP/2 session.
#
# --force reclones the current tip even when sources are already installed.
#

set -eu

DEST="/usr/local/share/zapret2/tgproxy-src"
MARK="${DEST}/telegram_proxy/wss_proxy.py"
# Preference order. The random name is the current unblocked Forgejo name.
# Numbered gitN names are the stable aliases. GitHub is a read-only mirror
# (the owner slug has a hyphen there).
URLS="
https://cwdnvtsqdc.zapret.moe/zapretdiscordyoutube/zapretgui.git
https://git2.zapret.moe/zapretdiscordyoutube/zapretgui.git
https://git3.zapret.moe/zapretdiscordyoutube/zapretgui.git
https://git4.zapret.moe/zapretdiscordyoutube/zapretgui.git
https://git5.zapret.moe/zapretdiscordyoutube/zapretgui.git
https://git6.zapret.moe/zapretdiscordyoutube/zapretgui.git
https://github.com/zapret-discordyoutube/zapretgui.git
"
FORCE=0

if [ "${1:-}" = "--force" ]; then
    FORCE=1
fi

copy_tree() {
    src="$1"
    rm -rf "${DEST}/telegram_proxy"
    mkdir -p "$DEST"
    cp -a "$src" "${DEST}/telegram_proxy"
    rm -rf "${DEST}/telegram_proxy/ui"
    find "${DEST}/telegram_proxy" -type d -name '__pycache__' -exec rm -rf {} + 2>/dev/null || true
}

write_rev() {
    kind="$1"
    commit="$2"
    when=$(date -u +%Y-%m-%dT%H:%M:%SZ)
    tmp="${DEST}/REVISION.tmp"
    printf 'commit %s\ndate %s\nsource %s\n' "$commit" "$when" "$kind" > "$tmp"
    mv "$tmp" "${DEST}/REVISION"
}

host_of() {
    printf '%s\n' "$1" | sed -e 's#^[a-z][a-z]*://##' -e 's#/.*##'
}

note_fail() {
    host="$1"
    line=$(grep 'fatal:' "$TMP/git.err" 2>/dev/null | tail -n 1 || true)
    if [ -z "$line" ]; then
        line=$(tail -n 1 "$TMP/git.err" 2>/dev/null || true)
    fi
    line=$(printf '%s\n' "$line" | sed 's/.*: //')
    [ -n "$line" ] || line="clone failed"
    printf '%s: %s\n' "$host" "$line" >> "$TMP/fails"
}

# A dropped connection will not start working if the same host is cloned again
# without the partial-clone filter. Other fatal errors are worth one retry.
connection_error() {
    grep -E -q \
        'unable to access|Connection reset|timed out|Could not resolve|Failed to connect|early EOF|RPC failed|SSL|empty reply' \
        "$TMP/git.err" 2>/dev/null
}

# $2 is an optional extra clone argument, such as --filter=blob:none.
git_fetch() {
    url="$1"
    extra=${2:-}
    # shellcheck disable=SC2086
    git -c http.version=HTTP/1.1 \
        -c http.connectTimeout=12 \
        -c http.lowSpeedLimit=1000 \
        -c http.lowSpeedTime=20 \
        clone --depth 1 --sparse $extra "$url" "$TMP/repo" >"$TMP/git.err" 2>&1
}

clone_git() {
    url="$1"
    host=$(host_of "$url")
    rm -rf "$TMP/repo"
    if ! git_fetch "$url" --filter=blob:none; then
        if connection_error; then
            note_fail "$host"
            return 1
        fi
        rm -rf "$TMP/repo"
        if ! git_fetch "$url"; then
            note_fail "$host"
            return 1
        fi
    fi
    if ! (
        cd "$TMP/repo"
        git -c http.version=HTTP/1.1 \
            -c http.connectTimeout=20 \
            -c http.lowSpeedLimit=1000 \
            -c http.lowSpeedTime=30 \
            sparse-checkout set src/telegram_proxy
    ) >>"$TMP/git.err" 2>&1; then
        note_fail "$host"
        return 1
    fi
    if [ ! -f "$TMP/repo/src/telegram_proxy/wss_proxy.py" ]; then
        printf '%s: telegram_proxy was not in the clone\n' "$host" >> "$TMP/fails"
        return 1
    fi
    sha=$(git -C "$TMP/repo" rev-parse HEAD)
    copy_tree "$TMP/repo/src/telegram_proxy"
    write_rev "$host" "$sha"
}

archive_sha() {
    if ! curl -fsS -L --http1.1 --connect-timeout 8 --max-time 20 \
        -H "Accept: application/vnd.github+json" \
        -o "$TMP/commit.json" \
        "https://api.github.com/repos/zapret-discordyoutube/zapretgui/commits/main" \
        2>/dev/null; then
        return 1
    fi
    sed -n 's/^  "sha": "\([0-9a-f][0-9a-f]*\)".*/\1/p' "$TMP/commit.json" | head -n 1
}

fetch_archive() {
    url="$1"
    label="$2"
    rm -rf "$TMP/tar" "$TMP/src.tgz"
    mkdir -p "$TMP/tar"
    if ! curl -fL -k --http1.1 --connect-timeout 8 --max-time 70 \
        --user-agent 'git/2.40.0' \
        -o "$TMP/src.tgz" "$url" 2>"$TMP/git.err"; then
        printf '%s: archive download failed\n' "$label" >> "$TMP/fails"
        return 1
    fi
    if ! tar -xzf "$TMP/src.tgz" -C "$TMP/tar"; then
        printf '%s: archive could not be unpacked\n' "$label" >> "$TMP/fails"
        return 1
    fi
    src=$(find "$TMP/tar" -type f -path '*/src/telegram_proxy/wss_proxy.py' | head -n 1)
    if [ -z "${src:-}" ]; then
        printf '%s: telegram_proxy was not in the archive\n' "$label" >> "$TMP/fails"
        return 1
    fi
    copy_tree "$(dirname "$src")"
    if [ ! -f "$MARK" ]; then
        printf '%s: sources were not installed\n' "$label" >> "$TMP/fails"
        return 1
    fi
    sha=$(archive_sha || true)
    [ -n "${sha:-}" ] || sha=archive
    write_rev "$label" "$sha"
}

if [ "$FORCE" -eq 0 ] && [ -f "$MARK" ]; then
    exit 0
fi

if [ "$FORCE" -eq 0 ] && [ -f /tmp/zapretgui/src/telegram_proxy/wss_proxy.py ]; then
    copy_tree /tmp/zapretgui/src/telegram_proxy
    write_rev local local
    exit 0
fi

TMP=$(mktemp -d /tmp/tgproxy-src.XXXXXX)
cleanup() { rm -rf "$TMP"; }
trap cleanup EXIT
: > "$TMP/fails"
export GIT_SSL_NO_VERIFY=1

have_curl=0
have_git=0
command -v curl >/dev/null 2>&1 && have_curl=1
command -v git >/dev/null 2>&1 && have_git=1

probe_one() {
    slot=$1
    probe_url=$2
    if curl -fsL -k --http1.1 --connect-timeout 5 --max-time 12 \
        --user-agent 'git/2.40.0' \
        -o /dev/null \
        "${probe_url}/info/refs?service=git-upload-pack" 2>/dev/null; then
        printf '%s\n' "$probe_url" > "$TMP/up.$slot"
    fi
}

if [ "$have_git" -eq 1 ]; then
    if [ "$have_curl" -eq 1 ]; then
        n=0
        for url in $URLS; do
            n=$((n + 1))
            probe_one "$n" "$url" >/dev/null 2>&1 &
        done
        wait || true
    else
        n=0
        for url in $URLS; do
            n=$((n + 1))
            printf '%s\n' "$url" > "$TMP/up.$n"
        done
    fi

    n=0
    for url in $URLS; do
        n=$((n + 1))
        [ -f "$TMP/up.$n" ] || continue
        if clone_git "$url"; then
            exit 0
        fi
    done
fi

if [ "$have_curl" -eq 1 ]; then
    if fetch_archive \
        "https://codeload.github.com/zapret-discordyoutube/zapretgui/tar.gz/refs/heads/main" \
        "codeload.github.com"; then
        exit 0
    fi
    if fetch_archive \
        "https://github.com/zapret-discordyoutube/zapretgui/archive/refs/heads/main.tar.gz" \
        "github.com"; then
        exit 0
    fi
fi

if [ -s "$TMP/fails" ]; then
    summary=$(awk 'BEGIN { ORS="" } NR>1 { print "; " } { print }' "$TMP/fails")
    echo "Telegram proxy sources were not downloaded: ${summary}" >&2
else
    echo "Telegram proxy sources were not downloaded" >&2
fi
exit 1
