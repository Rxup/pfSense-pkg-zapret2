#!/bin/sh
#
# Download the Flowseal 2.0 strategies and keep the lines dvtws2 can run.
# The Zapret2 UI circular preset is not included. Blob files named by the
# kept strategies are fetched from the engine release, from Zapret2UI, and
# from the Flowseal bin directory. The previous strategy file is left in
# place until the new one is complete.
#
# Flowseal bats (stock verbs only; custom Lua such as quic_upgrade is dropped):
#   Flowseal/zapret-discord-youtube 2.0.0-rc3  general (ALT*).bat
# Video CDN is the Flowseal YouTube WS default: wssize_fixer 1:1, then multidisorder.
# Blob bytes:
#   bol-van/zapret2 v1.0.8 files/fake/
#   Asterlike/zapret2UI Assets/flowseal/
#   Flowseal/zapret-discord-youtube 2.0.0-rc3 bin/
#
# Optional test overrides: ORCH_BLOB_DIR, ORCH_STATE_DIR.
#

set -eu

FAKE_URL="https://raw.githubusercontent.com/bol-van/zapret2/v1.0.8/files/fake"
FLOW_URL="https://raw.githubusercontent.com/Asterlike/zapret2UI/main/Assets/flowseal"
FLOWSEAL_REF="2.0.0-rc3"
FLOWSEAL_RAW="https://raw.githubusercontent.com/Flowseal/zapret-discord-youtube/${FLOWSEAL_REF}"
# Verbs implemented by zapret-antidpi.lua in the pinned zapret2 release.
VERBS='fake|multisplit|multidisorder|fakedsplit|hostfakesplit|syndata|wssize|wssize_fixer|pass|send|udplen|pktmod|fakeddisorder'
BLOB_DIR="${ORCH_BLOB_DIR:-/usr/local/etc/zapret2/blobs}"
STATE_DIR="${ORCH_STATE_DIR:-/usr/local/etc/zapret2/state}"
MAX_BLOB=65536

mkdir -p "$BLOB_DIR" "$STATE_DIR"

WORK=$(mktemp -d /tmp/orch-strategies.XXXXXX)
cleanup() { rm -rf "$WORK"; }
trap cleanup EXIT


append_flowseal() {
    if ! curl -fsSL --max-time 60 -o "$WORK/blobs.lua" "${FLOWSEAL_RAW}/lua/blobs.lua"; then
        echo "Flowseal blobs were not downloaded" >&2
        return 1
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
            title=${bat#general (}
            title=${title%.bat}
            title=${title%)}
            printf '#BAT Flowseal %s\n' "$title" >> "$WORK/bats.txt"
            cat "$WORK/bat.part" >> "$WORK/bats.txt"
            printf '\n--new\n' >> "$WORK/bats.txt"
            got=1
        else
            echo "Flowseal strategy not downloaded: ${bat}" >&2
        fi
    done
    [ "$got" -eq 1 ] || return 1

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
    function emit(ch,    i, mark, label) {
        if (ch == "" || n == 0) return
        label = bat
        if (name != "") label = label " - " name
        print "name", ch, label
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
    BEGIN { reset(); bat = "Flowseal" }
    {
        sub(/\r$/, "")
        if ($0 ~ /^#BAT /) {
            flush()
            bat = substr($0, 6)
            next
        }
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
            else if (tok ~ /^--name="/) {
                name = substr(tok, 9)
                while (name !~ /"$/ && i < nf) {
                    i++
                    name = name " " parts[i]
                }
                gsub(/"/, "", name)
            }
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

if ! append_flowseal; then
    echo "Flowseal strategies were not downloaded; the current list was left in place" >&2
    exit 1
fi
printf '%s\n' "$FLOWSEAL_REF" > "$WORK/commit"
printf 'flowseal\n' > "$WORK/source"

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
        fake|multisplit|multidisorder|fakedsplit|hostfakesplit|syndata|wssize|wssize_fixer|pass|send|udplen|pktmod|fakeddisorder)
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

label=""
while read -r tag channel rest; do
    if [ "$tag" = "name" ]; then
        label=$rest
        continue
    fi
    [ "$tag" = "cand" ] || continue
    token=$rest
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
        printf '# name=%s\n' "${label:-Zapret2}" >> "$WORK/out.$channel"
        printf '%s\n' "$clean" >> "$WORK/out.$channel"
    fi
    kept=$((kept + 1))
done < "$WORK/scan.txt"

# Flowseal YouTube WS default (ws-disorder). wssize_fixer must see the SYN,
# so the profile builder emits it before the ClientHello payload filter.
# After the handshake it restores the receive window. Plain wssize leaves it tiny.
printf '%s\n' '--lua-desync=wssize_fixer:wsize=1:scale=1' > "$WORK/out.video"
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
                \#*) printf '%s\n' "$line"; continue ;;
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
if ! grep -q '^--lua-desync=' "$WORK/strategies.txt"; then
    echo "No Flowseal strategies were kept; the current list was left in place" >&2
    exit 1
fi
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
