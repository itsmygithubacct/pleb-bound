CC ?= cc
PYTHON ?= python3
NM ?= nm
STRIP ?= strip
.DEFAULT_GOAL := all

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
DATADIR ?= $(PREFIX)/share/pleb-bound
DOCDIR ?= $(PREFIX)/share/doc/pleb-bound

KILIX_GAME_KIT_DIR ?= third_party/kilix-game-kit
KILIX_GAME_KIT_ROOT := $(abspath $(KILIX_GAME_KIT_DIR))
include $(KILIX_GAME_KIT_DIR)/mk/game-kit.mk

KILIX_TOP_DOWN_DIR ?= third_party/kilix-top-down-engine
include $(KILIX_TOP_DOWN_DIR)/mk/kilix-top-down.mk

KILIX_WORLD_DIR ?= third_party/kilix-world
include $(KILIX_WORLD_DIR)/mk/kilix-world.mk

KILIX_ASSETS_DIR ?= third_party/kilix-assets
include $(KILIX_ASSETS_DIR)/mk/kilix-assets.mk

KILIX_UI_DIR ?= third_party/kilix-ui
include $(KILIX_UI_DIR)/mk/kilix-ui.mk

KILIX_STORY_DIR ?= third_party/kilix-story
include $(KILIX_STORY_DIR)/mk/kilix-story.mk

KILIX_CONTENT_DIR ?= third_party/kilix-content
KILIX_GAME_TOOLS_DIR ?= third_party/kilix-game-tools
KILIX_GAME_TOOLS_ROOT := $(abspath $(KILIX_GAME_TOOLS_DIR))
KILIX_GAME_TOOLS_PYTHONPATH := $(KILIX_GAME_TOOLS_ROOT)/src:$(abspath $(KILIX_CONTENT_DIR))/src
SOUND_GENERATOR_DIR ?= ../../kilix-apps/python-sound-generator

override CPPFLAGS += -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L \
	-DPLEB_BOUND_DATA_DIR=\"$(DATADIR)\" -Ibuild \
	$(KILIX_GAME_KIT_CPPFLAGS) $(KILIX_TD_CPPFLAGS) \
	$(KILIX_WORLD_CPPFLAGS) $(KILIX_ASSETS_CPPFLAGS) \
	$(KILIX_UI_CPPFLAGS) $(KILIX_STORY_CPPFLAGS)
CFLAGS ?= -O2 -g -std=c11 -Wall -Wextra -Wpedantic
LDLIBS := $(KILIX_ASSETS_LDLIBS) $(KILIX_WORLD_LDLIBS) \
	$(KILIX_GAME_KIT_LDLIBS)
STRICT_CFLAGS := -O2 -g -std=c11 -Wall -Wextra -Wpedantic -Werror \
	-Wconversion -Wsign-conversion -Wshadow -Wformat=2
SANITIZE_CFLAGS := -O1 -g -std=c11 -Wall -Wextra -Wpedantic \
	-fsanitize=address,undefined -fno-omit-frame-pointer

BIN := pleb-bound
GAME_SRC := src/game.c $(sort $(wildcard src/game_*.c))
REPLAY_SRC := $(sort $(wildcard tests/replay_*.c))
SRC := src/main.c $(GAME_SRC) src/content.c src/cinematics.c src/render.c src/render_primitives.c \
	src/performance.c src/audio.c src/graphics.c src/profile.c \
	src/save_slots.c src/input.c src/accessibility.c src/localization.c \
	src/localization_replay.c src/release.c src/tour.c src/area_art.c src/frontend.c
OBJ := $(patsubst src/%.c,build/%.o,$(SRC)) \
	$(patsubst tests/%.c,build/%.o,$(REPLAY_SRC))
