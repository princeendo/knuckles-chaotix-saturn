#!/bin/sh
set -eu
mkdir -p build/updates
while read -r dir pin; do
    repo=${dir##*/}
    url=https://github.com/cheviman/$repo
    latest=$(git ls-remote "$url" HEAD | cut -f1)
    echo "$repo $pin $latest"
    [ "$latest" != "$pin" ] || continue
    dest=build/updates/$latest
    if [ ! -d "$dest" ]; then git clone -q --depth 1 "$url" "$dest"; fi
    test "$(git -C "$dest" rev-parse HEAD)" = "$latest"
    test -s "$dest/LICENSE"
    case "$repo" in
        arcade-decomp) (cd "$dest" && python3 -m compileall -q m68000 z80) ;;
        saturn-fullset) test -d "$dest/sdk"; test -d "$dest/tools" ;;
        saturn-chevoz) test -f "$dest/src/headless/headless.cpp" ;;
    esac
done <sources.lock
