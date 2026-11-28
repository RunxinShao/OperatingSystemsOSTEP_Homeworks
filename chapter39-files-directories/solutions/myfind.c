// myfind.c -- Chapter 39, Q4: recursive search, a small find(1).
//
//   usage: myfind [DIR] [-name PATTERN] [-type f|d|l] [-maxdepth N]
//                 [-mindepth N] [-size [+|-]N[c|k|M]] [-count]
//
// With no arguments it prints every file and directory in the tree rooted
// at the current directory ("."), the root first, exactly like `find .`.
// Given DIR, that is the root instead. The options are ANDed together:
//
//   -name PATTERN   basename matches a shell glob (fnmatch), e.g. '*.c'
//   -type f|d|l     regular file / directory / symbolic link
//   -maxdepth N     do not descend below depth N (the root is depth 0)
//   -mindepth N     do not print anything above depth N
//   -size [+-]N[ckM] size greater (+) / less (-) / equal to N; unit c=bytes,
//                   k=KiB, M=MiB, default bytes. (Simpler than find, which
//                   rounds up to 512-byte blocks by default.)
//   -count          print only the number of matches
//
// The walk uses lstat() and never follows symbolic links, so a link
// pointing back up the tree cannot cause an infinite loop. Errors (e.g. an
// unreadable directory) are reported and the walk continues, like find.
#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *opt_name = NULL;
static char opt_type = 0;
static long opt_maxdepth = -1, opt_mindepth = 0;
static int size_cmp = 2;          // 2 = no -size test, else -1 / 0 / +1
static long long size_val;
static int opt_count = 0;
static long long nmatch = 0;
static int status = 0;

static int matches(const char *path, const char *base, const struct stat *sb,
                   long depth) {
    (void)path;
    if (depth < opt_mindepth) return 0;
    if (opt_name && fnmatch(opt_name, base, 0) != 0) return 0;
    if (opt_type) {
        if (opt_type == 'f' && !S_ISREG(sb->st_mode)) return 0;
        if (opt_type == 'd' && !S_ISDIR(sb->st_mode)) return 0;
        if (opt_type == 'l' && !S_ISLNK(sb->st_mode)) return 0;
    }
    if (size_cmp != 2) {
        long long s = sb->st_size;
        if (size_cmp < 0 && !(s < size_val)) return 0;
        if (size_cmp == 0 && s != size_val) return 0;
        if (size_cmp > 0 && !(s > size_val)) return 0;
    }
    return 1;
}

static void walk(const char *path, const char *base, long depth) {
    struct stat sb;
    if (lstat(path, &sb) != 0) {
        fprintf(stderr, "myfind: '%s': %s\n", path, strerror(errno));
        status = 1;
        return;
    }
    if (matches(path, base, &sb, depth)) {
        nmatch++;
        if (!opt_count) printf("%s\n", path);
    }
    if (!S_ISDIR(sb.st_mode)) return;
    if (opt_maxdepth >= 0 && depth >= opt_maxdepth) return;

    DIR *dp = opendir(path);
    if (dp == NULL) {
        fprintf(stderr, "myfind: '%s': %s\n", path, strerror(errno));
        status = 1;
        return;
    }
    struct dirent *d;
    while ((d = readdir(dp)) != NULL) {
        if (strcmp(d->d_name, ".") == 0 || strcmp(d->d_name, "..") == 0)
            continue;
        char child[PATH_MAX];
        size_t len = strlen(path);
        int n = (len > 0 && path[len - 1] == '/')
                    ? snprintf(child, sizeof child, "%s%s", path, d->d_name)
                    : snprintf(child, sizeof child, "%s/%s", path, d->d_name);
        if (n >= (int)sizeof child) {
            fprintf(stderr, "myfind: '%s/%s': path too long\n", path, d->d_name);
            status = 1;
            continue;
        }
        walk(child, d->d_name, depth + 1);
    }
    closedir(dp);
}

static void usage(const char *prog) {
    fprintf(stderr, "usage: %s [DIR] [-name PATTERN] [-type f|d|l] [-maxdepth N]\n"
                    "       [-mindepth N] [-size [+|-]N[c|k|M]] [-count]\n", prog);
    exit(2);
}

static long parse_long(const char *s, const char *prog) {
    char *end;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (*s == '\0' || *end != '\0' || v < 0 || errno) usage(prog);
    return v;
}

int main(int argc, char *argv[]) {
    const char *root = ".";
    int i = 1;
    if (i < argc && argv[i][0] != '-')
        root = argv[i++];
    for (; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-count") == 0) { opt_count = 1; continue; }
        if (i + 1 >= argc) usage(argv[0]);
        const char *v = argv[++i];
        if (strcmp(a, "-name") == 0) {
            opt_name = v;
        } else if (strcmp(a, "-type") == 0) {
            if (strlen(v) != 1 || !strchr("fdl", v[0])) usage(argv[0]);
            opt_type = v[0];
        } else if (strcmp(a, "-maxdepth") == 0) {
            opt_maxdepth = parse_long(v, argv[0]);
        } else if (strcmp(a, "-mindepth") == 0) {
            opt_mindepth = parse_long(v, argv[0]);
        } else if (strcmp(a, "-size") == 0) {
            size_cmp = 0;
            if (*v == '+') { size_cmp = 1; v++; }
            else if (*v == '-') { size_cmp = -1; v++; }
            char *end;
            errno = 0;
            size_val = strtoll(v, &end, 10);
            if (end == v || errno || size_val < 0) usage(argv[0]);
            if (*end == 'k') { size_val *= 1024; end++; }
            else if (*end == 'M') { size_val *= 1024 * 1024; end++; }
            else if (*end == 'c') end++;
            if (*end != '\0') usage(argv[0]);
        } else {
            usage(argv[0]);
        }
    }

    // basename of the root, for -name on depth 0 (as find does)
    const char *base = strrchr(root, '/');
    base = (base && base[1]) ? base + 1 : root;
    walk(root, base, 0);
    if (opt_count) printf("%lld\n", nmatch);
    return status;
}
