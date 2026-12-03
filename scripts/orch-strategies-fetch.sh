#!/bin/sh
#
# Download the Zapret2 UI orchestrator preset and the Flowseal 2.0
# strategies, and keep the lines dvtws2 can run. Blob files named by
# those strategies are fetched from the engine release, from Zapret2UI,
# and from the Flowseal bin directory. The previous strategy file is
# left in place until the new one is complete.
#
# Upstream preset:
#   zapretgui  src/presets/builtin/winws2/Default (circular).txt
#   forge first, then the GitHub mirror when the forge connection is reset
# Flowseal bats (stock verbs only; custom Lua such as quic_upgrade is dropped):
#   Flowseal/zapret-discord-youtube 2.0.0-rc3  general (ALT*).bat
# Video CDN is the Flowseal YouTube WS default: wssize 1:1, then multidisorder.
# Blob bytes:
#   bol-van/zapret2 v1.0.8 files/fake/
#   Asterlike/zapret2UI Assets/flowseal/
#   Flowseal/zapret-discord-youtube 2.0.0-rc3 bin/
#
# Optional test overrides: ORCH_PRESET_FILE, ORCH_BLOB_DIR, ORCH_STATE_DIR.
#

set -eu

REPO_FORGE="https://cwdnvtsqdc.zapret.moe/zapretdiscordyoutube/zapretgui.git"
REPO_GITHUB="https://github.com/zapret-discordyoutube/zapretgui.git"
RAW_FORGE="https://cwdnvtsqdc.zapret.moe/zapretdiscordyoutube/zapretgui/raw/branch/main/src/presets/builtin/winws2/Default%20(circular).txt"
RAW_GITHUB="https://raw.githubusercontent.com/zapret-discordyoutube/zapretgui/main/src/presets/builtin/winws2/Default%20(circular).txt"
PRESET_REL="src/presets/builtin/winws2/Default (circular).txt"
FAKE_URL="https://raw.githubusercontent.com/bol-van/zapret2/v1.0.8/files/fake"
FLOW_URL="https://raw.githubusercontent.com/Asterlike/zapret2UI/main/Assets/flowseal"
FLOWSEAL_REF="2.0.0-rc3"
FLOWSEAL_RAW="https://raw.githubusercontent.com/Flowseal/zapret-discord-youtube/${FLOWSEAL_REF}"
# Verbs implemented by zapret-antidpi.lua in the pinned zapret2 release.
VERBS='fake|multisplit|multidisorder|fakedsplit|hostfakesplit|syndata|wssize|pass|send|udplen|pktmod|fakeddisorder'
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

