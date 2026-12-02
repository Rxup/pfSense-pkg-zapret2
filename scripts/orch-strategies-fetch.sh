#!/bin/sh
#
# Download the Zapret2 UI orchestrator preset and keep the lines dvtws2
# can run. Blob files named by the preset are fetched from the engine
# release and from Zapret2UI. The previous strategy file is left in place
# until the new one is complete.
#
# Upstream preset:
#   zapretgui  src/presets/builtin/winws2/Default (circular).txt
#   forge first, then the GitHub mirror when the forge connection is reset
# Blob bytes:
#   bol-van/zapret2 v0.9.5.2 files/fake/
#   Asterlike/zapret2UI Assets/flowseal/
#
# Optional test overrides: ORCH_PRESET_FILE, ORCH_BLOB_DIR, ORCH_STATE_DIR.
#

set -eu

REPO_FORGE="https://cwdnvtsqdc.zapret.moe/zapretdiscordyoutube/zapretgui.git"
REPO_GITHUB="https://github.com/zapret-discordyoutube/zapretgui.git"
RAW_FORGE="https://cwdnvtsqdc.zapret.moe/zapretdiscordyoutube/zapretgui/raw/branch/main/src/presets/builtin/winws2/Default%20(circular).txt"
RAW_GITHUB="https://raw.githubusercontent.com/zapret-discordyoutube/zapretgui/main/src/presets/builtin/winws2/Default%20(circular).txt"
PRESET_REL="src/presets/builtin/winws2/Default (circular).txt"
FAKE_URL="https://raw.githubusercontent.com/bol-van/zapret2/v0.9.5.2/files/fake"
FLOW_URL="https://raw.githubusercontent.com/Asterlike/zapret2UI/main/Assets/flowseal"
BLOB_DIR="${ORCH_BLOB_DIR:-/usr/local/etc/zapret2/blobs}"
STATE_DIR="${ORCH_STATE_DIR:-/usr/local/etc/zapret2/state}"
MAX_BLOB=65536

mkdir -p "$BLOB_DIR" "$STATE_DIR"

WORK=$(mktemp -d /tmp/orch-strategies.XXXXXX)
cleanup() { rm -rf "$WORK"; }
trap cleanup EXIT

fetch_preset() {
    if [ -n "${ORCH_PRESET_FILE:-}" ]; then
        cp "$ORCH_PRESET_FILE" "$WORK/preset.txt"
        if [ -n "${ORCH_PRESET_COMMIT:-}" ]; then
            printf '%s\n' "$ORCH_PRESET_COMMIT" > "$WORK/commit"
        else
            printf 'local\n' > "$WORK/commit"
        fi
        printf 'local\n' > "$WORK/source"
        return 0
    fi

    # A failed clone leaves $WORK/repo behind. The next attempt removes it.
    if clone_preset "$REPO_FORGE" || clone_preset "$REPO_GITHUB"; then
        cp "$WORK/repo/$PRESET_REL" "$WORK/preset.txt"
        git -C "$WORK/repo" rev-parse HEAD > "$WORK/commit"
        printf 'git\n' > "$WORK/source"
        return 0
    fi
    rm -rf "$WORK/repo"

    if curl -kfsSL --max-time 60 -o "$WORK/preset.txt" "$RAW_FORGE" \
        || curl -kfsSL --max-time 60 -o "$WORK/preset.txt" "$RAW_GITHUB"; then
        printf 'unknown\n' > "$WORK/commit"
        printf 'http\n' > "$WORK/source"
        return 0
    fi

    echo "Could not download the orchestrator preset" >&2
    return 1
}

clone_preset() {
    repo="$1"
    rm -rf "$WORK/repo"
    GIT_SSL_NO_VERIFY=1 git clone --depth 1 --filter=blob:none --sparse "$repo" "$WORK/repo" \
        && git -C "$WORK/repo" sparse-checkout set "src/presets/builtin/winws2" \
        && [ -f "$WORK/repo/$PRESET_REL" ]
}

fetch_preset

