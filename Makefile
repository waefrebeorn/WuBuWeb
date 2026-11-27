# WuBuWeb -- C11, no dependencies beyond libc.
CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -g -Wall -Wextra -Wno-unused-parameter -Iinclude
SRC      = src/wubu_url.c src/wubu_http.c src/wubu_html.c
TEST     = tests/wubu_web_test.c

all: wubuweb-test

wubuweb-test: $(SRC) $(TEST)
	$(CC) $(CFLAGS) $(SRC) $(TEST) -o $@

test: wubuweb-test
	./wubuweb-test

clean:
	rm -f wubuweb-test

.PHONY: all test clean
