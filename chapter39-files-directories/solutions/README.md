# Chapter 39 — Interlude: Files and Directories

This chapter's homework is code: four small versions of standard Unix
tools, `stat`, `ls`, `tail` and `find`. The sources are in
`solutions/`.

| file | question |
|---|---|
| `mystat.c` | Q1: stat |
| `linkcount.sh` | Q1: directory link-count experiment |
| `myls.c` | Q2: list files (`-l`, `-a`) |
| `mytail.c` | Q3: tail, reading backwards from the end |
| `myfind.c` | Q4: recursive search with `-name -type -maxdepth -mindepth -size -count` |
| `test.sh` | compares each program with the real tool and saves `data/*.txt` |

```sh
make            # gcc -Wall -Wextra -O2, no warnings
./test.sh       # about 1 second
```

```
PASS  mystat: size/blocks/links/inode/mode/uid/gid match stat(1) on 7 files
PASS  mystat: modify time matches stat(1)
PASS  mystat: lstat()s a symlink instead of following it
PASS  mystat: missing file -> error, nonzero exit
PASS  mystat: directory link count = 2 + subdirectories on tmpfs
PASS  myls: no args = names in cwd, same as ls -1
PASS  myls -a: same as ls -1a
PASS  myls -l / -la: byte-identical to ls -l / ls -la on 8 directories
PASS  myls -l FILE: one line, like ls -l FILE
PASS  myls: missing directory -> error, nonzero exit
PASS  mytail: same as tail -n N for 91 (file, N) cases
PASS  mytail -n N FILE form works too
PASS  mytail: 100 MB file, -10 reads only 4186 bytes
PASS  myfind DIR [opts]: same set of paths as find for 14 option sets
PASS  myfind with no args walks '.' like find
PASS  myfind: large tree (/usr/include) matches find
PASS  myfind: does not follow the 'up -> ..' symlink loop
PASS  myfind: unreadable dir -> error message, keeps going, exit 1
all tests passed
```

`test.sh` builds a small test tree in a temporary directory. The tree
contains files, nested directories, an empty directory, a hidden file, a
setuid file, a FIFO, a symlink to a file and a symlink loop (`up -> ..`).
Each program is checked against the system tool on that tree and on real
directories (`/etc`, `/usr/bin`, `/usr/lib`, `/usr/include`, the repo).
The tests run with `LC_ALL=C TZ=UTC`, so names sort bytewise and times are
in UTC.

Machine: the OrbStack Linux VM (Linux 7.0.5, aarch64, gcc 15.2). Its home
directory is on **btrfs** and `/tmp` is **tmpfs**. The system tools are
uutils coreutils 0.2.2 and GNU findutils. Q1 also uses an ext4 image
loop-mounted inside the VM and the macOS host (APFS), reached through
OrbStack's `mac` command.

---

### Q1. Stat (`mystat.c`)

`mystat FILE...` calls `lstat()` on each argument and prints the fields of
`struct stat`. It uses `lstat` rather than `stat` so that a symbolic link
is described itself rather than the file it points to; `readlink()` shows
its target.

```c
struct stat sb;
if (lstat(path, &sb) != 0) { ... perror-style message, return 1 ... }
printf("  Size: %-12lld Blocks: %-10lld IO Block: %-6ld %s\n",
       (long long)sb.st_size, (long long)sb.st_blocks,
       (long)sb.st_blksize, type_name(sb.st_mode));
printf("Device: %u,%u\tInode: %-12llu Links: %lu\n", major(sb.st_dev),
       minor(sb.st_dev), (unsigned long long)sb.st_ino, (unsigned long)sb.st_nlink);
printf("Access: (%04o/%s)  Uid: (%5u/%8s)   Gid: (%5u/%8s)\n",
       sb.st_mode & 07777, mode, sb.st_uid, pw->pw_name, sb.st_gid, gr->gr_name);
// + Access / Modify / Change times with nanoseconds (st_atim, st_mtim, st_ctim)
```

