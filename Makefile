PREFIX ?= $(HOME)/.local
CC ?= clang
CFLAGS ?= -O2 -Wall -Wextra
LDFLAGS += -framework ApplicationServices -framework Carbon

send-combo: src/send-combo.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

install: send-combo
	install -d $(PREFIX)/bin
	install -m 755 send-combo $(PREFIX)/bin/send-combo

test: send-combo
	sh tests/run.sh ./send-combo

clean:
	rm -f send-combo

.PHONY: install test clean