append_flowseal() {
    if ! curl -fsSL --max-time 60 -o "$WORK/blobs.lua" "${FLOWSEAL_RAW}/lua/blobs.lua"; then
        echo "Flowseal blobs were not downloaded; orchestrator preset only" >&2
        return 0
    fi
    awk -F '"' '
        $2 ~ /^[A-Za-z0-9._-]+\.bin$/ {
            name = $1
            sub(/^[[:space:]]*/, "", name)
            sub(/[[:space:]]*=[[:space:]]*$/, "", name)
            if (name ~ /^[A-Za-z0-9_]+$/) print "decl", name, "seal", $2
        }
    ' "$WORK/blobs.lua" >> "$WORK/scan.txt"

    : > "$WORK/bats.txt"
    got=0
    for bat in \
        "general (ALT).bat" \
        "general (ALT4).bat" \
        "general (ALT5).bat" \
        "general (ALT11).bat" \
        "general (ALT13).bat" \
        "general (ALT14).bat" \
        "general (FAKE TLS AUTO).bat" \
        "general (FAKE TLS AUTO ALT).bat" \
        "general (FAKE TLS AUTO ALT3).bat" \
        "general (FAKE TLS AUTO ALT4).bat"
    do
        enc=$(printf '%s' "$bat" | sed 's/ /%20/g; s/(/%28/g; s/)/%29/g')
        if curl -fsSL --max-time 60 -o "$WORK/bat.part" "${FLOWSEAL_RAW}/${enc}"; then
            cat "$WORK/bat.part" >> "$WORK/bats.txt"
            printf '\n--new\n' >> "$WORK/bats.txt"
            got=1
        else
            echo "Flowseal strategy not downloaded: ${bat}" >&2
        fi
    done
    [ "$got" -eq 1 ] || return 0

    awk '
    function reset() {
        name = ""
        l7 = ""
        tcp = ""
        udp = ""
        payload = ""
        ipset = 0
        n = 0
        skip = 0
    }
    function emit(ch,    i, mark) {
        if (ch == "" || n == 0) return
        for (i = 1; i <= n; i++) {
            mark = (i == 1 ? "" : "@")
            print "cand", ch mark, line[i]
        }
    }
    function blob_line(tok,    name, rest) {
        sub(/^--blob=/, "", tok)
        name = tok
        sub(/:.*/, "", name)
        rest = tok
        sub(/^[^:]*:/, "", rest)
        gsub(/"/, "", name)
        gsub(/"/, "", rest)
        if (name !~ /^[A-Za-z0-9_]+$/) return
        if (rest ~ /^0x[0-9A-Fa-f]+$/ && length(rest) <= 8192)
            print "decl", name, "hex", rest
    }
    function flush() {
        if (skip || ipset || name ~ /GameFilter/ || name ~ /[Yy]outube/ || n == 0) {
            reset()
            return
        }
        if (name ~ /Voice/ || l7 ~ /discord/ || l7 ~ /stun/) emit("discord")
        else if (name ~ /[Qq]uic/ || (udp != "" && tcp == "")) emit("quic")
        else if (payload ~ /http_req/ && payload !~ /tls/) emit("http")
        else {
            emit("tls")
            if (payload ~ /http_req/) emit("http")
        }
        reset()
    }
    BEGIN { reset() }
    {
        sub(/\r$/, "")
        if (sub(/[[:space:]]*\^[[:space:]]*$/, " ")) {
            buf = buf $0
            next
        }
        line0 = buf $0
        buf = ""
        nf = split(line0, parts, /[[:space:]]+/)
        for (i = 1; i <= nf; i++) {
            tok = parts[i]
            if (tok == "--new") {
                flush()
                continue
            }
            if (tok ~ /^--ipset=/) ipset = 1
            if (tok ~ /%/) continue
            if (tok ~ /^--blob=/) blob_line(tok)
            else if (tok ~ /^--name=/) {
                name = tok
                sub(/^--name=/, "", name)
                gsub(/"/, "", name)
            }
            else if (tok ~ /^--filter-l7=/) l7 = tok
            else if (tok ~ /^--filter-tcp=/) tcp = tok
            else if (tok ~ /^--filter-udp=/) udp = tok
            else if (tok ~ /^--payload=/) payload = tok
            else if (tok ~ /^--ipset=/) ipset = 1
            else if (tok ~ /^--lua-desync=/) {
                verb = tok
                sub(/^--lua-desync=/, "", verb)
                sub(/:.*/, "", verb)
                if (verb !~ /^('"$VERBS"')$/) skip = 1
                n++
                line[n] = tok
            }
        }
    }
    END { flush() }
    ' "$WORK/bats.txt" >> "$WORK/scan.txt"
}

append_flowseal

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
        seal)
            curl -fsSL --max-time 30 -o "$tmp" "${FLOWSEAL_RAW}/bin/${base}" 2>/dev/null || ok=0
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
    if (verb !~ /^('"$VERBS"')$/) next
    n = split($3, p, ":")
    for (i = 1; i <= n; i++) {
        if (p[i] ~ /^(blob|seqovl_pattern|pattern)=/) {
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
        fake|flow|bin|seal)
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
            blob=*|seqovl_pattern=*|pattern=*)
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
        fake|multisplit|multidisorder|fakedsplit|hostfakesplit|syndata|wssize|pass|send|udplen|pktmod|fakeddisorder)
            return 0
            ;;
    esac
    return 1
}

kept=0
dropped=0
group_dead=0
for channel in http tls quic discord; do
    : > "$WORK/out.$channel"
done

