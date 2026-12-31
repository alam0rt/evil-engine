# make             build it, to try things out
# make release     the program as players get it, with SDL inside; tools/pack_release.sh takes its symbols out
# make test        checks that need no copy of the game
# make net         evil-net beside the game, for its network page; needs cargo
# make check-game  the others; GAME=path/to/GAME.BLB
# make check-sanitize  plays with gcc's sanitizers; GAME=path/to/GAME.BLB, JOBS=how many at once
# make check-psx   which mods run on a PlayStation; LAB=breaking-the-mold, built; DISC=image; needs pcsx-redux
# make BITS=64     a 64-bit program, in build64; not with `release`. It needs a 64-bit SDL (PORT_PKG_CONFIG_PATH).
CC32  ?= $(shell command -v port-cc || echo gcc)
MODS  ?= all
BITS  ?= 32
BUILD ?= build$(BITS:32=)
SDL   ?= build-sdl
CMAKE  = cmake -S port -G Ninja -DCMAKE_C_COMPILER="$(CC32)" -DMODS="$(MODS)" -DBITS=$(BITS)

.PHONY: all run release test net check-game check-psx clean
all:
	$(CMAKE) -B $(BUILD) -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(BUILD)

run: all
	$(BUILD)/skullmonkeys

release:
	CC="$(CC32)" tools/build_sdl.sh $(SDL)
	PORT_PKG_CONFIG_PATH="$(CURDIR)/$(SDL)/lib/pkgconfig" $(CMAKE) -B $(BUILD)-release -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_C_FLAGS_RELEASE="-O2 -g" -DCMAKE_CXX_FLAGS_RELEASE="-O2 -g" -DPORT_STATIC_SDL=ON -DPORT_VERSION="$(VERSION)"
	cmake --build $(BUILD)-release

# The program for lobbies and watching, beside the game. It needs cargo.
NET_TO ?= $(BUILD)/evil-net
net:
	cd net && cargo build --release --locked -p evil-net $(if $(NET_TARGET),--target $(NET_TARGET))
	install -D net/target/$(if $(NET_TARGET),$(NET_TARGET)/)release/evil-net $(NET_TO)

test: all
	python3 tools/sync_game.py --check
	python3 mods/mods.py check
	python3 tools/check_build.py $(BUILD)/skullmonkeys

check-game: all
	@test -n "$(GAME)" || { echo "make check-game GAME=path/to/GAME.BLB"; exit 2; }
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_replays.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_phantoms.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_files.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_custom.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_evil.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_fall.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_modes.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_reach.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_network.py $(BUILD)/skullmonkeys
	python3 tools/check_stages.py $(BUILD)/skullmonkeys "$(abspath $(GAME))"
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_psx_effects.py $(BUILD)/skullmonkeys
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_vapour.py $(BUILD)/skullmonkeys

# The same with gcc's sanitizers, for mistakes that do not show; what they find and what not: port/README.md.
# Nix adds options to the compiler that hide some of them, NIX_HARDENING_ENABLE takes those out.
.PHONY: check-sanitize
check-sanitize: export NIX_HARDENING_ENABLE =
check-sanitize:
	@test -n "$(GAME)" || { echo "make check-sanitize GAME=path/to/GAME.BLB"; exit 2; }
	$(CMAKE) -B $(BUILD)-sanitize -DCMAKE_BUILD_TYPE=Debug -DPORT_SANITIZE=address,undefined
	cmake --build $(BUILD)-sanitize $(if $(JOBS),-j$(JOBS))
	SKULLMONKEYS_BLB="$(abspath $(GAME))" python3 tools/check_sanitize.py $(BUILD)-sanitize/skullmonkeys \
	    --out $(BUILD)-sanitize/checks $(if $(JOBS),--jobs $(JOBS))

check-psx:
	@test -n "$(LAB)" -a -n "$(DISC)" || { echo "make check-psx LAB=path/to/breaking-the-mold DISC=image"; exit 2; }
	python3 tools/check_psx.py "$(LAB)" --disc "$(DISC)" $(if $(EMULATOR),--emulator "$(EMULATOR)")

clean:
	rm -rf $(BUILD) $(BUILD)-release $(BUILD)-psx $(BUILD)-sanitize $(SDL)
