#!/bin/bash
# test.sh -- build the Chapter 39 programs, compare each one against the
# real tool (stat, ls, tail, find) and save sample output under data/.
cd "$(dirname "$0")"
make -s all || exit 1
here=$(pwd)
mkdir -p data
fail=0
check() { if eval "$2"; then echo "PASS  $1"; else echo "FAIL  $1"; fail=1; fi; }
export LC_ALL=C TZ=UTC

T=$(mktemp -d "${TMPDIR:-/tmp}/ch39.XXXXXX")
trap 'rm -rf "$T"' EXIT

# ---------- a small test tree ----------
mkdir -p "$T/tree/src/lib" "$T/tree/docs" "$T/tree/empty"
printf 'hello\n'          > "$T/tree/README"
printf 'int main(){}\n'   > "$T/tree/src/main.c"
printf 'void f(){}\n'     > "$T/tree/src/lib/f.c"
printf '#pragma once\n'   > "$T/tree/src/lib/f.h"
head -c 5000 /dev/zero    > "$T/tree/docs/blob.bin"
touch "$T/tree/.hidden" "$T/tree/docs/notes.txt"
ln -s ../README "$T/tree/docs/readme-link"
ln -s .. "$T/tree/src/lib/up"              # a loop if links were followed
chmod 4755 "$T/tree/src/main.c"            # setuid bit, for the mode string
mkfifo "$T/tree/fifo"