while read -r tag channel token; do
    [ "$tag" = "cand" ] || continue
    cont=0
    case "$channel" in
        *@)
            cont=1
            channel=${channel%@}
            ;;
    esac
    verb=$(printf '%s' "$token" | sed 's/^--lua-desync=//; s/:.*//')
    bad=0
    if [ "$verb" = "circular" ] || ! verb_ok "$verb" || ! token_blobs_ok "$token"; then
        bad=1
    fi
    case "$channel" in
        http|tls|quic|discord) ;;
        *) bad=1 ;;
    esac
    if [ "$bad" -eq 1 ] || { [ "$cont" -eq 1 ] && [ "$group_dead" -eq 1 ]; }; then
        group_dead=1
        dropped=$((dropped + 1))
        continue
    fi
    group_dead=0
    clean=$(printf '%s' "$token" | sed 's/:strategy=[0-9][0-9]*//g')
    if [ "$cont" -eq 1 ]; then
        printf '@%s\n' "$clean" >> "$WORK/out.$channel"
    else
        printf '%s\n' "$clean" >> "$WORK/out.$channel"
    fi
    kept=$((kept + 1))
done < "$WORK/scan.txt"

# Flowseal YouTube WS default (ws-disorder). wssize must see the SYN,
# so the profile builder emits it before the ClientHello payload filter.
printf '%s\n' '--lua-desync=wssize:wsize=1:scale=1' > "$WORK/out.video"
printf '%s\n' '--lua-desync=multidisorder:pos=1,midsld-1:ip_id=zero' >> "$WORK/out.video"

{
    echo "[blobs]"
    : > "$WORK/blobseen"
    if [ -f "$WORK/files" ]; then
        while read -r name base; do
            blob_ok "$name" || continue
            grep -Fxq "$name" "$WORK/blobseen" && continue
            case "$name" in
                fake_default_http|fake_default_tls|fake_default_quic|\
                tls_google|quic_google|tls_vk|quic_vk|stun|stun2|tls_sferum|tls_sochi)
                    printf '%s\n' "$name" >> "$WORK/blobseen"
                    continue
                    ;;
            esac
            used=0
            for channel in http tls quic discord; do
                if grep -q -e "blob=${name}" -e "seqovl_pattern=${name}" -e "pattern=${name}" "$WORK/out.$channel"; then
                    used=1
                    break
                fi
            done
            if [ "$used" -eq 1 ]; then
                printf '%s\n' "$name" >> "$WORK/blobseen"
                printf '%s=%s\n' "$name" "$base"
            fi
        done < "$WORK/files"
    fi
    if [ -f "$WORK/inline" ]; then
        while read -r name hex; do
            grep -Fxq "$name" "$WORK/blobseen" && continue
            case "$name" in
                fake_default_http|fake_default_tls|fake_default_quic)
                    printf '%s\n' "$name" >> "$WORK/blobseen"
                    continue
                    ;;
            esac
            used=0
            for channel in http tls quic discord; do
                if grep -q -e "blob=${name}" -e "seqovl_pattern=${name}" -e "pattern=${name}" "$WORK/out.$channel"; then
                    used=1
                    break
                fi
            done
            if [ "$used" -eq 1 ]; then
                printf '%s\n' "$name" >> "$WORK/blobseen"
                printf '%s=%s\n' "$name" "$hex"
            fi
        done < "$WORK/inline"
    fi
    for channel in http tls quic discord video; do
        echo "[$channel]"
        n=0
        while read -r line; do
            [ -n "$line" ] || continue
            if [ "$channel" = "video" ]; then
                printf '%s\n' "${line#@}"
                continue
            fi
            case "$line" in
                @*) line=${line#@} ;;
                *) n=$((n + 1)) ;;
            esac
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
printf 'commit %s\ndate %s\nkept %s\ndropped %s\nblobs %s\nmissing %s\nsource %s\nflowseal %s\n' \
    "$commit" "$when" "$kept" "$dropped" "$downloaded" "$missing_names" "$source" "$FLOWSEAL_REF" > "$revstage"
mv "$stage" "$STATE_DIR/orch-strategies.txt"
mv "$revstage" "$STATE_DIR/orch-strategies.rev"

echo "commit ${commit}"
echo "kept ${kept}"
echo "dropped ${dropped}"
echo "blobs ${downloaded}"
echo "missing ${missing_names}"