# Pass 1: blob declarations and candidate --lua-desync tokens.
# A profile that never sets strategy= is an exclude rule and is ignored.
awk '
function reset_profile() {
    l7 = ""
    tcp = ""
    udp = ""
    has = 0
    n = 0
}
function classify() {
    if (l7 ~ /discord/ || l7 ~ /stun/) return "discord"
    if (l7 ~ /quic/) return "quic"
    if (l7 ~ /http/) return "http"
    if (l7 ~ /tls/) return "tls"
    if (udp != "") return "quic"
    if (tcp ~ /^--filter-tcp=80$/) return "http"
    if (tcp != "") return "tls"
    return ""
}
function flush_profile(    ch, i) {
    if (has) {
        ch = classify()
        if (ch != "") {
            for (i = 1; i <= n; i++) {
                print "cand", ch, line[i]
            }
        }
    }
    reset_profile()
}
function blob_decl(tok,    name, rest, base) {
    sub(/^--blob=/, "", tok)
    name = tok
    sub(/:.*/, "", name)
    rest = tok
    sub(/^[^:]*:/, "", rest)
    if (name !~ /^[A-Za-z0-9_]+$/) return
    if (rest ~ /^0x[0-9A-Fa-f]+$/ && length(rest) <= 8192) {
        print "decl", name, "hex", rest
        return
    }
    base = rest
    gsub(/\\/, "/", base)
    sub(/.*\//, "", base)
    if (base !~ /^[A-Za-z0-9._-]+\.bin$/) return
    if (rest ~ /flowseal[\/\\]/) {
        print "decl", name, "flow", base
    } else if (rest ~ /(^|\/)fake[\/\\]/ || rest ~ /files\/fake/) {
        print "decl", name, "fake", base
    } else if (rest ~ /\/bin\// || rest ~ /^@bin[\/\\]/) {
        print "decl", name, "bin", base
    }
}
BEGIN { reset_profile() }
{
    sub(/\r$/, "")
    if ($0 == "--new") {
        flush_profile()
        next
    }
    nf = split($0, parts, /[[:space:]]+/)
    for (i = 1; i <= nf; i++) {
        tok = parts[i]
        if (tok ~ /^--blob=/) blob_decl(tok)
        else if (tok ~ /^--filter-l7=/) l7 = tok
        else if (tok ~ /^--filter-tcp=/) tcp = tok
        else if (tok ~ /^--filter-udp=/) udp = tok
        else if (tok ~ /^--lua-desync=/) {
            n++
            line[n] = tok
            if (tok ~ /strategy=/) has = 1
        }
    }
}
END { flush_profile() }
' "$WORK/preset.txt" > "$WORK/scan.txt"

: > "$WORK/have"
for builtin in \
    fake_default_http fake_default_tls fake_default_quic \
    tls_google quic_google tls_vk quic_vk stun stun2 tls_sferum tls_sochi
do
    printf '%s\n' "$builtin" >> "$WORK/have"
done

downloaded=0
missing_names=0

blob_ok() {
    name="$1"
    grep -Fxq "$name" "$WORK/have"
}

note_have() {
    if ! blob_ok "$1"; then
        printf '%s\n' "$1" >> "$WORK/have"
    fi
}

download_bin() {
    base="$1"
    kind="$2"
    dest="${BLOB_DIR}/${base}"
    if [ -f "$dest" ]; then
        size=$(wc -c < "$dest" | tr -d ' ')
        if [ "$size" -gt 0 ] && [ "$size" -lt "$MAX_BLOB" ]; then
            return 0
        fi
        return 1
    fi
    tmp="${dest}.part"
    rm -f "$tmp"
    ok=1
    case "$kind" in
        fake)
            curl -fsSL --max-time 30 -o "$tmp" "${FAKE_URL}/${base}" 2>/dev/null || ok=0
            ;;
        flow)
            curl -fsSL --max-time 30 -o "$tmp" "${FLOW_URL}/${base}" 2>/dev/null || ok=0
            ;;
        bin)
            if ! curl -fsSL --max-time 30 -o "$tmp" "${FAKE_URL}/${base}" 2>/dev/null; then
                rm -f "$tmp"
                curl -fsSL --max-time 30 -o "$tmp" "${FLOW_URL}/${base}" 2>/dev/null || ok=0
            fi
            ;;
        *)
            ok=0
            ;;
    esac
    if [ "$ok" -ne 1 ] || [ ! -f "$tmp" ]; then
        rm -f "$tmp"
        return 1
    fi
    size=$(wc -c < "$tmp" | tr -d ' ')
    if [ "$size" -le 0 ] || [ "$size" -ge "$MAX_BLOB" ]; then
        rm -f "$tmp"
        return 1
    fi
    mv "$tmp" "$dest"
    downloaded=$((downloaded + 1))
    return 0
}

# Names a runnable strategy actually points at. Unused declarations are not fetched.
awk '
$1 != "cand" { next }
{
    verb = $3
    sub(/^--lua-desync=/, "", verb)
    sub(/:.*/, "", verb)
    if (verb == "circular") next
    if (verb !~ /^(fake|multisplit|multidisorder|fakedsplit|hostfakesplit|syndata|wssize|pass|send)$/) next
    n = split($3, p, ":")
    for (i = 1; i <= n; i++) {
        if (p[i] ~ /^(blob|seqovl_pattern)=/) {
            v = p[i]
            sub(/^[^=]*=/, "", v)
            if (v !~ /^0x[0-9A-Fa-f]+$/) print v
        }
    }
}
' "$WORK/scan.txt" | sort -u > "$WORK/wanted"

while read -r tag name kind rest; do
    [ "$tag" = "decl" ] || continue
    case "$kind" in
        hex)
            printf '%s %s\n' "$name" "$rest" >> "$WORK/inline"
            note_have "$name"
            ;;
        fake|flow|bin)
            grep -Fxq "$name" "$WORK/wanted" || continue
            printf '%s %s\n' "$name" "$rest" >> "$WORK/files"
            if download_bin "$rest" "$kind"; then
                note_have "$name"
            fi
            ;;
    esac
