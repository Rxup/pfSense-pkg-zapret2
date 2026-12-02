#!/bin/sh
# Keep /var/log/zapret2.log under 1 MiB without replacing the inode.
# dvtws2 inherits an O_APPEND fd, so the live file is copied, gzipped,
# and then truncated. Five archives are kept.

file=/var/log/zapret2.log
max=1048576
keep=5

[ -f "$file" ] || exit 0
size=$(stat -f %z "$file" 2>/dev/null || echo 0)
[ "$size" -ge "$max" ] || exit 0

rm -f "${file}.bak.${keep}.gz"
i=$((keep - 1))
while [ "$i" -ge 1 ]; do
    if [ -f "${file}.bak.${i}.gz" ]; then
        mv -f "${file}.bak.${i}.gz" "${file}.bak.$((i + 1)).gz"
    fi
    i=$((i - 1))
done

tmp="${file}.bak.1.tmp"
cp "$file" "$tmp" || exit 1
gzip -f "$tmp" || exit 1
mv -f "${tmp}.gz" "${file}.bak.1.gz"
chmod 640 "${file}.bak.1.gz"
# Same inode: the shell opens O_TRUNC, dvtws2's O_APPEND fd keeps writing.
: > "$file"
exit 0
