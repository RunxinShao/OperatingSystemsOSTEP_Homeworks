# Chapter 40 — File System Implementation (vsfs.py)

This chapter's homework uses the simulator `vsfs.py` (very simple file
system). The file system has 8 inodes and 8 data blocks by default. A
file holds at most one data block, a directory holds one block of up to 32
entries, and names are single letters. Each step shows four structures: the
inode bitmap, the inode table (`[type a:block r:refcount]`), the data bitmap
and the data blocks.

Every output quoted here is saved in `data/` and comes from `./run.sh`
(about 7 seconds). The upstream `vsfs.py` is unmodified. For Q3/Q4 I also
used `vsfs-full.sh`, which runs a patched copy of the simulator (see Q3 for
why).

| file | contents |
|---|---|
| `data/q1-seed17..20.txt` | Q1: states shown, operations solved (`-c`) |
| `data/q2-seed21..24.txt` | Q2: operations shown (`-r`), states solved |
| `data/stock-{d2,d3,i2,i3}.txt` | Q3/Q4 with the stock simulator, seeds 1–5, `-n 100` |
| `data/full-{d2,d3,i2,i3}.txt` | Q3/Q4 with `vsfs-full.sh`, seeds 1–3, `-n 100` |
| `data/stats.txt` | Q3/Q4: every success and failure, counted over 100 seeds × 100 requests |

## How to read a state change

Each operation leaves its own fingerprint on the four structures:

| operation | inode bitmap | inode | data bitmap | parent directory block |
|---|---|---|---|---|
| `creat` | +1 inode | new `[f a:-1 r:1]` | — | + `(name, inum)` |
| `mkdir` | +1 inode | new `[d a:B r:2]`, parent r+1 | +1 block B = `[(.,n) (..,p)]` | + `(name, inum)` |
| write (append) | — | `a:-1` → `a:B` | +1 block B holding one letter | — |
| `link` | — | r+1 | — | + `(newname, same inum)` |
| `unlink` (r>1) | — | r−1 | — | entry removed |
| `unlink` (r=1) | −1 inode | freed | its block (if any) freed | entry removed |

Two details: a new directory's `..` entry raises the parent's reference
count by one. A hard link to a directory never shows up, because vsfs (like
Unix) only allows hard links to files.

---

### Q1. Seeds 17–20: which operations took place?

`./vsfs.py -n 6 -s 17` (then 18, 19, 20). Each operation below is
worked out from what changed between two states, and confirmed with `-c`.

**Seed 17**

| # | what changed | operation |
|---|---|---|
| 1 | inode 1 = dir, block 1 = `(.,1) (..,0)`, root r 2→3, root gets `(u,1)` | `mkdir("/u")` |
| 2 | inode 2 = `[f a:-1 r:1]`, root gets `(a,2)` | `creat("/a")` |
| 3 | inode 2 freed, `(a,2)` gone | `unlink("/a")` |
| 4 | inode 2 (reused) = dir with block 2, root r 3→4 | `mkdir("/z")` |
| 5 | inode 3 = dir with block 3, root r 4→5 | `mkdir("/s")` |
| 6 | inode 4 = empty file, entry `(x,4)` lands in **block 2, which is /z** | `creat("/z/x")` |

**Seed 18**

| # | what changed | operation |
|---|---|---|
| 1 | inode 1 = dir, block 1, root r→3 | `mkdir("/f")` |
| 2 | inode 2 = empty file, root `(s,2)` | `creat("/s")` |
| 3 | inode 3 = dir with **block 2**, root r→4 | `mkdir("/h")` |
| 4 | inode 2: `a:-1` → `a:3`, block 3 = `[f]` | write to `/s` |
| 5 | inode 4 = empty file, entry in block 1 (= `/f`) | `creat("/f/o")` |
| 6 | inode 5 = empty file, root `(c,5)` | `creat("/c")` |

**Seed 19**

