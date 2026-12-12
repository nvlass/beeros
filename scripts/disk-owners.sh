#!/bin/sh
# disk-owners.sh IMAGE STAGE — mke2fs -d copies the host's uids; make
# everything the system's (0) and each /home/<login> its user's, from
# STAGE/etc/users.edn ("login" {:uid N ...}). docs/home.md.
set -e
img=$1; stage=$2
DEBUGFS=${DEBUGFS:-debugfs}
cmds=$(mktemp)
(cd "$stage" && find . -mindepth 1) | sed 's|^\.||' | while read -r p; do
  echo "sif \"$p\" uid 0"; echo "sif \"$p\" gid 0"
done > "$cmds"
echo 'sif / uid 0' >> "$cmds"; echo 'sif / gid 0' >> "$cmds"
grep -o '"[a-z][a-z0-9_-]*" *{:uid [0-9]*' "$stage/etc/users.edn" 2>/dev/null |
  sed 's/"\([^"]*\)" *{:uid \([0-9]*\)/\1 \2/' | while read -r login uid; do
  [ -d "$stage/home/$login" ] || continue
  (cd "$stage" && find "./home/$login") | sed 's|^\.||' | while read -r p; do
    echo "sif \"$p\" uid $uid"; echo "sif \"$p\" gid $uid"
  done >> "$cmds"
done
"$DEBUGFS" -w -f "$cmds" "$img" >/dev/null 2>&1
rm -f "$cmds"