Sample output from `data/q1-mystat.txt`:

```
  File: README
  Size: 6            Blocks: 8          IO Block: 4096   regular file
Device: 0,51	Inode: 1872         Links: 1
Access: (0644/-rw-r--r--)  Uid: (  501/alexshao)   Gid: (  501/alexshao)
Access: 2026-11-28 01:03:17.527781966
Modify: 2026-11-28 01:03:17.527936299
Change: 2026-11-28 01:03:17.527936299
  File: docs/readme-link -> ../README
  Size: 9            Blocks: 0          IO Block: 4096   symbolic link
  ...
  File: src/main.c
  ...
Access: (4755/-rwsr-xr-x)  Uid: (  501/alexshao)   Gid: (  501/alexshao)
```

Notes on the fields:

- `st_blocks` is always in **512-byte units**, whatever the block size, so
  a 6-byte file shows `Blocks: 8`: one 4 KiB block = 8 × 512 bytes.
- The symlink's size is 9 because that is the length of the string
  `../README` it stores. It uses 0 blocks because tmpfs keeps that short
  string in the inode itself.
- The mode string handles setuid/setgid/sticky (`rws` above), and the type
  letter covers `d l c b p s` as well as `-`.

`test.sh` checks size, blocks, links, inode number, permission bits, uid,
gid and mtime against `stat -c '%s %b %h %i %a %u %g %Y'`. It does this
on a file, a directory, a symlink, a setuid file, a FIFO, `/etc/passwd`
and `/`.

**What is the link count of a directory as its entries change?**
`linkcount.sh` creates a directory, adds two files, adds subdirectories,
then removes them again, running `mystat` after each step. I ran it on
four file systems (`data/q1-dir-linkcount.txt`):

