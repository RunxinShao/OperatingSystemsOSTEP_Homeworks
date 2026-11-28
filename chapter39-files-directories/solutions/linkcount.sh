#!/bin/sh
# linkcount.sh DIR -- Q1 experiment: how a directory's link count changes as
# files and subdirectories are added and removed inside it. DIR must exist;
# the experiment uses DIR/dir and removes it afterwards. MYSTAT = the program.
MYSTAT=${MYSTAT:-./mystat}
d="$1/dir"
links() { "$MYSTAT" "$1" | awk '/Links:/{print $NF}'; }
mkdir "$d"
echo "mkdir dir                  -> $(links "$d")"
touch "$d/file1" "$d/file2"
echo "+ 2 files                  -> $(links "$d")"
mkdir "$d/sub1"
echo "+ subdir sub1              -> $(links "$d")"
mkdir "$d/sub2" "$d/sub3"
echo "+ subdirs sub2 sub3        -> $(links "$d")"
echo "  (sub1 itself has          $(links "$d/sub1"))"
rmdir "$d/sub3"
echo "rmdir sub3                 -> $(links "$d")"
rm "$d/file1" "$d/file2"
echo "rm the 2 files             -> $(links "$d")"
rm -rf "$d"