| # | what changed | operation |
|---|---|---|
| 1 | inode 1 = empty file, root `(k,1)` | `creat("/k")` |
| 2 | inode 2 = empty file, root `(g,2)` | `creat("/g")` |
| 3 | inode 1 gets block 1 = `[g]` | write to `/k` |
| 4 | inode 1 r 1→2, root gets `(b,1)` | `link("/k", "/b")` |
| 5 | inode 1 r 2→3, root gets `(t,1)` | `link("/b", "/t")` (or `/k`, same inode) |
| 6 | inode 1 r 3→2, `(k,1)` gone, **data stays** | `unlink("/k")` |

**Seed 20**

| # | what changed | operation |
|---|---|---|
| 1 | inode 1 = empty file, root `(x,1)` | `creat("/x")` |
| 2 | inode 1 gets block 1 = `[x]` | write to `/x` |
| 3 | inode 2 = empty file, root `(k,2)` | `creat("/k")` |
| 4 | inode 3 = empty file, root `(y,3)` | `creat("/y")` |
| 5 | inode 1 **and** block 1 freed, `(x,1)` gone | `unlink("/x")` |
| 6 | inode 3 freed, `(y,3)` gone | `unlink("/y")` |

Only one thing can't be pinned down from the states: for a `link`, the
source can be any name of the target inode. In seed 19 step 5, `/b` and
`/k` are the same inode, so `link("/k","/t")` would produce an identical
state. Everything else is uniquely determined.

### Q2. Seeds 21–24 with `-r`: what does each operation do to the state?

`./vsfs.py -n 6 -s 21 -r` (then 22, 23, 24). For each operation, the
state it produces, confirmed with `-c`. Only the parts that change are
listed. Full states are in `data/q2-seed*.txt`.

**Seed 21**

| operation | resulting change |
|---|---|
| `mkdir("/o")` | ibitmap `11000000`; inode 1 `[d a:1 r:2]`; root r=3; block 1 `[(.,1) (..,0)]`; root `+(o,1)` |
| `creat("/b")` | ibitmap `11100000`; inode 2 `[f a:-1 r:1]`; root `+(b,2)` |
| `creat("/o/q")` | ibitmap `11110000`; inode 3 `[f a:-1 r:1]`; block 1 `+(q,3)` |
| write `/b` | inode 2 `a:2`; dbitmap `11100000`; block 2 = `[m]` |
| write `/o/q` | inode 3 `a:3`; dbitmap `11110000`; block 3 = `[j]` |
| `creat("/o/j")` | ibitmap `11111000`; inode 4 `[f a:-1 r:1]`; block 1 `+(j,4)` |

**Seed 22**

| operation | resulting change |
|---|---|
| `creat("/z")` | inode 1 `[f a:-1 r:1]`; root `+(z,1)` |
| write `/z` | inode 1 `a:1`; block 1 = `[q]` |
| `unlink("/z")` | inode 1 and block 1 freed: back to the **initial state** exactly |
| `creat("/y")` | inode 1 again (lowest free), root `+(y,1)` |
| `link("/y","/s")` | inode 1 r=2; root `+(s,1)`; no new inode or block |
| `creat("/e")` | inode 2 `[f a:-1 r:1]`; root `+(e,2)` |

**Seed 23**

| operation | resulting change |
|---|---|
| `mkdir("/c")` | inode 1 dir, block 1; root r=3 |
| `creat("/c/t")` | inode 2 file; block 1 `+(t,2)` |
| `unlink("/c/t")` | inode 2 freed; block 1 back to `[(.,1) (..,0)]` |
| `creat("/c/q")` | inode 2 again; block 1 `+(q,2)` |
| `creat("/c/j")` | inode 3; block 1 `+(j,3)` |
| `link("/c/q","/c/h")` | inode 2 r=2; block 1 `+(h,2)` |

**Seed 24**

| operation | resulting change |
|---|---|
| `mkdir("/z")` | inode 1 dir, block 1; root r=3 |
| `creat("/z/t")` | inode 2 file; block 1 `+(t,2)` |
| `creat("/z/z")` | inode 3 file; block 1 `+(z,3)` (same name as its parent is fine) |
| write `/z/z` | inode 3 `a:2`; block 2 = `[y]` |
| `creat("/y")` | inode 4 file; root `+(y,4)` |
| write `/y` | inode 4 `a:3`; block 3 = `[v]` |

