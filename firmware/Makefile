# make            build both boards into build/
# make test       run the logic on this computer against a simulated board
# make emulate    run the compiled programs on an emulated chip (needs Python's unicorn)
# make flash-mini, make flash-midi    program a board with a WCH-LinkE

CH32FUN_REV := b199fa5163743c5fdc7105207fcb2e3ec694a434
CH32FUN ?= build/ch32fun

PREFIX ?= $(firstword $(foreach p,riscv64-unknown-elf riscv64-none-elf riscv32-none-elf riscv-none-elf riscv64-elf,\
	$(if $(shell command -v $(p)-gcc),$(p))) riscv64-unknown-elf)
HOSTCC ?= cc

# Debian and Ubuntu keep the C headers here; other toolchains find their own.
NEWLIB ?= $(wildcard /usr/include/newlib)

BOARDS := mini midi
SHARED := button i2c pd settings
WARN := -std=gnu11 -Wall -Wextra

ARCH := -march=rv32ec -mabi=ilp32e
CFLAGS := $(WARN) $(ARCH) -Os -g -flto -ffunction-sections -fdata-sections \
	-fno-tree-loop-distribute-patterns -msmall-data-limit=8 -DCH32V003 \
	-Isrc -isystem $(CH32FUN)/ch32fun $(NEWLIB:%=-isystem %) $(EXTRA_CFLAGS)
# ch32fun ships a libgcc for this core, for toolchains built without one.
LDFLAGS := -L$(CH32FUN)/misc -nostdlib -static-libgcc -T ch32v003.ld -Wl,--gc-sections -Wl,--print-memory-usage

DEVICE_SRC := src/main.c src/hw.c $(SHARED:%=src/%.c)
HEADERS := $(wildcard src/*.h) $(wildcard tests/*.h)

.SECONDARY:
.PHONY: all test emulate clean $(BOARDS:%=flash-%)
all: $(BOARDS:%=build/%.bin)

# Fetched once, at a fixed commit.
$(CH32FUN)/ch32fun/ch32fun.c:
	git init -q $(CH32FUN)
	git -C $(CH32FUN) fetch -q --depth 1 https://github.com/cnlohr/ch32fun $(CH32FUN_REV)
	git -C $(CH32FUN) checkout -q FETCH_HEAD

build/%.elf: src/%.c $(DEVICE_SRC) $(HEADERS) ch32v003.ld $(CH32FUN)/ch32fun/ch32fun.c
	@mkdir -p build
	$(PREFIX)-gcc $(CFLAGS) -DBOARD_$(shell echo $* | tr a-z A-Z) -c -w -o build/$*-ch32fun.o $(CH32FUN)/ch32fun/ch32fun.c
	$(PREFIX)-gcc $(CFLAGS) -DBOARD_$(shell echo $* | tr a-z A-Z) $(LDFLAGS) -Wl,-Map=build/$*.map \
		-o $@ $< $(DEVICE_SRC) build/$*-ch32fun.o -lgcc

build/%.bin: build/%.elf
	$(PREFIX)-objcopy -O binary $< $@

test: $(BOARDS:%=build/test_%)
	build/test_mini
	build/test_midi

build/test_%: tests/test_%.c tests/sim.c src/%.c $(SHARED:%=src/%.c) $(HEADERS)
	@mkdir -p build
	$(HOSTCC) $(WARN) -g -O1 -fsanitize=address,undefined -Isrc -Itests -o $@ $(filter %.c,$^) -lm

PYTHON ?= python3
emulate: $(BOARDS:%=build/%.bin)
	$(PYTHON) tests/emulate.py $^

MINICHLINK ?= $(CH32FUN)/minichlink/minichlink
$(CH32FUN)/minichlink/minichlink: $(CH32FUN)/ch32fun/ch32fun.c
	$(MAKE) -C $(CH32FUN)/minichlink minichlink

$(BOARDS:%=flash-%): flash-%: build/%.bin $(MINICHLINK)
	$(MINICHLINK) -w $< flash -b

clean:
	rm -f build/*.elf build/*.bin build/*.map build/*.o build/test_*