DEP := $(OBJ:.o=.d)
RENDER_NOALLOC_BIN := build/test-render-noalloc
RENDER_NOALLOC_OBJ := $(filter-out build/main.o,$(OBJ))
PLAYTHROUGH_BIN := build/test-playthrough
CAMPAIGN_SOURCE := content/campaign.json
STABLE_IDS := content/stable_ids.json
PARITY_PROFILE := packaging/full-parity.json
PARITY_VALIDATOR := tools/validate_parity.py
PRODUCTION_SCALE := packaging/production-scale.json
PRODUCTION_VALIDATOR := tools/validate_production_scale.py
CAMPAIGN_PROFILE_VALIDATOR := tools/validate_campaign_profiles.py
RELEASE_ARTIFACTS := packaging/release-artifacts.json
RELEASE_ARTIFACT_VALIDATOR := tools/validate_release_artifacts.py
RELEASE_ARCHIVE := build/dist/pleb-bound-0.3.0.tar.gz
RELEASE_READINESS := packaging/release-readiness.json
RELEASE_READINESS_VALIDATOR := tools/validate_release_readiness.py
CAMPAIGN_COMPILER := tools/compile_content.py
CAMPAIGN_HEADER := build/generated_campaign.h
LOCALE_SOURCE := content/locales/en-US.json
LOCALIZATION_COMPILER := tools/compile_localization.py
LOCALIZATION_HEADER := build/generated_localization.h

AUDIO_PROVIDER := quirky-rpg
AUDIO_STYLE_FLAG := --style
AUDIO_STYLE := suburban
AUDIO_CHECK_CUE := battle_start
AUDIO_FOLEY_MIX ?= 0.90
AUDIO_OUTPUT_DIR := assets/audio/core/$(AUDIO_STYLE)
AUDIO_MANIFEST := $(AUDIO_OUTPUT_DIR)/manifest.json
AUDIO_LEDGER := assets/audio/source-provenance.json
RUNTIME_AUDIO_MANIFEST := assets/audio/runtime/showcase/manifest.json
RUNTIME_AUDIO_VALIDATOR := tools/validate_runtime_audio.py
MUSIC_LOOP_TOOL := tools/postprocess_music_loops.py
GRAPHICS_MANIFEST := assets/graphics/manifest.json
CINEMATIC_DERIVATIVE_TOOL := tools/generate_cinematic_derivatives.py

RENDER_PERFORMANCE_MODE := --render-performance-test
ifneq ($(findstring -fsanitize,$(CFLAGS)),)
RENDER_PERFORMANCE_MODE := --render-performance-structure-test
endif

all: $(BIN)

$(BIN): $(OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
	$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB)
	$(CC) $(CFLAGS) -o $@ $(OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) \
		$(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

build/%.o: src/%.c src/game.h src/cinematics.h src/save_slots.h src/input.h \
	src/release.h \
	src/accessibility.h \
	$(KILIX_TD_PUBLIC_HEADERS) \
	$(KILIX_ASSETS_ROOT)/include/kilix_assets.h \
	$(KILIX_UI_ROOT)/include/kilix_ui.h \
	$(KILIX_STORY_ROOT)/include/kilix_story.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world.h \
	$(KILIX_WORLD_ROOT)/include/kilix_world_top_down.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

build/replay_%.o: tests/replay_%.c tests/replay_internal.h \
		src/game_internal.h src/game_save_layout.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

build/content.o: src/content.c src/content.h $(CAMPAIGN_HEADER)
build/localization.o: src/localization.c src/localization.h \
	$(LOCALIZATION_HEADER)

$(CAMPAIGN_HEADER): $(CAMPAIGN_SOURCE) $(CAMPAIGN_COMPILER) | build
	$(PYTHON) $(CAMPAIGN_COMPILER) $(CAMPAIGN_SOURCE) $@

$(LOCALIZATION_HEADER): $(LOCALE_SOURCE) $(LOCALIZATION_COMPILER) \
	$(CAMPAIGN_SOURCE) assets/graphics/cinematics/index.json \
	src/render.c $(GAME_SRC) src/game_internal.h src/game_save_layout.h \
	$(REPLAY_SRC) tests/replay_internal.h src/input.c src/accessibility.c \
	src/save_slots.c src/cinematics.c src/profile.c | build
	$(PYTHON) $(LOCALIZATION_COMPILER) --output $@

build:
	mkdir -p $@

-include $(DEP)

test: $(BIN) test-headless test-render-performance test-render-noalloc test-playthrough test-presentation test-movement-quality test-localization test-environment test-slots test-input test-accessibility test-release-readiness-quick test-audio-replay test-rolling test-battle test-field-actions test-object-roles test-field test-inventory test-service test-progression test-power test-condition test-role test-balance test-campaign-profiles test-campaign test-side-story test-enemy-ai test-fixtures test-long test-content \
	test-audio test-graphics test-cinematics test-link

test-headless: $(BIN) | build
	./$(BIN) --selftest
	./$(BIN) --render-test build/skeleton.ppm
	mkdir -p build/state-test
	./$(BIN) --save-test "$(abspath build/state-test)"
	./$(BIN) --audio-test
	./$(BIN) --graphics-test

test-render-performance: $(BIN) test-render-primitives
	./$(BIN) $(RENDER_PERFORMANCE_MODE)

build/test-render-primitives: tests/test_render_primitives.c src/render_primitives.h \
		$(RENDER_NOALLOC_OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) \
		$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) \
		$(KILIX_GAME_KIT_LIB) | build
	$(CC) $(CPPFLAGS) -Isrc $(CFLAGS) -o $@ tests/test_render_primitives.c \
		$(RENDER_NOALLOC_OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) \
		$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) \
		$(KILIX_GAME_KIT_LIB) $(LDLIBS)