| step | tmpfs | ext4 | btrfs | APFS (macOS) |
|---|---|---|---|---|
| `mkdir dir` | 2 | 2 | 1 | 2 |
| + 2 files | 2 | 2 | 1 | 4 |
| + subdir `sub1` | 3 | 3 | 1 | 5 |
| + subdirs `sub2 sub3` | 5 | 5 | 1 | 7 |
| (`sub1`'s own count) | 2 | 2 | 1 | 2 |
| `rmdir sub3` | 4 | 4 | 1 | 6 |
| `rm` the 2 files | 4 | 4 | 1 | 4 |

On the classic Unix file systems (ext4, tmpfs) the count is
**2 + the number of subdirectories**. A directory's link count is the
number of directory entries that name its inode:

- its entry in the parent (`dir`), which makes 1;
- its own `.` entry, which makes 2;
- the `..` entry inside **each subdirectory**, one more per subdirectory.

Regular files do not change it, because a file's entry points to the
*file's* inode, not to the directory. A new, empty subdirectory always
starts at 2. This is why `mkdir` raises the parent's link count and
`rmdir` lowers it, and why ext4 has to update the parent inode on those
operations. The `vsfs` simulator in Chapter 40 does the same thing: root's
`r:` goes up by one for each `mkdir`.

The other two file systems don't follow that rule:

- **btrfs always reports 1** for a directory. It does not keep the Unix
  count for directories. Tools that rely on it must cope: GNU `find` uses
  `st_nlink - 2` as a hint for how many subdirectories remain, and it
  treats a count of 1 as "unknown" and turns that hint off.
- **APFS reports 2 + every entry**, files included. Adding two files took
  the count from 2 to 4. The number looks like the directory's child count
  plus 2, not a count of `..` links.

So the answer is "2 + subdirectories" on traditional Unix file systems,
but `st_nlink` on a directory is not something portable code should rely
on.

`mystat.c` also compiles on macOS (`#ifdef __APPLE__` maps `st_atim` to
`st_atimespec`, and so on). The APFS column was produced with it: the
macOS host cannot read files inside the VM's directories, so `test.sh`
pipes the sources to `mac` over stdin and compiles them there.

### Q2. List files (`myls.c`)

`myls [-l] [-a] [DIR]`. With no directory it lists the current working
directory (from `getcwd()`). The structure is:

1. `opendir(dir)` and loop over `readdir()`, skipping names starting with
   `.` unless `-a`;
2. with `-l`, `fstatat(dirfd(dp), name, &sb, AT_SYMLINK_NOFOLLOW)` for each
   entry. This is the same as `lstat("dir/name")` but needs no path
   building;
3. `qsort` by name, since `readdir` returns entries in on-disk (hash) order;
4. print. Long format makes two passes, first for column widths and then
   for the lines:

```
mode       links owner    group    size mtime        name [-> target]
```

The owner and group names come from `getpwuid`/`getgrgid` (the number is
printed if there is no name). The `total` line sums `st_blocks / 2`, which
is 1 KiB units, as `ls` reports. The time format is `ls`'s: `Nov 28 01:03`
for recent files, `Nov 28  2025` for files older than six months.
Device files show `major, minor` instead of a size. If the operand is not
a directory, only that file is listed.

Sample (`data/q2-myls.txt`):

```
$ ./myls -l -a        (in the test tree)
total 4
drwxr-xr-x 5 alexshao alexshao 160 Nov 28 01:03 .
drwx------ 4 alexshao alexshao 140 Nov 28 01:03 ..
-rw-r--r-- 1 alexshao alexshao   0 Nov 28 01:03 .hidden
-rw-r--r-- 1 alexshao alexshao   6 Nov 28 01:03 README
drwxr-xr-x 2 alexshao alexshao 100 Nov 28 01:03 docs
drwxr-xr-x 2 alexshao alexshao  40 Nov 28 01:03 empty
prw-r--r-- 1 alexshao alexshao   0 Nov 28 01:03 fifo
drwxr-xr-x 3 alexshao alexshao  80 Nov 28 01:03 src

$ ./myls -l src/lib
total 8
-rw-r--r-- 1 alexshao alexshao 11 Nov 28 01:03 f.c
-rw-r--r-- 1 alexshao alexshao 13 Nov 28 01:03 f.h
lrwxrwxrwx 1 alexshao alexshao  2 Nov 28 01:03 up -> ..
```

The output of `myls -l` and `myls -la` is **byte-for-byte identical** to
`ls -l` / `ls -la` on the test tree's four directories and on `/etc`,
`/usr/bin` (803 entries), `/usr/lib` and the repo. One difference
remains and is not tested: in `/dev`, uutils `ls` pads the `major, minor`
columns differently from GNU `ls`. I kept the GNU layout (major and minor
each in their own right-aligned column).

### Q3. Tail (`mytail.c`)

`mytail -N FILE` (the book's syntax), or `mytail -n N FILE`. It never
reads the whole file:

1. `fstat()` for the size;
2. `lseek()` to the last 4 KiB block, `read()` it, and scan it **backwards**
   counting `'\n'`. Then move one block further back each time, until the
   N-th newline from the end is found or the start of the file is reached;
3. `lseek()` to the byte after that newline and copy forward to the end.

```c
off_t end = size; long found = 0;
while (end > 0 && !done) {
    off_t blk = end >= BLOCK ? end - BLOCK : 0;
    size_t len = end - blk;
    lseek(fd, blk, SEEK_SET);
    read_full(fd, buf, len);
    ssize_t i = len - 1;
    if (first) { if (buf[i] == '\n') i--; first = 0; } // last '\n' ends the last line
    for (; i >= 0; i--)
        if (buf[i] == '\n' && ++found == want) { start = blk + i + 1; done = 1; break; }
    end = blk;
}
lseek(fd, start, SEEK_SET);   // then read()/write() to stdout until EOF
```

Getting the edge cases right is what makes it agree with `tail`:

- a newline that is the **last byte** of the file ends the last line and
  does not start an empty one, so it is skipped before counting;
- a last line **without** a newline still counts as a line;
- if there are fewer than N lines, the whole file is printed;
- a line longer than a block, or a newline exactly on a block boundary,
  is handled because the scan simply continues into the previous block.

`test.sh` compares `mytail -N` with `tail -n N` for 91 cases: 7 files ×
13 values of N (0, 1, 2, 3, 5, 10, 100, 4095, 4096, 99999, 100000, 100001,
1000000). The files are: 100,000 numbered lines; no final newline; only
newlines; empty; one line; three 9000-byte lines; one line of exactly 4096
bytes. All 91 are identical.

**Efficiency.** With `MYTAIL_STATS=1` it reports how much it read. On a
105,888,897-byte file (`seq 1 13000000`):

```
-1:      3 read() calls, 4105 bytes read
-10:     3 read() calls, 4186 bytes read
-1000:   7 read() calls, 21288 bytes read
-100000: 441 read() calls, 1801120 bytes read
```

`-10` reads one 4 KiB block backwards plus the 90 bytes it prints. That is
0.004% of the file, and the cost would be the same for a 1 TB file. The
work grows with the amount of **output**, not with the file size. The 3
calls are: one block backwards, one read for the output, and the read that
returns EOF.

### Q4. Recursive search (`myfind.c`)

`myfind [DIR] [options]` prints every file and directory in the tree,
starting with the root itself, as `find` does. With no arguments the root
is `.`. The walk is a plain recursion:

```c
static void walk(const char *path, const char *base, long depth) {
    struct stat sb;
    if (lstat(path, &sb) != 0) { report; status = 1; return; }
    if (matches(path, base, &sb, depth)) { nmatch++; if (!opt_count) puts(path); }
    if (!S_ISDIR(sb.st_mode)) return;
    if (opt_maxdepth >= 0 && depth >= opt_maxdepth) return;    // prune
    DIR *dp = opendir(path);           // on error: report, keep going
    while ((d = readdir(dp)) != NULL) {
        if (!strcmp(d->d_name, ".") || !strcmp(d->d_name, "..")) continue;
        snprintf(child, sizeof child, "%s/%s", path, d->d_name);
        walk(child, d->d_name, depth + 1);
    }
    closedir(dp);
}
```

Design points:

- **`lstat`, never `stat`**: symbolic links are listed but never followed.
  The test tree contains `src/lib/up -> ..`. Following it would loop
  forever; `myfind` lists it once as a link.
- `.` and `..` must be skipped, or the recursion never terminates.
- Errors don't stop the walk. With an unreadable directory (`chmod 000`)
  it prints `Permission denied`, carries on with the rest of the tree and
  exits with status 1, like `find`.

The extra `find`-like options are all combined with AND:

| option | meaning |
|---|---|
| `-name PATTERN` | basename matches a shell glob (`fnmatch`), e.g. `'*.c'` |
| `-type f`, `d`, `l` | regular file / directory / symlink |
| `-maxdepth N` | don't descend below depth N (root = 0); prunes the walk |
| `-mindepth N` | don't print anything shallower than N |
| `-size [+-]N[ckM]` | size greater / less / equal, in bytes, KiB or MiB |
| `-count` | print only the number of matches |

```
$ ./myfind . -name '*.c'
./src/main.c
./src/lib/f.c

$ ./myfind . -type d -maxdepth 1
.
./empty
./docs
./src

$ ./myfind . -type l
./docs/readme-link
./src/lib/up

$ ./myfind /usr/include -name "*.h" -count
1955
```

`test.sh` compares `myfind DIR ARGS` with `find DIR ARGS` for 14 option
sets (all of the above, combinations, `-maxdepth 0`, `-mindepth 2`,
`-size +100c / -1c / 6c`). It also compares the no-argument form against
`find` run in the same directory, and the whole of `/usr/include`
(2593 paths). The outputs are compared after sorting, because both
programs print in `readdir` order, which is unspecified. Every set matched
exactly. The test also requires `find` to print something for each set,
so two empty outputs can't count as a match.

One simplification: `-size N` without a unit means bytes here. `find`
counts in 512-byte blocks rounded up, so the tests use the `c` suffix,
which means bytes in both.