**What this shows about the allocation policy.** Both allocators always
pick the **lowest-numbered free** inode and the lowest-numbered free data
block, scanning the bitmap from the start. That is why the bitmaps always
fill from the left. It is also why a freed inode or block comes straight
back on the next allocation:

- seed 17: `/a` is unlinked, and the next `mkdir("/z")` gets inode 2 again;
- seed 22: `/z` is unlinked, and `creat("/y")` gets inode 1 again;
- seed 23: `/c/t`'s inode 2 is reused by `/c/q`.

The two allocators are **independent**. In seed 18, `/h` is inode 3 but
gets data block 2, because block 2 was the lowest free block, not
because of its inode number. Seed 24 is the same (`/z/z` is inode 3,
block 2). Nothing tries to place a file's data near its inode or its
directory. This is the simple, locality-blind policy the chapter
describes. FFS (Ch. 41) fixes it with cylinder groups.

---

### Q3. Very few data blocks (`-d 2`, `-d 3`), about 100 requests

**The stock simulator stops almost at once.** Root already uses data
block 0, so `-d 2` leaves one free block. As soon as anything takes it,
`vsfs.py` prints `File system out of data blocks; rerun with more via
command-line flag?` and exits. That check runs after *every* successful
operation, even if the next 99 requests would not need a block. Over
seeds 1–5 with `-n 100`, it ran only 8 operations in total with `-d 2` and
31 with `-d 3` (`data/stock-*.txt`). The simulator also hides failures: a
request that fails is retried silently with a new random operation, so
only successes are ever printed.

To answer "which operations fail", `vsfs-full.sh` runs a patched copy
(made with `sed`; `vsfs.py` itself is untouched) with three changes:

1. it prints the simulator's own `*** ... failed: reason ***` lines;
2. it does not exit when the last inode or block is used;
3. it stops with `*** STUCK ***` if 2000 tries in a row all fail (Q4).

Here is the start of `./vsfs-full.sh -d 2 -n 100 -s 1 -r -c`, with
only the data line shown:

```
mkdir("/n");
data         [(.,0) (..,0) (n,1)][(.,1) (..,0)]      <- the only free block is gone
creat("/w");  unlink("/w");  creat("/n/x");
*** writeFile failed: no data blocks left ***
creat("/m");
*** writeFile failed: no data blocks left ***
unlink("/n/x");
*** writeFile failed: no data blocks left ***
*** writeFile failed: no data blocks left ***
link("/m", "/n/e");  creat("/t");
*** createFile failed: no data blocks left ***       <- a mkdir
link("/t", "/q");  creat("/n/a");  ...
```

Counted over 100 seeds × 100 requests (`data/stats.txt`):

| outcome | `-d 2` | `-d 3` |
|---|---|---|
| ok `unlink` | 4374 | 4283 |
| ok `link` | 3077 | 3271 |
| ok `creat` | 2321 | 2042 |
| ok write | **161** | 275 |
| ok `mkdir` | **67** | 129 |
| FAIL write: no data blocks left | **5272** | 4283 |
| FAIL write: file is full (already has its one block) | 834 | 1538 |
| FAIL mkdir: no data blocks left | 692 | 541 |
| FAIL creat/mkdir: no inodes left | 1888 | 2475 |
| FAIL creat/link: name already used | 2892 | 2194 |

(A "FAIL" counts each attempt. The simulator keeps retrying until one
operation succeeds, so there are more failures than requests.)

**What fails:** only the two operations that need a *new data block*.
These are writes, which append a block, and `mkdir`, which needs a block
for `.` and `..`. With `-d 2`, exactly one of these can ever succeed until
that block is freed again. After that, every write fails with "no data
blocks left". Every `mkdir` fails too, and vsfs has no `rmdir`, so if the
block went to a directory it is never freed.