# ---------- Q1 mystat: every field against stat(1) ----------
ok=1
for f in "$T/tree/README" "$T/tree/src" "$T/tree/docs/readme-link" \
         "$T/tree/src/main.c" "$T/tree/fifo" /etc/passwd /; do
  want=$(stat -c '%s %b %B %h %i %a %u %g %Y' "$f")
  got=$(./mystat "$f" | awk '
      /^  Size:/    {size=$2; blocks=$4}
      /^Device:/    {ino=$4; links=$6}
      /^Access: \(/ {gsub(/[()\/]/, " "); mode=$2; sub(/^0+/, "", mode); if (mode == "") mode = 0
                     uid=$5; gid=$8}
      END {print size, blocks, 512, links, ino, mode, uid, gid}')
  # %Y (mtime in seconds) is checked separately below
  [ "$got" = "$(echo $want | cut -d' ' -f1-8)" ] || { ok=0; echo "  $f: got '$got' want '$want'"; }
done
check "mystat: size/blocks/links/inode/mode/uid/gid match stat(1) on 7 files" '[ $ok = 1 ]'
m1=$(./mystat "$T/tree/README" | awk '/^Modify/{print $2" "$3}' | cut -c1-19)
m2=$(date -u -d @"$(stat -c %Y "$T/tree/README")" '+%Y-%m-%d %H:%M:%S')
check "mystat: modify time matches stat(1)" '[ "$m1" = "$m2" ]'
./mystat "$T/tree/docs/readme-link" | grep -q -- '-> ../README'
check "mystat: lstat()s a symlink instead of following it" '[ $? = 0 ]'
./mystat /no/such/file 2>/dev/null
check "mystat: missing file -> error, nonzero exit" '[ $? != 0 ]'

# Directory link counts, saved for the write-up. Run on tmpfs ($T), on the
# filesystem holding this repo, and on a fresh ext4 image if we can mount one.
{
  echo "### tmpfs ($(df -T "$T" | awk 'NR==2{print $2}'))"; ./linkcount.sh "$T"
  mkdir -p "$here/data/.lc"
  echo "### the repo's filesystem ($(df -T "$here" | awk 'NR==2{print $2}'))"; ./linkcount.sh "$here/data/.lc"
  rmdir "$here/data/.lc"
  if sudo -n true 2>/dev/null; then
    truncate -s 64M "$T/ext4.img" && mkfs.ext4 -q "$T/ext4.img" &&
      mkdir "$T/mnt" && sudo mount -o loop "$T/ext4.img" "$T/mnt" &&
      sudo chown "$(id -u):$(id -g)" "$T/mnt" && {
        echo "### ext4 (loop-mounted image)"; ./linkcount.sh "$T/mnt"
        sudo umount "$T/mnt"; }
  fi
  # macOS host (OrbStack's `mac` command), if available: APFS. The Mac may
  # not read files inside the VM, so the sources are piped over stdin.
  if command -v mac >/dev/null && mac true 2>/dev/null; then
    echo "### APFS (macOS host, $(mac uname -sr))"
    { cat mystat.c; echo '//==SPLIT=='; cat linkcount.sh; } | mac sh -c '
      w=$(mktemp -d); cat > $w/all
      sed "/^\/\/==SPLIT==/,\$d" $w/all > $w/mystat.c
      sed "1,/^\/\/==SPLIT==/d"   $w/all > $w/linkcount.sh
      cc -Wall -O2 -o $w/mystat $w/mystat.c && mkdir $w/exp &&
        MYSTAT=$w/mystat sh $w/linkcount.sh $w/exp
      rm -rf $w'
  fi
} > data/q1-dir-linkcount.txt
check "mystat: directory link count = 2 + subdirectories on tmpfs" \
      'sed -n "/### tmpfs/,/###/p" data/q1-dir-linkcount.txt | grep -q "sub2 sub3 .*-> 5"'
{ echo '$ ./mystat README src docs/readme-link src/main.c   (in the test tree)'
  (cd "$T/tree" && "$here/mystat" README src docs/readme-link src/main.c); } > data/q1-mystat.txt

# ---------- Q2 myls ----------
(cd "$T/tree" && "$here/myls") > "$T/a"; (cd "$T/tree" && ls -1) > "$T/b"
check "myls: no args = names in cwd, same as ls -1" 'cmp -s "$T/a" "$T/b"'
check "myls -a: same as ls -1a" 'cmp -s <(./myls -a "$T/tree") <(ls -1a "$T/tree")'
ok=1
for d in "$T/tree" "$T/tree/docs" "$T/tree/src" "$T/tree/empty" /etc /usr/bin /usr/lib "$here"; do
  cmp -s <(./myls -l "$d" 2>&1) <(ls -l "$d" 2>&1) || { ok=0; echo "  differs: $d"; }
  cmp -s <(./myls -la "$d" 2>&1) <(ls -la "$d" 2>&1) || { ok=0; echo "  differs: -a $d"; }
done
check "myls -l / -la: byte-identical to ls -l / ls -la on 8 directories" '[ $ok = 1 ]'
check "myls -l FILE: one line, like ls -l FILE" \
      'cmp -s <(./myls -l /etc/passwd) <(ls -l /etc/passwd)'
./myls /no/such/dir 2>/dev/null
check "myls: missing directory -> error, nonzero exit" '[ $? != 0 ]'
{ echo '$ ./myls              (in the test tree)'; (cd "$T/tree" && "$here/myls")
  echo; echo '$ ./myls -l -a        (in the test tree)'; (cd "$T/tree" && "$here/myls" -l -a)
  echo; echo '$ ./myls -l src/lib   (in the test tree)'; (cd "$T/tree" && "$here/myls" -l src/lib)
} > data/q2-myls.txt

# ---------- Q3 mytail ----------
seq 1 100000 > "$T/nums"                       # 588,895 bytes
printf 'a\nb\nc'           > "$T/nonl"          # no final newline
printf '\n\n\n'            > "$T/blank"         # only newlines
: > "$T/empty"
printf 'one line\n'        > "$T/one"
awk 'BEGIN{for(i=0;i<3;i++){s="";for(j=0;j<9000;j++)s=s "x";print s}}' > "$T/longlines"
head -c 4096 /dev/zero | tr '\0' 'y' > "$T/block"; echo >> "$T/block"   # line = 1 block
ok=1; cases=0
for f in nums nonl blank empty one longlines block; do
  for n in 0 1 2 3 5 10 100 4095 4096 99999 100000 100001 1000000; do
    cases=$((cases+1))
    cmp -s <(./mytail -$n "$T/$f") <(tail -n $n "$T/$f") || { ok=0; echo "  differs: -$n $f"; }
  done
done
check "mytail: same as tail -n N for $cases (file, N) cases" '[ $ok = 1 ]'
check "mytail -n N FILE form works too" 'cmp -s <(./mytail -n 7 "$T/nums") <(tail -n 7 "$T/nums")'
# efficiency: a 100 MB file, last 10 lines -> only a few blocks read
seq 1 13000000 > "$T/huge"                      # ~100 MB
stats=$(MYTAIL_STATS=1 ./mytail -10 "$T/huge" 2>&1 >/dev/null)
bytes=$(echo "$stats" | sed 's/.*calls, \([0-9]*\) bytes read/\1/')
check "mytail: 100 MB file, -10 reads only $bytes bytes" '[ "$bytes" -lt 10000 ]'
{ echo '$ seq 1 100000 > nums; ./mytail -5 nums'; ./mytail -5 "$T/nums"
  echo; echo '$ printf "a\nb\nc" > nonl; ./mytail -2 nonl     (no final newline)'
  ./mytail -2 "$T/nonl"; echo
  echo; echo "\$ MYTAIL_STATS=1 ./mytail -N huge     (huge = seq 1 13000000, $(stat -c %s "$T/huge") bytes)"
  for n in 1 10 1000 100000; do
    printf '%-7s ' "-$n:"; MYTAIL_STATS=1 ./mytail -$n "$T/huge" 2>&1 >/dev/null
  done
} > data/q3-mytail.txt
rm -f "$T/huge"

# ---------- Q4 myfind ----------
sf() { sort; }                          # readdir order differs; compare sorted
ok=1
for args in "" "-name *.c" "-type d" "-type f" "-type l" "-maxdepth 1" \
            "-maxdepth 0" "-mindepth 2" "-mindepth 1 -maxdepth 2" \
            "-name f.* -type f" "-size +100c" "-size -1c" "-size 6c" "-name lib"; do
  set -f                                # keep '*.c' away from the shell
  # shellcheck disable=SC2086
  want=$(find "$T/tree" $args | sf); got=$(./myfind "$T/tree" $args | sf)
  set +f
  [ -n "$want" ] && [ "$got" = "$want" ] || { ok=0; echo "  differs: myfind DIR $args"; }
done
check "myfind DIR [opts]: same set of paths as find for 14 option sets" '[ $ok = 1 ]'
check "myfind with no args walks '.' like find" \
      'cmp -s <(cd "$T/tree" && "$here/myfind" | sf) <(cd "$T/tree" && find | sf)'
check "myfind: large tree (/usr/include) matches find" \
      'cmp -s <(./myfind /usr/include | sf) <(find /usr/include | sf)'
check "myfind: does not follow the 'up -> ..' symlink loop" \
      '[ "$(./myfind "$T/tree" -count)" = "$(find "$T/tree" | wc -l)" ]'
mkdir "$T/tree/locked"; touch "$T/tree/locked/x"; chmod 000 "$T/tree/locked"
out=$(./myfind "$T/tree" 2>"$T/err"); rc=$?
chmod 755 "$T/tree/locked"
if [ "$(id -u)" != 0 ]; then
  check "myfind: unreadable dir -> error message, keeps going, exit 1" \
        'grep -q "Permission denied" "$T/err" && echo "$out" | grep -q main.c && [ $rc = 1 ]'
fi
rmdir "$T/tree/locked" 2>/dev/null || rm -rf "$T/tree/locked"
{ echo '$ ./myfind               (in the test tree; readdir order)'; (cd "$T/tree" && "$here/myfind")
  echo; echo "\$ ./myfind . -name '*.c'"; (cd "$T/tree" && "$here/myfind" . -name '*.c')
  echo; echo '$ ./myfind . -type d -maxdepth 1'; (cd "$T/tree" && "$here/myfind" . -type d -maxdepth 1)
  echo; echo '$ ./myfind . -type l'; (cd "$T/tree" && "$here/myfind" . -type l)
  echo; echo '$ ./myfind . -size +100c'; (cd "$T/tree" && "$here/myfind" . -size +100c)
  echo; echo '$ ./myfind /usr/include -name "*.h" -count'; ./myfind /usr/include -name '*.h' -count
} > data/q4-myfind.txt

[ $fail = 0 ] && echo "all tests passed" || echo "SOME TESTS FAILED"
exit $fail
