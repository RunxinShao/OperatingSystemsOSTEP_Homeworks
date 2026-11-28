// myls.c -- Chapter 39, Q2: list the files in a directory.
//
//   usage: myls [-l] [-a] [DIR]
//
//   (no flag)  print the names, one per line
//   -l         long format: mode, links, owner, group, size, mtime, name
//   -a         also show names that start with '.'
//   DIR        directory to list; default is the current working directory
//              (found with getcwd()). A non-directory is listed by itself.
//
// Names are sorted bytewise, so the output matches `LC_ALL=C ls -1` and
// `LC_ALL=C ls -l`.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <unistd.h>

struct entry {
    char *name;
    struct stat sb;
    int ok;              // lstat succeeded
};

static int cmp_entry(const void *a, const void *b) {
    return strcmp(((const struct entry *)a)->name, ((const struct entry *)b)->name);
}

static void mode_string(mode_t m, char out[11]) {
    out[0] = S_ISDIR(m) ? 'd' : S_ISLNK(m) ? 'l' : S_ISCHR(m) ? 'c' :
             S_ISBLK(m) ? 'b' : S_ISFIFO(m) ? 'p' : S_ISSOCK(m) ? 's' : '-';
    const char *rwx = "rwxrwxrwx";
    for (int i = 0; i < 9; i++)
        out[1 + i] = (m & (1 << (8 - i))) ? rwx[i] : '-';
    if (m & S_ISUID) out[3] = (m & S_IXUSR) ? 's' : 'S';
    if (m & S_ISGID) out[6] = (m & S_IXGRP) ? 's' : 'S';
    if (m & S_ISVTX) out[9] = (m & S_IXOTH) ? 't' : 'T';
    out[10] = '\0';
}

static const char *user_name(uid_t uid, char *buf, size_t n) {
    struct passwd *pw = getpwuid(uid);
    if (pw) return pw->pw_name;
    snprintf(buf, n, "%u", (unsigned)uid);
    return buf;
}

static const char *group_name(gid_t gid, char *buf, size_t n) {
    struct group *gr = getgrgid(gid);
    if (gr) return gr->gr_name;
    snprintf(buf, n, "%u", (unsigned)gid);
    return buf;
}

// Like ls: "Nov 27 14:03" for recent files, "Nov 27  2025" for files more
// than six months old (or in the future).
static void time_string(time_t t, char *buf, size_t n) {
    struct tm tm;
    localtime_r(&t, &tm);
    time_t now = time(NULL);
    const time_t six_months = 365 * 24 * 3600 / 2;
    if (t > now - six_months && t <= now)
        strftime(buf, n, "%b %e %H:%M", &tm);
    else
        strftime(buf, n, "%b %e  %Y", &tm);
}

static int ndigits(unsigned long long x) {
    int d = 1;
    while (x >= 10) { x /= 10; d++; }
    return d;
}

