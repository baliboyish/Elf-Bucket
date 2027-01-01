PS5_HOST ?= ps5
PS5_PORT ?= 9021
ifdef PS5_PAYLOAD_SDK
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
else
    $(error PS5_PAYLOAD_SDK is undefined)
endif
ELF := elf-bucket.elf
CFLAGS := -Wall -Werror -Os -lSceAppInstUtil
# -lSceAppInstUtil: merged Media tile (src/tile.h) statically imports
# only Initialize/Terminate/AppInstallAll (itsPLK pattern); TitleDir
# is resolved dynamically, never a static import (FW 12+).
# Auto-open TV browser on start: ON by default (Payload Manager door,
# user decision 31 Dec after the Media tile did not register).
# Server-only variant: make AUTO_BROWSER=0
AUTO_BROWSER ?= 1
ifeq ($(AUTO_BROWSER),1)
CFLAGS += -DEB_AUTO_BROWSER=1 -lSceSystemService -lSceUserService
endif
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