**What still works:** `creat`, `link` and `unlink` need no data block.
A new file is just an inode plus a `(name, inum)` entry in its parent's
existing directory block. So they keep succeeding, until the *inodes* run
out instead ("no inodes left" is 1888 failures even with `-d 2`) or a
directory hits its 24 possible single-letter names ("not a unique name").

**What the file system ends up holding:** almost entirely **empty
regular files** (`[f a:-1 r:1]`) and **hard links** to them, plus at most
one non-root directory *or* one non-empty file. Over the 100 seeds with
`-d 2`, the one spare block ended up as a directory in 67 runs, as one
file's data in 32, and was free in 1. In 52 runs, all 8 inodes were in use
as well. A typical end state is from seed 1:

```
Files:       ['/g', '/m', '/d', '/n/z', '/w', '/n/r', '/n/d', '/n/e', '/p', '/n/v', '/n/p']
Directories: ['/', '/n']
```

With `-d 3`, the same thing happens one block later: about twice as many
writes and `mkdir`s succeed (275 / 129), and the failure mix is otherwise
the same.

### Q4. Very few inodes (`-i 2`, `-i 3`)

The root directory uses inode 0, so `-i 2` leaves room for **one** file or
directory, and `-i 3` for two. The stock simulator again quits as soon as
the last inode is taken: 5 operations in total over seeds 1–5 with `-i 2`,
15 with `-i 3`. So the numbers below are from `vsfs-full.sh` (100 seeds ×
100 requests, `data/stats.txt`):

| outcome | `-i 2` | `-i 3` |
|---|---|---|
| ok `unlink` | 1314 | 2475 |
| ok `link` | 1082 | 2049 |
| ok `creat` | 294 | 562 |
| ok write | 189 | 358 |
| ok `mkdir` | 87 | 165 |
| FAIL creat/mkdir: no inodes left | **52993** | **44617** |
| FAIL write: file is full | 1779 | 3275 |
| FAIL creat/link: name already used | 1584 | 1961 |
| runs that ended **STUCK** | **87 / 100** | **71 / 100** |

**What fails:** `creat` and `mkdir`, the two operations that need a new
inode. They fail almost every time, because the free inode is nearly
always taken. A write also usually fails, with "file is full", since the
only possible file can hold just one block.

**What succeeds:** `link` and `unlink`. A hard link needs no inode, only a
directory entry and `r+1`. So with one inode, the file system can still
grow **many names for the same file**. One `creat` or write succeeds each
time an `unlink` frees the inode.

**The final state is usually a dead file system.** vsfs never deletes a
directory: there is no `rmdir`, and `unlink` only chooses among files. So
once `mkdir` takes the last free inode, nothing can succeed any more.
There is no file to write, link or unlink, and no inode for `creat` or
`mkdir`. The original simulator would just retry forever. The patched one
reports `*** STUCK: no operation can succeed ***`. This happened in
87 of 100 runs with `-i 2`, and in 71 of 100 with `-i 3` (when both free
inodes went to directories). The final inode tables over the 100 seeds:

```
-i 2:  87  [d][d]           root + one empty directory, stuck
       12  [d][f]           root + one file, often with several names
        1  [d][]
-i 3:  71  [d][d][d]        stuck
       25  one or two files left, plus maybe a directory
        4  one inode free
```

When it does *not* get stuck, the typical end state is a single inode with
several hard links. Here is seed 3 with `-i 2`, where four names all point
to inode 1, which holds one block:

```
inodes       [d a:0 r:2][f a:1 r:4]
data         [(.,0) (..,0) (y,1) (j,1) (o,1) (b,1)][w][][][][][][]
Files:       ['/y', '/j', '/o', '/b']
```

**Q3 vs Q4.** Running out of data blocks only stops *growth*: writes and
`mkdir` fail, but you can still create as many empty files and links as
there are inodes. Running out of inodes is much worse, because nothing new
can exist, even an empty file. That is why real file systems size the
inode table generously (ext4 defaults to one inode per 16 KiB) and why
`df -i` can report a full disk while `df` still shows free space.
