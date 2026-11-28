#!/bin/bash
# run.sh -- regenerate every output quoted in README.md into data/.
cd "$(dirname "$0")"
mkdir -p data
V=../vsfs.py

# Q1: states given, find the operations (answers via -c)
for s in 17 18 19 20; do python3 $V -n 6 -s $s -c > data/q1-seed$s.txt; done
# Q2: operations given (-r), find the states (answers via -c)
for s in 21 22 23 24; do python3 $V -n 6 -s $s -r -c > data/q2-seed$s.txt; done

# Q3/Q4: stock simulator (stops when the last block / inode is used) ...
for f in "-d 2" "-d 3" "-i 2" "-i 3"; do
  n=$(echo $f | tr -d ' -')
  for s in 1 2 3 4 5; do python3 $V $f -n 100 -s $s -r -c -p; done > data/stock-$n.txt
done
# ... and the patched copy that keeps going and prints failures
for f in "-d 2" "-d 3" "-i 2" "-i 3"; do
  n=$(echo $f | tr -d ' -')
  for s in 1 2 3; do echo "##### $f -s $s"; ./vsfs-full.sh $f -n 100 -s $s -r -c -p; done > data/full-$n.txt
done

# Q3/Q4 statistics: 100 seeds x 30 requests each, count every outcome
for f in "-d 2" "-d 3" "-i 2" "-i 3"; do
  echo "##### $f   (100 seeds x -n 100)"
  for s in $(seq 1 100); do
    ./vsfs-full.sh $f -n 100 -s $s -r -c -p > /tmp/vsfs.$$
    grep -E '^\*\*\*|^(mkdir|creat|link|unlink|fd=open)' /tmp/vsfs.$$ |
      sed -E 's/^(mkdir|creat|link|unlink).*/ok   \1/; s/^fd=open.*/ok   write/;
              s/^\*\*\* (createFile|writeFile|createLink) failed: (.*) \*\*\*/FAIL \1: \2/'
  done | sort | uniq -c | sort -k2,2 -k1,1rn
  rm -f /tmp/vsfs.$$
done > data/stats.txt
echo "wrote data/"; ls data
