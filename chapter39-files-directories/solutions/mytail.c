// mytail.c -- Chapter 39, Q3: print the last N lines of a file.
//
//   usage: mytail -N FILE        (as in the book, e.g. mytail -5 notes.txt)
//          mytail -n N FILE      (the modern tail(1) spelling)
//
// Efficient: stat() gives the file size, then we lseek() to the last
// block and read() blocks *backwards* counting '\n' until N lines have
// been found. Only that tail of the file is ever read, so a 1 GB file
// costs the same as a 1 KB one. Then we lseek() to the first byte of the
// first wanted line and copy forward to the end.
//
// Like tail(1), a final '\n' ends the last line rather than starting an
// empty one, and a last line without a '\n' still counts as a line.
//
// Set MYTAIL_STATS=1 to print how many read() calls / bytes were used.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BLOCK 4096

static long nreads, nbytes;

static ssize_t read_full(int fd, char *buf, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, buf + got, n - got);
        nreads++;
        if (r < 0) { if (errno == EINTR) continue; return -1; }
        if (r == 0) break;
        nbytes += r;
        got += r;
    }
    return got;
}

static void usage(const char *prog) {
    fprintf(stderr, "usage: %s -N FILE   or   %s -n N FILE\n", prog, prog);
    exit(2);
}

static long parse_count(const char *s, const char *prog) {
    char *end;
    errno = 0;
    long n = strtol(s, &end, 10);
    if (*s == '\0' || *end != '\0' || n < 0 || errno) usage(prog);
    return n;
}

int main(int argc, char *argv[]) {
    long want;
    const char *path;
    if (argc == 3 && argv[1][0] == '-' && strcmp(argv[1], "-n") != 0) {
        want = parse_count(argv[1] + 1, argv[0]);
        path = argv[2];
    } else if (argc == 4 && strcmp(argv[1], "-n") == 0) {
        want = parse_count(argv[2], argv[0]);
        path = argv[3];
    } else {
        usage(argv[0]);
    }

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "mytail: cannot open '%s': %s\n", path, strerror(errno));
        return 1;
    }
    struct stat sb;
    if (fstat(fd, &sb) != 0) { perror("mytail: stat"); return 1; }
    if (!S_ISREG(sb.st_mode)) {
        fprintf(stderr, "mytail: '%s' is not a regular file\n", path);
        return 1;
    }

    off_t size = sb.st_size;
    off_t start = 0;          // offset of the first byte to print
    char buf[BLOCK];

    if (want == 0 || size == 0) {
        start = size;
    } else {
        // Walk backwards one block at a time. 'end' is the end of the part
        // not yet scanned. We are looking for the want-th '\n' from the end,
        // not counting a '\n' that is the very last byte of the file.
        off_t end = size;
        long found = 0;
        int done = 0;
        int first = 1;
        while (end > 0 && !done) {
            off_t blk = end >= BLOCK ? end - BLOCK : 0;
            size_t len = end - blk;
            if (lseek(fd, blk, SEEK_SET) < 0) { perror("mytail: lseek"); return 1; }
            if (read_full(fd, buf, len) != (ssize_t)len) {
                fprintf(stderr, "mytail: short read\n");
                return 1;
            }
            ssize_t i = len - 1;
            if (first) {
                if (buf[i] == '\n') i--;  // trailing newline ends the last line
                first = 0;
            }
            for (; i >= 0; i--) {
                if (buf[i] == '\n' && ++found == want) {
                    start = blk + i + 1;  // wanted lines begin after this '\n'
                    done = 1;
                    break;
                }
            }
            end = blk;
        }
        // if we reached the start of the file, everything is printed (start = 0)
    }

    if (lseek(fd, start, SEEK_SET) < 0) { perror("mytail: lseek"); return 1; }
    ssize_t r;
    while (nreads++, (r = read(fd, buf, sizeof buf)) > 0) {
        nbytes += r;
        if (write(STDOUT_FILENO, buf, r) != r) { perror("mytail: write"); return 1; }
    }
    if (r < 0) { perror("mytail: read"); return 1; }
    close(fd);

    if (getenv("MYTAIL_STATS"))
        fprintf(stderr, "mytail: file size %lld bytes, %ld read() calls, %ld bytes read\n",
                (long long)size, nreads, nbytes);
    return 0;
}
