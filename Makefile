# Unofficial SNOWSKY DISC 2.73 starter. No host MIPS sysroot needed.
CLANG ?= clang
LLD ?= ld.lld
TARGET := --target=mipsel-linux-gnu -march=mips32r2 -mabi=32 -mhard-float -mfp64 -mnan=2008 -fPIC
CFLAGS := -std=c11 -Os -ffreestanding -fno-stack-protector -Wall -Wextra -Werror -Iinclude
NAME := disc-hello-world-applet
APP := card/$(NAME)
REV := 1eda2e180b2697ed3a9184ac67c79c9ded631c1f
BASE := https://raw.githubusercontent.com/linuxct/snowsky-disc-firmware-archive/$(REV)
LIBC := .build/libc-2.29.so

.PHONY: all hello clean
all: hello
hello: $(APP)/$(NAME) $(APP)/app.json

.build $(APP):
	mkdir -p $@

# Optionally use a local checkout of the exact 2.73 filesystem: make ROOTFS=/path
$(LIBC): REL := lib/libc-2.29.so
$(LIBC): SHA := fb2c85aa7e6933d9ce92530427b8272a9dbfad300696e995b542b93f5fb228b6
$(LIBC): | .build
	$(if $(ROOTFS),cp "$(ROOTFS)/$(REL)" $@.tmp,curl -fsSL "$(BASE)/$(REL)" -o $@.tmp)
	printf '%s  %s\n' $(SHA) $@.tmp | sha256sum -c -
	mv $@.tmp $@

.build/main.o: $(NAME)/main.c include/display.h Makefile | .build
	$(CLANG) $(TARGET) $(CFLAGS) -c $< -o $@

.build/display.o: display.c include/display.h Makefile | .build
	$(CLANG) $(TARGET) $(CFLAGS) -c $< -o $@

.build/start.o: start.S Makefile | .build
	$(CLANG) $(TARGET) -c $< -o $@

$(APP)/$(NAME): .build/start.o .build/display.o .build/main.o $(LIBC) | $(APP)
	$(LLD) -m elf32ltsmip -e __start --export-dynamic-symbol=_IO_stdin_used \
		--dynamic-linker /lib/ld-linux-mipsn8.so.1 -o $@ $^
	chmod 755 $@

$(APP)/app.json: $(NAME)/app.json | $(APP)
	cp $< $@

clean:
	rm -rf .build $(APP)
