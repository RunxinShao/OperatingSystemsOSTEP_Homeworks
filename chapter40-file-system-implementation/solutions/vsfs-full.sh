#!/bin/bash
# vsfs-full.sh -- run vsfs.py with three changes, used for Q3/Q4:
#   1. failed operations are printed (the simulator's own '*** ... ***' lines)
#   2. it no longer exits when the last inode / data block is used
#   3. if 2000 tries in a row all fail, it prints '*** STUCK ***' and stops
#      (happens when no operation can succeed any more, e.g. the only free
#      inode went to a directory: vsfs has no rmdir, so it is never freed)
# The upstream vsfs.py is not modified; a patched copy goes in $TMPDIR.
here="$(cd "$(dirname "$0")" && pwd)"
tmp="$(mktemp "${TMPDIR:-/tmp}/vsfs-full.XXXXXX.py")"
trap 'rm -f "$tmp"' EXIT
sed -e "s/^def dprint(str):/def dprint(str):\n    if str.startswith('***'): print(str)/" \
    -e "/File system out of/d" \
    -e "s/^\(\s*\)exit(1)$/\1pass/" \
    -e "s/^\(\s*\)while rc == -1:$/\1tries = 0\n\1while rc == -1:\n\1    tries += 1\n\1    if tries > 2000: print('*** STUCK: no operation can succeed ***'); exit(0)/" \
    "$here/../vsfs.py" > "$tmp"
python3 "$tmp" "$@" | grep -v '^ARG '
