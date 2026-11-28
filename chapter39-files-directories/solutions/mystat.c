// mystat.c -- Chapter 39, Q1: a small version of stat(1).
//
//   usage: mystat FILE...
//
// Calls lstat() on each argument (lstat, so that a symbolic link is
// described itself rather than the file it points to) and prints the
// fields of struct stat.
#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#ifdef __APPLE__               // also builds on macOS, for the APFS experiment
#define st_atim st_atimespec
#define st_mtim st_mtimespec
#define st_ctim st_ctimespec
#else
#include <sys/sysmacros.h>     // major(), minor() on Linux
#endif

static const char *type_name(mode_t m) {
    if (S_ISREG(m))  return "regular file";
    if (S_ISDIR(m))  return "directory";
    if (S_ISLNK(m))  return "symbolic link";
    if (S_ISCHR(m))  return "character device";
    if (S_ISBLK(m))  return "block device";
    if (S_ISFIFO(m)) return "fifo";
    if (S_ISSOCK(m)) return "socket";
    return "unknown";
}

// "drwxr-xr-x" style string, including setuid/setgid/sticky bits.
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

static void print_time(const char *label, struct timespec ts) {
    char buf[64];
    struct tm tm;
    localtime_r(&ts.tv_sec, &tm);
    strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
    printf("%s: %s.%09ld\n", label, buf, ts.tv_nsec);
}

static int do_stat(const char *path) {
    struct stat sb;
    if (lstat(path, &sb) != 0) {
        fprintf(stderr, "mystat: cannot stat '%s': %s\n", path, strerror(errno));
        return 1;
    }

    char mode[11];
    mode_string(sb.st_mode, mode);
    struct passwd *pw = getpwuid(sb.st_uid);
    struct group  *gr = getgrgid(sb.st_gid);

    printf("  File: %s", path);
    if (S_ISLNK(sb.st_mode)) {
        char target[4096];
        ssize_t n = readlink(path, target, sizeof target - 1);
        if (n >= 0) { target[n] = '\0'; printf(" -> %s", target); }
    }
    printf("\n");
    printf("  Size: %-12lld Blocks: %-10lld IO Block: %-6ld %s\n",
           (long long)sb.st_size, (long long)sb.st_blocks,
           (long)sb.st_blksize, type_name(sb.st_mode));
    printf("Device: %u,%u\tInode: %-12llu Links: %lu\n",
           major(sb.st_dev), minor(sb.st_dev),
           (unsigned long long)sb.st_ino, (unsigned long)sb.st_nlink);
    printf("Access: (%04o/%s)  Uid: (%5u/%8s)   Gid: (%5u/%8s)\n",
           (unsigned)(sb.st_mode & 07777), mode,
           (unsigned)sb.st_uid, pw ? pw->pw_name : "?",
           (unsigned)sb.st_gid, gr ? gr->gr_name : "?");
    print_time("Access", sb.st_atim);
    print_time("Modify", sb.st_mtim);
    print_time("Change", sb.st_ctim);
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s FILE...\n", argv[0]);
        return 1;
    }
    int rc = 0;
    for (int i = 1; i < argc; i++)
        rc |= do_stat(argv[i]);
    return rc;
}
