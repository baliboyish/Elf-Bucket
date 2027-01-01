PS5_HOST ?= ps5
PS5_PORT ?= 9021
ifdef PS5_PAYLOAD_SDK
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
else
    $(error PS5_PAYLOAD_SDK is undefined)
endif
ELF := elf-bucket.elf
CFLAGS := -Wall -Werror -Os
# NO -lSceAppInstUtil (v0.4.3): static DT_NEEDED on it made the
# whole ELF STOP before main/server on FW 14.00 (v0.4.2 console
# test). Tile registration (src/tile.h) is fully dynamic: load
# the sprx in a detached thread after listen, resolve by NID.
# Auto-open TV browser on start: OFF by default (v0.4.4, user
# decision 1 Jan 2027). Starting from Payload Manager only starts
# the server + notification; the Media tile icon (ELFB00001
# deeplink) is the door that opens the UI. The tile registers
# dynamically on first run (src/tile.h, proven v0.4.3).
# Legacy auto-open variant: make AUTO_BROWSER=1
AUTO_BROWSER ?= 0
ifeq ($(AUTO_BROWSER),1)
CFLAGS += -DEB_AUTO_BROWSER=1
endif
# ALWAYS link SceSystemService/SceUserService (v0.4.5): v0.4.4
# dropped them together with auto-browser and the tile thread
# then STOPped inside sceKernelLoadStartModule(AppInstUtil)
# before logging a return (fresh-install console test, 1 Jan
# 2027; process STOP, port 8717 dead). v0.4.3, which registered
# the tile cleanly (InstallAll rc=0), had both as DT_NEEDED and
# UserService initialized before registration. Keep that proven
# load environment; not auto-opening the browser is behaviour,
# not a reason to change the link line.
CFLAGS += -lSceSystemService -lSceUserService
all: $(ELF)
src/ui.h: assets/ui.html
	python3 -c "import pathlib; d=pathlib.Path('assets/ui.html').read_bytes(); \
open('src/ui.h','w').write('static const char EB_UI_HTML[] = {' + ','.join(str(b) for b in d) + ',0};\n')"
$(ELF): src/main.c src/core.h src/sha256.h src/ui.h src/tile.h src/tile_icon.h src/qrcodegen.c src/qrcodegen.h
	$(CC) $(CFLAGS) -Isrc -o $@ src/main.c src/qrcodegen.c
clean:
	rm -f $(ELF) src/ui.h
# NOTE: no test/deploy target on purpose. Sending to a console happens
# only with the user present and explicit gas.
debug: elf-bucket-debug.elf
elf-bucket-debug.elf: src/main.c src/core.h src/sha256.h src/ui.h src/tile.h src/tile_icon.h src/qrcodegen.c src/qrcodegen.h
	$(CC) $(CFLAGS) -DEB_DEBUG=1 -Isrc -o $@ src/main.c src/qrcodegen.c