test-render-primitives: build/test-render-primitives
	./build/test-render-primitives

$(PLAYTHROUGH_BIN): tests/test_playthrough.c src/game_internal.h \
		$(RENDER_NOALLOC_OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) \
		$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) \
		$(KILIX_GAME_KIT_LIB) | build
	$(CC) $(CPPFLAGS) -Isrc $(CFLAGS) -o $@ tests/test_playthrough.c \
		$(RENDER_NOALLOC_OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) \
		$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) \
		$(KILIX_GAME_KIT_LIB) $(LDLIBS)

test-playthrough: $(PLAYTHROUGH_BIN)
	./$(PLAYTHROUGH_BIN)

build/test-presentation: tests/test_presentation.c $(RENDER_NOALLOC_OBJ) \
		$(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) | build
	$(CC) $(CPPFLAGS) -Isrc $(CFLAGS) -o $@ $< $(RENDER_NOALLOC_OBJ) \
		$(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

test-presentation: build/test-presentation
	mkdir -p build/presentation
	./build/test-presentation

build/test-movement-quality: tests/test_movement_quality.c $(RENDER_NOALLOC_OBJ) \
		$(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) | build
	$(CC) $(CPPFLAGS) -Isrc $(CFLAGS) -o $@ $< $(RENDER_NOALLOC_OBJ) \
		$(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) $(LDLIBS)

test-movement-quality: build/test-movement-quality
	./build/test-movement-quality

test-localization: $(BIN) | build
	$(PYTHON) $(LOCALIZATION_COMPILER) --check \
		--output $(LOCALIZATION_HEADER)
	$(PYTHON) -m unittest -v tests/test_localization.py
	./$(BIN) --localization-replay-test

test-environment: $(BIN) | build
	$(RM) -r build/environment-test
	mkdir -p build/environment-test
	./$(BIN) --environment-replay-test \
		"$(abspath build/environment-test)"

$(RENDER_NOALLOC_BIN): tests/test_render_noalloc.c $(RENDER_NOALLOC_OBJ) \
		$(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) $(KILIX_TD_LIBS) \
		$(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) $(KILIX_GAME_KIT_LIB) | build
	$(CC) $(CPPFLAGS) -Isrc $(CFLAGS) -o $@ tests/test_render_noalloc.c \
		$(RENDER_NOALLOC_OBJ) $(KILIX_UI_LIB) $(KILIX_WORLD_LIBS) \
		$(KILIX_TD_LIBS) $(KILIX_ASSETS_LIB) $(KILIX_STORY_LIB) \
		$(KILIX_GAME_KIT_LIB) $(LDLIBS) \
		-Wl,--wrap=malloc -Wl,--wrap=calloc \
		-Wl,--wrap=realloc -Wl,--wrap=free

ifneq ($(findstring -fsanitize,$(CFLAGS)),)
test-render-noalloc:
	@echo "SKIP render-noalloc under sanitizer instrumentation"
else
test-render-noalloc: $(RENDER_NOALLOC_BIN)
	./$(RENDER_NOALLOC_BIN)
endif

test-slots: $(BIN) | build
	mkdir -p build/slot-test
	./$(BIN) --slot-replay-test "$(abspath build/slot-test)"
	$(RM) -r build/frontend-test
	mkdir -p build/frontend-test
	./$(BIN) --frontend-replay-test "$(abspath build/frontend-test)"

test-input: $(BIN) | build
	$(RM) -r build/input-test
	mkdir -p build/input-test
	./$(BIN) --input-replay-test "$(abspath build/input-test)"

test-accessibility: $(BIN) | build
	$(RM) -r build/accessibility-test
	mkdir -p build/accessibility-test
	./$(BIN) --accessibility-replay-test \
		"$(abspath build/accessibility-test)"

test-audio-replay: $(BIN)
	./$(BIN) --audio-replay-test

test-rolling: $(BIN)
	./$(BIN) --rolling-hp-replay-test

test-long: $(BIN)
	./$(BIN) --long-test 12000

test-release-readiness-quick: $(BIN) | build
	$(RM) -r build/release-readiness-quick
	mkdir -p build/release-readiness-quick
	./$(BIN) --release-readiness-quick-test \
		"$(abspath build/release-readiness-quick)"
	$(PYTHON) -m unittest -v tests/test_release_readiness.py

test-battle: $(BIN)
	./$(BIN) --battle-replay-test

test-field-actions: $(BIN)
	./$(BIN) --field-action-replay-test

test-object-roles: $(BIN)
	./$(BIN) --object-role-replay-test

test-field: $(BIN)
	./$(BIN) --field-replay-test

test-inventory: $(BIN)
	./$(BIN) --inventory-replay-test

test-service: $(BIN)
	./$(BIN) --service-replay-test

test-progression: $(BIN)
	./$(BIN) --progression-replay-test

test-power: $(BIN)
	./$(BIN) --power-replay-test

test-condition: $(BIN)
	./$(BIN) --condition-replay-test

test-role: $(BIN)
	./$(BIN) --role-replay-test

test-balance: $(BIN)
	./$(BIN) --balance-replay-test

test-campaign-profiles: $(BIN) | build
	./$(BIN) --campaign-profile-test \
		build/campaign-profile-report.json
	./$(BIN) --campaign-profile-test \
		build/campaign-profile-report.repeat.json
	cmp build/campaign-profile-report.json \
		build/campaign-profile-report.repeat.json
	$(PYTHON) $(CAMPAIGN_PROFILE_VALIDATOR) --check \
		--report build/campaign-profile-report.json
	$(PYTHON) -m unittest -v tests/test_campaign_profiles.py

test-campaign: $(BIN)
	./$(BIN) --campaign-replay-test

test-side-story: $(BIN)
	./$(BIN) --side-story-replay-test

test-enemy-ai: $(BIN)
	./$(BIN) --enemy-ai-replay-test

test-fixtures: $(BIN)
	./$(BIN) --fixture-test tests/fixtures

test-content: | build
	$(PYTHON) $(CAMPAIGN_COMPILER) $(CAMPAIGN_SOURCE) --check
	$(PYTHON) -m unittest -v tests/test_content_compiler.py
	$(PYTHON) $(PARITY_VALIDATOR) --check \
		--top-down-root "$(KILIX_TOP_DOWN_ROOT)" \
		--report build/full-parity-report.json
	$(PYTHON) -m unittest -v tests/test_parity_profile.py
	$(PYTHON) $(PRODUCTION_VALIDATOR) --check \
		--report build/production-scale-report.json
	$(PYTHON) -m unittest -v tests/test_production_scale.py
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-catalog packaging/kilix-content.json $(BIN)

test-audio:
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-audio $(AUDIO_MANIFEST) $(AUDIO_LEDGER)
	$(PYTHON) $(MUSIC_LOOP_TOOL) --check $(RUNTIME_AUDIO_MANIFEST)
	$(PYTHON) $(RUNTIME_AUDIO_VALIDATOR) --check

test-graphics:
	PYTHONPATH="$(KILIX_GAME_TOOLS_PYTHONPATH)" $(PYTHON) \
		-m kilix_game_tools validate-graphics $(GRAPHICS_MANIFEST)

cinematics:
	$(PYTHON) $(CINEMATIC_DERIVATIVE_TOOL)

test-cinematics:
	$(PYTHON) $(CINEMATIC_DERIVATIVE_TOOL) --check

test-link: $(BIN)
	NM=$(NM) tools/verify_shared_link.sh ./$(BIN)

audio-check:
	test -d "$(SOUND_GENERATOR_DIR)/python_sound_generator"
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) info $(AUDIO_CHECK_CUE) \
		$(AUDIO_STYLE_FLAG) $(AUDIO_STYLE) >/dev/null
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) sources >/dev/null
	@echo "PASS: $(AUDIO_PROVIDER) audio provider ($(AUDIO_STYLE))"

