CC     = gcc
CFLAGS = -Wall -Wextra -O2

PROGS = mystat myls mytail myfind

all: $(PROGS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $<

test: all
	./test.sh

clean:
	rm -f $(PROGS)

.PHONY: all test clean
