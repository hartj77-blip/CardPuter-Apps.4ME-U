#!/bin/bash
# zeroos-sync usb / backup / restore against a made-up drive (no USB, no
# Syncthing). Run: apps/sync/tests/usb-backup-test.sh
set -eu
SYNC=$(cd "$(dirname "$0")/../files" && pwd)/zeroos-sync
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export HOME=$T/home
mkdir -p "$HOME/Notes" "$HOME/Documents/sub" "$HOME/Recordings"
# The script only trusts mounts under /media, /run/media and /mnt, so the fake
# stick is a real folder under /mnt (needs root) listed in a made-up /proc/mounts,
# with a read-only drive, a network share and the root file system beside it.
STICK=/mnt/zeroos-test-stick-$$
if ! mkdir -p "$STICK" 2>/dev/null; then echo "skip: cannot create $STICK (run as root)"; exit 0; fi
trap 'rm -rf "$T" "$STICK"' EXIT
cat > "$T/mounts" <<M
/dev/sda1 $STICK vfat rw,nosuid 0 0
/dev/sdb1 /mnt/ro-$$ vfat ro 0 0
//nas/music /mnt/nas cifs rw 0 0
/dev/mmcblk0p2 / ext4 rw 0 0
M
export ZEROOS_PROC_MOUNTS=$T/mounts
fail() { echo "FAIL: $*"; exit 1; }

echo hello > "$HOME/Notes/a.txt"
echo doc > "$HOME/Documents/sub/b.txt"
echo wav > "$HOME/Recordings/c.wav"
mkdir -p "$HOME/Notes/.stversions"; echo old > "$HOME/Notes/.stversions/x"
echo tmp > "$HOME/Notes/.syncthing.a.txt.tmp"
ln -s /etc/passwd "$HOME/Notes/link"

out=$("$SYNC" usb)
[ "$(echo "$out" | wc -l)" = 1 ] || fail "usb should list exactly the stick: $out"
echo "$out" | grep -q "^usb	$STICK	" || fail "usb line: $out"

"$SYNC" backup "$STICK" | grep -q ok || fail "backup"
[ "$(cat "$STICK/CardputerBackup/Notes/a.txt")" = hello ] || fail "note not copied"
[ -f "$STICK/CardputerBackup/Documents/sub/b.txt" ] || fail "subfolder not copied"
[ -e "$STICK/CardputerBackup/Notes/.stversions" ] && fail ".stversions copied"
[ -e "$STICK/CardputerBackup/Notes/.syncthing.a.txt.tmp" ] && fail "temp file copied"
[ -e "$STICK/CardputerBackup/Notes/link" ] && fail "symlink followed"
grep -q "^done	backup	3	0	0" "$HOME/.cache/zeroos/usb-job.state" || fail "state: $(cat "$HOME/.cache/zeroos/usb-job.state")"
"$SYNC" usb | awk -F'\t' '$6 > 0 {ok=1} END {exit !ok}' || fail "backup time not shown"

"$SYNC" backup "$STICK" >/dev/null
grep -q "^done	backup	0	3	0" "$HOME/.cache/zeroos/usb-job.state" || fail "second backup should copy nothing"

"$SYNC" backup /tmp 2>/dev/null && fail "backup to a non-drive must fail"
"$SYNC" backup "/mnt/ro-$$" 2>/dev/null && fail "backup to a drive that is read-only or gone must fail"

# Restore: a deleted file comes back, a file changed here that is newer stays,
# an older one is replaced and the old copy goes to the restore trash.
rm "$HOME/Notes/a.txt"
echo newer > "$HOME/Documents/sub/b.txt"; touch -d '+1 hour' "$HOME/Documents/sub/b.txt"
echo stale > "$HOME/Recordings/c.wav"; touch -d '-1 day' "$HOME/Recordings/c.wav"
"$SYNC" restore "$STICK" | grep -q ok || fail "restore"
[ "$(cat "$HOME/Notes/a.txt")" = hello ] || fail "deleted note not restored"
[ "$(cat "$HOME/Documents/sub/b.txt")" = newer ] || fail "newer file was overwritten"
[ "$(cat "$HOME/Recordings/c.wav")" = wav ] || fail "older file not replaced"
grep -rq stale "$HOME/.local/share/zeroos/restore-trash" || fail "replaced file not kept"
grep -q "^done	restore	2	1	0" "$HOME/.cache/zeroos/usb-job.state" || fail "restore state: $(cat "$HOME/.cache/zeroos/usb-job.state")"

# No backup yet: restore says so.
rm -rf "$STICK/CardputerBackup"
"$SYNC" restore "$STICK" 2>/dev/null && fail "restore without a backup must fail"
grep -q "^error	restore" "$HOME/.cache/zeroos/usb-job.state" || fail "error state"
echo "usb backup tests passed"