audio:
	test -d "$(SOUND_GENERATOR_DIR)/python_sound_generator"
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) pack core $(AUDIO_STYLE_FLAG) $(AUDIO_STYLE) \
		--foley-mix $(AUDIO_FOLEY_MIX) --out assets/audio
	PYTHONPATH="$(SOUND_GENERATOR_DIR)" $(PYTHON) -m python_sound_generator \
		$(AUDIO_PROVIDER) sources --json > $(AUDIO_LEDGER)

test-shared:
	$(MAKE) -C $(KILIX_GAME_KIT_ROOT) test
	$(MAKE) -C $(KILIX_TOP_DOWN_ROOT) \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test
	$(MAKE) -C $(KILIX_WORLD_ROOT) test
	$(MAKE) -C $(KILIX_ASSETS_ROOT) test
	$(MAKE) -C $(KILIX_UI_ROOT) \
		KILIX_TOP_DOWN_DIR="$(KILIX_TOP_DOWN_ROOT)" \
		SOFT_RASTER_DIR="$(SOFT_RASTER_DIR)" test
	$(MAKE) -C $(KILIX_STORY_ROOT) test
	$(MAKE) -C $(KILIX_GAME_TOOLS_ROOT) test
	cd $(KILIX_CONTENT_DIR) && $(PYTHON) -m unittest discover -s tests -v

