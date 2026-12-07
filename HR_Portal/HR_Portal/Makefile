# HR Triage Engine - build file
# Linux / WSL / macOS: make          Windows: run from an MSYS2 MinGW shell (or use WSL)
CC      ?= gcc
CFLAGS  = -std=gnu11 -Wall -Wextra -O2 -Isrc
LDLIBS  =
EXE     =
ifeq ($(OS),Windows_NT)
  LDLIBS = -lws2_32
  EXE    = .exe
endif

CORE = scoring heap hashtable validators persistence ticket_service scenarios auth json_out
CORE_OBJ  = $(addprefix build/,$(addsuffix .o,$(CORE)))
SRV_OBJ   = build/routes.o build/main.o
CON_OBJ   = build/console_main.o
TESTS     = test_scoring test_hashtable test_heap test_service

all: server console

build:
	mkdir -p build

build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@

server: build/hrtriage$(EXE)
build/hrtriage$(EXE): $(CORE_OBJ) $(SRV_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

console: build/hrconsole$(EXE)
build/hrconsole$(EXE): $(CORE_OBJ) $(CON_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

build/test_%$(EXE): tests/test_%.c $(CORE_OBJ) | build
	$(CC) $(CFLAGS) -o $@ $< $(CORE_OBJ) $(LDLIBS)

test: $(addprefix build/,$(addsuffix $(EXE),$(TESTS)))
	@for t in $(TESTS); do echo "== $$t =="; ./build/$$t$(EXE) || exit 1; done
	@echo "ALL TESTS PASSED"

# AddressSanitizer + UBSan build of the server and all tests (finds leaks and bad frees)
debug: clean
	$(MAKE) CFLAGS="$(CFLAGS) -g -O0 -fsanitize=address,undefined" all test

run: server
	./build/hrtriage$(EXE)

clean:
	rm -rf build
