# grove - needs only a C17 compiler and make.
#   make            the grove executable            (bin/grove)
#   make scenes     one executable per scene        (bin/grove-<scene>)
#   make test       unit and terminal tests         (use -j to run them in parallel)
#   make gallery    offline preview page            (gallery/index.html)
#   make measure    CPU and memory per scene, in a real pseudo-terminal
#   make web        grove as a web page             (bin/grove.html), needs Zig: make web ZIG=path/to/zig

CC      ?= cc
CFLAGS  ?= -O2
LDFLAGS ?= -static -s
BUILD   ?= build
PREFIX  ?= $(HOME)/.local

STD   := -std=c17 -Wall -Wextra -Wpedantic -Wshadow -ffunction-sections -fdata-sections
# Several cells at a time. Nothing here changes a result: only errno and floating-point traps, which
# grove never looks at, are given up for it. Clang does not know the last option, nor need it.
FAST  := -ftree-vectorize -fno-trapping-math -fno-math-errno \
         $(shell $(CC) -fvect-cost-model=dynamic -E - </dev/null >/dev/null 2>&1 && echo -fvect-cost-model=dynamic)
LINK   = $(CC) $(LDFLAGS) -Wl,--gc-sections

SCENES := fire rain storm ocean fireflies night aurora snow lake clouds pond desert cave deep
LIB    := $(addprefix $(BUILD)/,core.o scenery.o sky.o glass.o output.o settings.o launcher.o)
ART    := $(SCENES:%=$(BUILD)/scenes/%.o)
ALL    := $(LIB) $(ART) $(BUILD)/registry.o
TTY    := lifecycle resize suspend signals hangup keys launcher settings options pipe

.PHONY: all scenes everything test gallery measure web install clean $(SCENES:%=test-%) $(TTY:%=tty-%) test-core
all: bin/grove
scenes: $(SCENES:%=bin/grove-%)
everything: all scenes gallery

bin/grove: $(BUILD)/main.o $(ALL)
	@mkdir -p bin
	$(LINK) $^ -lm -o $@

bin/grove-%: $(BUILD)/main.o $(LIB) $(BUILD)/scenes/%.o $(BUILD)/only-%.o
	@mkdir -p bin
	$(LINK) $^ -lm -o $@

$(BUILD)/only-%.o: src/registry.c src/grove.h
	@mkdir -p $(@D)
	$(CC) $(STD) $(CFLAGS) -DGROVE_ONLY=$* -c $< -o $@

$(BUILD)/sky.o: src/shapes.inc
$(BUILD)/launcher.o: src/tiles.inc
$(BUILD)/%.o: src/%.c src/grove.h src/output.h src/launcher.h src/settings.h
	@mkdir -p $(@D)
	$(CC) $(STD) $(FAST) $(CFLAGS) -c $< -o $@

$(BUILD)/test_core: tests/test_core.c $(ALL)
	$(CC) $(STD) $(CFLAGS) -Isrc $^ $(LDFLAGS) -lm -o $@
$(BUILD)/test_tty: tests/test_tty.c
	@mkdir -p $(@D)
	$(CC) $(STD) $(CFLAGS) $^ $(LDFLAGS) -o $@
$(BUILD)/gallery: tools/gallery.c $(ALL)
	$(CC) $(STD) $(CFLAGS) -Isrc $^ $(LDFLAGS) -lm -o $@
$(BUILD)/measure: tools/measure.c
	@mkdir -p $(@D)
	$(CC) $(STD) $(CFLAGS) $^ $(LDFLAGS) -o $@

test: test-core $(SCENES:%=test-%) $(TTY:%=tty-%)
	@echo "all tests passed"
test-core: $(BUILD)/test_core
	@$<
$(SCENES:%=test-%): test-%: $(BUILD)/test_core
	@$< $*
$(TTY:%=tty-%): tty-%: $(BUILD)/test_tty bin/grove
	@$< bin/grove $*

gallery: $(BUILD)/gallery tools/gallery.html
	@mkdir -p gallery
	$< tools/gallery.html gallery/index.html

measure: $(BUILD)/measure bin/grove
	$< bin/grove

# The launcher and the scenes for a browser, in one file that loads nothing else.
ZIG ?= zig
WEB := web/web.c $(addprefix src/,core.c scenery.c sky.c glass.c launcher.c registry.c) $(SCENES:%=src/scenes/%.c)
web: bin/grove.html
bin/grove.html: $(WEB) web/page.html web/font.ttf src/grove.h src/launcher.h src/settings.h src/shapes.inc src/tiles.inc
	@mkdir -p bin $(BUILD)
	$(ZIG) cc -target wasm32-wasi -mexec-model=reactor $(STD) -O2 -msimd128 -s $(WEB) -o $(BUILD)/grove.wasm
	base64 $(BUILD)/grove.wasm > $(BUILD)/wasm.b64
	{ printf 'data:font/ttf;base64,'; base64 web/font.ttf | tr -d '\n'; echo; } > $(BUILD)/font.b64
	sed -e '/^@WASM@$$/{r $(BUILD)/wasm.b64' -e 'd;}' -e '/^@FONT@$$/{r $(BUILD)/font.b64' -e 'd;}' web/page.html > $@

install: bin/grove
	install -Dm755 bin/grove $(PREFIX)/bin/grove

clean:
	rm -rf $(BUILD)