test-clang:
	$(MAKE) clean
	$(MAKE) test CC=clang CFLAGS="$(STRICT_CFLAGS)"

sanitize:
	$(MAKE) clean
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
	UBSAN_OPTIONS=halt_on_error=1 \
		$(MAKE) test CC=clang CFLAGS="$(SANITIZE_CFLAGS)"

release-gate:
	$(MAKE) clean
	$(MAKE) test
	$(MAKE) test-fixtures
	$(MAKE) test-shared
	$(MAKE) test-clang
	$(MAKE) sanitize
	$(MAKE) clean
	$(MAKE) all
	$(MAKE) release-smoke
	$(MAKE) test-package
	$(MAKE) test-release-readiness

test-release-readiness: $(BIN) | build
	$(RM) -r build/release-readiness-full
	mkdir -p build/release-readiness-full
	./$(BIN) --release-readiness-test \
		"$(abspath build/release-readiness-full)"

authoring-gate: audio-check

install: $(BIN)
	install -d "$(DESTDIR)$(BINDIR)" "$(DESTDIR)$(DATADIR)/content" \
		"$(DESTDIR)$(DATADIR)/content/locales" \
		"$(DESTDIR)$(DATADIR)/audio" \
		"$(DESTDIR)$(DATADIR)/graphics/atlases" \
		"$(DESTDIR)$(DATADIR)/graphics/bitmaps/backdrops" \
		"$(DESTDIR)$(DATADIR)/graphics/bitmaps/cinematics" \
		"$(DESTDIR)$(DATADIR)/graphics/bitmaps/worlds" \
		"$(DESTDIR)$(DATADIR)/graphics/bitmaps/title" \
		"$(DESTDIR)$(DATADIR)/graphics/cinematics" \
		"$(DESTDIR)$(DOCDIR)/licenses"
	install -m 0755 $(BIN) "$(DESTDIR)$(BINDIR)/$(BIN)"
	install -m 0644 $(CAMPAIGN_SOURCE) \
		"$(DESTDIR)$(DATADIR)/content/campaign.json"
	install -m 0644 $(STABLE_IDS) \
		"$(DESTDIR)$(DATADIR)/content/stable_ids.json"
	install -m 0644 $(LOCALE_SOURCE) \
		"$(DESTDIR)$(DATADIR)/content/locales/en-US.json"
	install -m 0644 README.md LICENSE CHANGELOG.md docs/STATE_MODEL.md \
		docs/SYSTEMS.md assets/PROVENANCE.md \
		$(PARITY_PROFILE) $(RELEASE_READINESS) \
		"$(DESTDIR)$(DOCDIR)/"
	cp -R assets/audio/core assets/audio/runtime \
		assets/audio/source-provenance.json \
		"$(DESTDIR)$(DATADIR)/audio/"
	install -m 0644 assets/graphics/README.md assets/graphics/manifest.json \
		"$(DESTDIR)$(DATADIR)/graphics/"
	install -m 0644 assets/graphics/atlases/*.png \
		"$(DESTDIR)$(DATADIR)/graphics/atlases/"
	install -m 0644 assets/graphics/bitmaps/backdrops/* \
		"$(DESTDIR)$(DATADIR)/graphics/bitmaps/backdrops/"
	install -m 0644 assets/graphics/bitmaps/cinematics/* \
		"$(DESTDIR)$(DATADIR)/graphics/bitmaps/cinematics/"
	install -m 0644 assets/graphics/bitmaps/worlds/* \
		"$(DESTDIR)$(DATADIR)/graphics/bitmaps/worlds/"
	install -m 0644 assets/graphics/bitmaps/title/* \
		"$(DESTDIR)$(DATADIR)/graphics/bitmaps/title/"
	install -m 0644 assets/graphics/cinematics/index.json \
		"$(DESTDIR)$(DATADIR)/graphics/cinematics/index.json"
	install -m 0644 third_party/kilix-game-kit/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kilix-game-kit.txt"
	install -m 0644 third_party/kilix-top-down-engine/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kilix-top-down-engine.txt"
	install -m 0644 third_party/kilix-world/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kilix-world.txt"
	install -m 0644 third_party/kilix-assets/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kilix-assets.txt"
	install -m 0644 third_party/kilix-ui/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kilix-ui.txt"
	install -m 0644 third_party/kilix-story/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kilix-story.txt"
	install -m 0644 third_party/kilix-game-kit/third_party/kilix-state/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kilix-state.txt"
	install -m 0644 third_party/kilix-game-kit/third_party/pcm-mixer/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/pcm-mixer.txt"
	install -m 0644 third_party/kilix-game-kit/third_party/soft-raster/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/soft-raster.txt"
	install -m 0644 third_party/kilix-game-kit/third_party/kitty-terminal-session/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kitty-terminal-session.txt"
	install -m 0644 third_party/kilix-game-kit/third_party/kitty-terminal-session/third_party/kitty-framebuffer/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kitty-framebuffer.txt"
	install -m 0644 third_party/kilix-game-kit/third_party/kitty-terminal-session/third_party/kitty-input/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kitty-input.txt"
	install -m 0644 third_party/kilix-game-kit/third_party/kitty-terminal-session/third_party/kitty-input/third_party/kitty_keyboard/LICENSE \
		"$(DESTDIR)$(DOCDIR)/licenses/kitty-keyboard.txt"
	find "$(DESTDIR)$(DATADIR)" -type d -exec chmod 0755 {} +
	find "$(DESTDIR)$(DATADIR)" -type f -exec chmod 0644 {} +

package: $(BIN) test-graphics
	$(RM) -r build/package-root build/dist
	$(MAKE) install DESTDIR="$(abspath build/package-root)" PREFIX=/usr
	$(STRIP) --strip-unneeded build/package-root/usr/bin/$(BIN)
	mkdir -p build/dist
	tar --sort=name --mtime='UTC 2026-01-01' --owner=0 --group=0 \
		--numeric-owner -C build/package-root \
		-cf build/dist/pleb-bound-0.3.0.tar .
	gzip -n -f build/dist/pleb-bound-0.3.0.tar
	cd build/dist && sha256sum pleb-bound-0.3.0.tar.gz \
		> pleb-bound-0.3.0.tar.gz.sha256

test-package: package
	cp build/dist/pleb-bound-0.3.0.tar.gz.sha256 \
		build/pleb-bound-package-first.sha256
	$(MAKE) package
	cmp build/pleb-bound-package-first.sha256 \
		build/dist/pleb-bound-0.3.0.tar.gz.sha256
	cd build/dist && sha256sum -c pleb-bound-0.3.0.tar.gz.sha256
	test "$$(tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '\.wav$$' | wc -l)" -eq 78
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/audio/core/suburban/manifest.json$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/audio/source-provenance.json$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/audio/runtime/showcase/manifest.json$$'
	test "$$(tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/audio/runtime/ambience/.+/manifest.json$$' | wc -l)" -eq 5
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/content/campaign.json$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/content/stable_ids.json$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/content/locales/en-US.json$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/graphics/manifest.json$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/graphics/cinematics/index.json$$'
	test "$$(tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/graphics/(atlases|bitmaps)/.+\.png$$' | wc -l)" -eq 34
	test "$$(tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/pleb-bound/graphics/bitmaps/.+\.ppm$$' | wc -l)" -eq 19
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/doc/pleb-bound/LICENSE$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/doc/pleb-bound/STATE_MODEL.md$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/doc/pleb-bound/full-parity.json$$'
	tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/doc/pleb-bound/release-readiness.json$$'
	test "$$(tar -tzf build/dist/pleb-bound-0.3.0.tar.gz | \
		rg '^\./usr/share/doc/pleb-bound/licenses/.+\.txt$$' | wc -l)" -eq 13
	! strings build/package-root/usr/bin/$(BIN) | \
		rg -q '/home/|/Users/|gpu_terminal'
	PLEB_BOUND_DATA_DIR="$(abspath build/package-root/usr/share/pleb-bound)" \
		build/package-root/usr/bin/$(BIN) --selftest
	PLEB_BOUND_DATA_DIR="$(abspath build/package-root/usr/share/pleb-bound)" \
		build/package-root/usr/bin/$(BIN) --audio-test | \
		rg 'semantic-cues=47 music-scenes=9 ambience-loops=5$$'
	PLEB_BOUND_DATA_DIR="$(abspath build/package-root/usr/share/pleb-bound)" \
		build/package-root/usr/bin/$(BIN) --audio-replay-test | \
		rg 'hash=c89e5951$$'
	PLEB_BOUND_DATA_DIR="$(abspath build/package-root/usr/share/pleb-bound)" \
		build/package-root/usr/bin/$(BIN) --graphics-test | \
		rg 'images=33 atlas-cells=yes$$'
	PLEB_BOUND_DATA_DIR="$(abspath build/package-root/usr/share/pleb-bound)" \
		build/package-root/usr/bin/$(BIN) --localization-replay-test | \
		rg 'clipped=0'
	$(MAKE) test-release-artifacts
	$(MAKE) test-platform-package

test-release-artifacts:
	test -f "$(RELEASE_ARCHIVE)"
	$(PYTHON) $(RELEASE_ARTIFACT_VALIDATOR) --check \
		--contract $(RELEASE_ARTIFACTS) \
		--archive $(RELEASE_ARCHIVE) \
		--report build/release-artifact-report.json
	$(PYTHON) $(RELEASE_ARTIFACT_VALIDATOR) \
		--contract $(RELEASE_ARTIFACTS) \
		--archive $(RELEASE_ARCHIVE) \
		--report build/release-artifact-report.repeat.json
	cmp build/release-artifact-report.json \
		build/release-artifact-report.repeat.json
	$(PYTHON) -m unittest -v tests/test_release_artifacts.py

test-platform-package:
	test -f "$(RELEASE_ARCHIVE)"
	$(PYTHON) $(RELEASE_READINESS_VALIDATOR) \
		--contract $(RELEASE_READINESS) \
		--archive $(RELEASE_ARCHIVE) \
		--report build/release-readiness-report.json

release-smoke: $(BIN)
	$(RM) -r build/install-smoke build/smoke-cwd
	$(MAKE) install DESTDIR="$(abspath build/install-smoke)" PREFIX=/usr
	mkdir -p build/smoke-cwd
	cd build/smoke-cwd && PLEB_BOUND_DATA_DIR="$(abspath build/install-smoke/usr/share/pleb-bound)" \
		"$(abspath build/install-smoke/usr/bin/$(BIN))" --version
	cd build/smoke-cwd && PLEB_BOUND_DATA_DIR="$(abspath build/install-smoke/usr/share/pleb-bound)" \
		"$(abspath build/install-smoke/usr/bin/$(BIN))" --selftest
	cd build/smoke-cwd && PLEB_BOUND_DATA_DIR="$(abspath build/install-smoke/usr/share/pleb-bound)" \
		"$(abspath build/install-smoke/usr/bin/$(BIN))" --audio-test | \
		rg 'semantic-cues=47 music-scenes=9 ambience-loops=5$$'
	cd build/smoke-cwd && PLEB_BOUND_DATA_DIR="$(abspath build/install-smoke/usr/share/pleb-bound)" \
		"$(abspath build/install-smoke/usr/bin/$(BIN))" --audio-replay-test | \
		rg 'hash=c89e5951$$'
	cd build/smoke-cwd && PLEB_BOUND_DATA_DIR="$(abspath build/install-smoke/usr/share/pleb-bound)" \
		"$(abspath build/install-smoke/usr/bin/$(BIN))" --graphics-test | \
		rg 'images=33 atlas-cells=yes$$'
	cd build/smoke-cwd && PLEB_BOUND_DATA_DIR="$(abspath build/install-smoke/usr/share/pleb-bound)" \
		"$(abspath build/install-smoke/usr/bin/$(BIN))" \
		--render-performance-structure-test | \
		rg 'sizes=00000007 scales=00000007 classes=000000ff'
	cd build/smoke-cwd && PLEB_BOUND_DATA_DIR="$(abspath build/install-smoke/usr/share/pleb-bound)" \
		"$(abspath build/install-smoke/usr/bin/$(BIN))" \
		--localization-replay-test | rg 'clipped=0'
	test -r build/install-smoke/usr/share/pleb-bound/content/campaign.json
	test -r build/install-smoke/usr/share/pleb-bound/content/stable_ids.json
	test -r build/install-smoke/usr/share/pleb-bound/content/locales/en-US.json
	test -r build/install-smoke/usr/share/pleb-bound/graphics/manifest.json

clean:
	$(RM) -r build $(BIN)

.PHONY: all test test-headless test-render-performance test-render-primitives test-render-noalloc test-playthrough test-presentation test-movement-quality \
	test-localization test-input test-accessibility test-release-readiness-quick test-release-readiness test-audio-replay test-rolling test-battle test-field-actions test-object-roles test-field test-inventory test-service test-progression test-power test-condition test-role test-balance test-campaign-profiles test-campaign test-enemy-ai test-long test-fixtures \
	test-content test-audio test-graphics cinematics test-cinematics \
	test-link audio audio-check test-shared test-clang sanitize release-gate \
	authoring-gate install package test-package test-release-artifacts test-platform-package \
	release-smoke clean