done < "$WORK/scan.txt"

value_ok() {
    value="$1"
    if printf '%s' "$value" | grep -Eq '^0x[0-9A-Fa-f]+$'; then
        return 0
    fi
    blob_ok "$value"
}

token_blobs_ok() {
    token="$1"
    printf '%s' "$token" | tr ':' '\n' | while read -r piece; do
        case "$piece" in
            blob=*|seqovl_pattern=*)
                value=${piece#*=}
                if ! value_ok "$value"; then
                    echo no
                    break
                fi
                ;;
        esac
    done | grep -q no && return 1
    return 0
}

verb_ok() {
    case "$1" in
        fake|multisplit|multidisorder|fakedsplit|hostfakesplit|syndata|wssize|pass|send)
            return 0
            ;;
    esac
    return 1
}

kept=0
dropped=0
for channel in http tls quic discord; do
    : > "$WORK/out.$channel"
done

while read -r tag channel token; do
    [ "$tag" = "cand" ] || continue
    verb=$(printf '%s' "$token" | sed 's/^--lua-desync=//; s/:.*//')
    if [ "$verb" = "circular" ] || ! verb_ok "$verb"; then
        dropped=$((dropped + 1))
        continue
    fi
    if ! token_blobs_ok "$token"; then
        dropped=$((dropped + 1))
        continue
    fi
    clean=$(printf '%s' "$token" | sed 's/:strategy=[0-9][0-9]*//g')
    case "$channel" in
        http|tls|quic|discord) ;;
        *)
            dropped=$((dropped + 1))
            continue
            ;;
    esac
    printf '%s\n' "$clean" >> "$WORK/out.$channel"
    kept=$((kept + 1))
done < "$WORK/scan.txt"

{
    echo "[blobs]"
    if [ -f "$WORK/files" ]; then
        while read -r name base; do
            blob_ok "$name" || continue
            case "$name" in
                fake_default_http|fake_default_tls|fake_default_quic|\
                tls_google|quic_google|tls_vk|quic_vk|stun|stun2|tls_sferum|tls_sochi)
                    continue
                    ;;
            esac
            used=0
            for channel in http tls quic discord; do
                if grep -q -e "blob=${name}" -e "seqovl_pattern=${name}" "$WORK/out.$channel"; then
                    used=1
                    break
                fi
            done
            if [ "$used" -eq 1 ]; then
                printf '%s=%s\n' "$name" "$base"
            fi
        done < "$WORK/files"
    fi
    if [ -f "$WORK/inline" ]; then
        while read -r name hex; do
            case "$name" in
                fake_default_http|fake_default_tls|fake_default_quic)
                    continue
                    ;;
            esac
            used=0
            for channel in http tls quic discord; do
                if grep -q "blob=${name}" "$WORK/out.$channel" \
                    || grep -q "seqovl_pattern=${name}" "$WORK/out.$channel"; then
                    used=1
                    break
                fi
            done
            if [ "$used" -eq 1 ]; then
                printf '%s=%s\n' "$name" "$hex"
            fi
        done < "$WORK/inline"
    fi
    for channel in http tls quic discord; do
        echo "[$channel]"
        n=0
        while read -r line; do
            [ -n "$line" ] || continue
            n=$((n + 1))
            printf '%s:strategy=%s\n' "$line" "$n"
        done < "$WORK/out.$channel"
    done
} > "$WORK/strategies.txt"

# Count blob names that a dropped line still needed and we never got.
missing_names=$(awk '
function need(v) {
    if (v ~ /^0x[0-9A-Fa-f]+$/) return
    if (!(v in have)) miss[v] = 1
}
NR == FNR { have[$1] = 1; next }
$1 != "cand" { next }
{
    m = split($3, p, ":")
    for (i = 1; i <= m; i++) {
        if (p[i] ~ /^blob=/) { v = p[i]; sub(/^blob=/, "", v); need(v) }
        if (p[i] ~ /^seqovl_pattern=/) { v = p[i]; sub(/^seqovl_pattern=/, "", v); need(v) }
    }
}
END { c = 0; for (k in miss) c++; print c + 0 }
' "$WORK/have" "$WORK/scan.txt")

commit=$(cat "$WORK/commit")
source=$(cat "$WORK/source")
when=$(date -u +%Y-%m-%dT%H:%M:%SZ)

stage="$STATE_DIR/orch-strategies.txt.new"
revstage="$STATE_DIR/orch-strategies.rev.new"
mv "$WORK/strategies.txt" "$stage"
printf 'commit %s\ndate %s\nkept %s\ndropped %s\nblobs %s\nmissing %s\nsource %s\n' \
    "$commit" "$when" "$kept" "$dropped" "$downloaded" "$missing_names" "$source" > "$revstage"
mv "$stage" "$STATE_DIR/orch-strategies.txt"
mv "$revstage" "$STATE_DIR/orch-strategies.rev"

echo "commit ${commit}"
echo "kept ${kept}"
echo "dropped ${dropped}"
echo "blobs ${downloaded}"
echo "missing ${missing_names}"
