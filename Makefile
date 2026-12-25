# make             build it, to try things out
# make release     the program as players get it, with SDL inside
# make test        checks that need no copy of the game
# make check-game  the others; GAME=path/to/GAME.BLB
CC32  ?= $(shell command -v port-cc || echo gcc)
MODS  ?= all
BUILD ?= build
SDL   ?= build-sdl
CMAKE  = cmake -S port -G Ninja -DCMAKE_C_COMPILER="$(CC32)" -DMODS="$(MODS)"

.PHONY: all run release test check-game clean
all:
	$(CMAKE) -B $(BUILD) -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(BUILD)

run: all
	$(BUILD)/skullmonkeys

release:
	CC="$(CC32)" tools/build_sdl.sh $(SDL)
	PORT_PKG_CONFIG_PATH="$(CURDIR)/$(SDL)/lib/pkgconfig" $(CMAKE) -B $(BUILD)-release -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_C_FLAGS_RELEASE=-O2 -DCMAKE_CXX_FLAGS_RELEASE=-O2 -DPORT_STATIC_SDL=ON -DPORT_VERSION="$(VERSION)"
	cmake --build $(BUILD)-release

test: all
	python3 tools/sync_game.py --check
	python3 mods/mods.py check
	python3 tools/check_build.py $(BUILD)/skullmonkeys

check-game: all
	@test -n "$(GAME)" || { echo "make check-game GAME=path/to/GAME.BLB"; exit 2; }
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_replays.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_phantoms.py $(BUILD)/skullmonkeys

clean:
	rm -rf $(BUILD) $(BUILD)-release $(SDL)