// Print entries[0..n). dir is the directory they live in ("" for a file
// operand), needed to readlink() symbolic links.
static void print_entries(struct entry *e, size_t n, const char *dir, int lflag,
                          int show_total) {
    if (!lflag) {
        for (size_t i = 0; i < n; i++)
            printf("%s\n", e[i].name);
        return;
    }

    // first pass: column widths and the "total" line
    int wl = 1, wu = 1, wg = 1, ws = 1, wmaj = 0, wmin = 0;
    unsigned long long blocks = 0;
    char ub[32], gb[32];
    for (size_t i = 0; i < n; i++) {
        if (!e[i].ok) continue;
        struct stat *s = &e[i].sb;
        blocks += s->st_blocks;
        int w;
        if ((w = ndigits(s->st_nlink)) > wl) wl = w;
        if ((w = (int)strlen(user_name(s->st_uid, ub, sizeof ub))) > wu) wu = w;
        if ((w = (int)strlen(group_name(s->st_gid, gb, sizeof gb))) > wg) wg = w;
        if (S_ISCHR(s->st_mode) || S_ISBLK(s->st_mode)) {
            // devices show "major, minor", each in its own aligned column
            if ((w = ndigits(major(s->st_rdev))) > wmaj) wmaj = w;
            if ((w = ndigits(minor(s->st_rdev))) > wmin) wmin = w;
        } else if ((w = ndigits(s->st_size)) > ws) {
            ws = w;
        }
    }
    if (wmaj && wmaj + 2 + wmin > ws)
        ws = wmaj + 2 + wmin;
    if (wmaj)                              // sizes line up with the minor column
        wmin = ws - wmaj - 2;
    // st_blocks counts 512-byte units; ls reports 1024-byte units
    if (show_total)
        printf("total %llu\n", (blocks + 1) / 2);

    // second pass: the lines
    for (size_t i = 0; i < n; i++) {
        if (!e[i].ok) continue;
        struct stat *s = &e[i].sb;
        char mode[11], tbuf[32], size[48];
        mode_string(s->st_mode, mode);
        time_string(s->st_mtime, tbuf, sizeof tbuf);
        if (S_ISCHR(s->st_mode) || S_ISBLK(s->st_mode))
            snprintf(size, sizeof size, "%*u, %*u", wmaj, major(s->st_rdev),
                     wmin, minor(s->st_rdev));
        else
            snprintf(size, sizeof size, "%lld", (long long)s->st_size);
        printf("%s %*lu %-*s %-*s %*s %s %s", mode, wl, (unsigned long)s->st_nlink,
               wu, user_name(s->st_uid, ub, sizeof ub),
               wg, group_name(s->st_gid, gb, sizeof gb), ws, size, tbuf, e[i].name);
        if (S_ISLNK(s->st_mode)) {
            char path[PATH_MAX], target[PATH_MAX];
            if (*dir) snprintf(path, sizeof path, "%s/%s", dir, e[i].name);
            else      snprintf(path, sizeof path, "%s", e[i].name);
            ssize_t k = readlink(path, target, sizeof target - 1);
            if (k >= 0) { target[k] = '\0'; printf(" -> %s", target); }
        }
        printf("\n");
    }
}

int main(int argc, char *argv[]) {
    int lflag = 0, aflag = 0, c;
    while ((c = getopt(argc, argv, "la")) != -1) {
        switch (c) {
        case 'l': lflag = 1; break;
        case 'a': aflag = 1; break;
        default:
            fprintf(stderr, "usage: %s [-l] [-a] [DIR]\n", argv[0]);
            return 2;
        }
    }
    if (argc - optind > 1) {
        fprintf(stderr, "usage: %s [-l] [-a] [DIR]\n", argv[0]);
        return 2;
    }

    char cwd[PATH_MAX];
    const char *dir;
    if (optind < argc) {
        dir = argv[optind];
    } else {
        if (getcwd(cwd, sizeof cwd) == NULL) { perror("myls: getcwd"); return 1; }
        dir = cwd;
    }

    struct stat sb;
    if (lstat(dir, &sb) != 0) {
        fprintf(stderr, "myls: cannot access '%s': %s\n", dir, strerror(errno));
        return 2;
    }
    if (!S_ISDIR(sb.st_mode)) {          // a file operand: list just that
        struct entry e = { (char *)dir, sb, 1 };
        print_entries(&e, 1, "", lflag, 0);
        return 0;
    }

    DIR *dp = opendir(dir);
    if (dp == NULL) {
        fprintf(stderr, "myls: cannot open directory '%s': %s\n", dir, strerror(errno));
        return 2;
    }

    size_t n = 0, cap = 64;
    struct entry *ents = malloc(cap * sizeof *ents);
    int rc = 0;
    struct dirent *d;
    errno = 0;
    while ((d = readdir(dp)) != NULL) {
        if (!aflag && d->d_name[0] == '.')
            continue;
        if (n == cap) {
            cap *= 2;
            ents = realloc(ents, cap * sizeof *ents);
            if (!ents) { perror("myls: realloc"); return 1; }
        }
        ents[n].name = strdup(d->d_name);
        ents[n].ok = 0;
        if (lflag) {                     // only -l needs the inode
            // fstatat(dirfd, name, ...) = lstat("dir/name") without
            // building the path string
            if (fstatat(dirfd(dp), d->d_name, &ents[n].sb, AT_SYMLINK_NOFOLLOW) == 0)
                ents[n].ok = 1;
            else {
                fprintf(stderr, "myls: cannot access '%s/%s': %s\n", dir, d->d_name,
                        strerror(errno));
                rc = 1;
            }
        }
        n++;
        errno = 0;                       // so only a readdir() error is seen below
    }
    if (errno != 0) { perror("myls: readdir"); rc = 1; }
    closedir(dp);

    qsort(ents, n, sizeof *ents, cmp_entry);
    print_entries(ents, n, dir, lflag, 1);

    for (size_t i = 0; i < n; i++) free(ents[i].name);
    free(ents);
    return rc;
}
