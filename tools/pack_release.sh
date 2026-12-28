#!/bin/sh
# tools/pack_release.sh PROGRAM FOLDER -- what is published, from the program of `make release`:
#   evil-engine-linux.tar.gz   for players: the program without its symbols, evil-net and its notices from beside it, and what README.md points to
#   skullmonkeys.debug         the symbols of exactly that program, for tools/crash_names.py
#   SHA256SUMS                 of both
# FOLDER/evil-engine stays, as it is in the package.
set -e
[ -n "$2" ] || { sed -n 2,6p "$0"; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
to=$2/evil-engine
[ -x "$(dirname "$1")/evil-net" ] || { echo "there is no evil-net beside $1: make net NET_TO=..."; exit 1; }
[ -s "$(dirname "$1")/evil-net-notices.txt" ] || { echo "there are no notices of evil-net beside $1: tools/net_notices.py"; exit 1; }
[ ! -e "$to" ] || { echo "$to is there already"; exit 1; }
mkdir -p "$to"
to=$(cd "$to" && pwd)
objcopy --only-keep-debug --compress-debug-sections "$1" "$2/skullmonkeys.debug"
chmod 644 "$2/skullmonkeys.debug"
objcopy --strip-all --add-gnu-debuglink="$2/skullmonkeys.debug" "$1" "$to/skullmonkeys"
install -m 755 "$(dirname "$1")/evil-net" "$to/evil-net"
install -m 644 "$(dirname "$1")/evil-net-notices.txt" "$to/evil-net-notices.txt"
(cd "$root" && cp --parents README.md port/README.md mods/README.md mods/*/README.md "$to")
# Links to files that are not in the package would lead nowhere.
(cd "$to" && find . -name '*.md' | while read -r page; do
    grep -oE '\]\([^)]*\)' "$page" | sed 's/^](//; s/[)#].*//' | grep -vE '^(https?:|$)' | while read -r link; do
        [ -e "$(dirname "$page")/$link" ] || echo "$page: $link is not in the package"
    done
done) > "$2/missing"
[ ! -s "$2/missing" ] || { cat "$2/missing"; exit 1; }
rm "$2/missing"
tar czf "$2/evil-engine-linux.tar.gz" --owner=0 --group=0 -C "$2" evil-engine
cd "$2"
sha256sum evil-engine-linux.tar.gz skullmonkeys.debug | tee SHA256SUMS
