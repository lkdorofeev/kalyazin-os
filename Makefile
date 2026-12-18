# Build natively on Linux for validation, or pass CROSS=.../arm-linux-
CC = $(CROSS)gcc
OUT ?= out
CPPFLAGS = -Isrc/platform -Isrc/ui -Isrc/game -Isrc/engine -D_GNU_SOURCE
CFLAGS ?= -std=gnu11 -O3 -Wall -Wextra -Wformat=2 -Wshadow -Wno-unused-parameter -fno-strict-aliasing -ffunction-sections -fdata-sections
LINK = -Wl,--gc-sections
ifneq (,$(CROSS))
CFLAGS += -march=armv5te -mtune=arm926ej-s -msoft-float -marm
LINK += -s
endif
COMMON = src/platform/panel.c src/platform/hardware.c src/platform/burst.S
DISPLAY = src/platform/wmt.c src/platform/ge.c src/platform/wide.S src/engine/output.S
SHELLSRC = $(wildcard src/ui/*.c) src/platform/fade.S
GAMESRC = src/engine/atlas.c $(wildcard src/game/*.c src/game/*.S)
HEADERS = $(wildcard src/platform/*.h src/ui/*.h src/ui/*.inc src/game/*.h src/game/*.inc src/engine/*.h src/engine/*.inc)
.PHONY: all desktop game check renderer wallpaper
all: desktop
desktop: smartshell wallpaper
$(OUT):
	mkdir -p $@
smartshell: $(OUT)/smartshell
# The desktop and isolated launch test use a different text path than
# the game. Keep their objects separate and let GCC track included assets.
deskobj = $(addprefix $(OUT)/desktop/,$(addsuffix .o,$(1)))
$(OUT)/desktop/%.o: % Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DSMARTSHELL_TEXT -MMD -MP -c $< -o $@
-include $(wildcard $(OUT)/desktop/src/*/*.d $(OUT)/desktop/tests/*.d)
$(OUT)/smartshell: $(call deskobj,$(COMMON) $(SHELLSRC))
	$(CC) $(CFLAGS) $(LINK) -o $@ $^
mineclonia: $(OUT)/mineclonia
# Share native objects across the game and its replay tools. Keep test-only
# instrumentation and the freestanding renderer out of this object store.
obj = $(addprefix $(OUT)/obj/,$(addsuffix .o,$(filter %.c %.S,$(1))))
# On the ARM926, inlining several versions of box() exceeds I-cache.
$(OUT)/obj/src/game/actors.c.o: CFLAGS += -Os -fno-ipa-cp-clone
# Timed on this board under both ordinary walks and active block edits.
RELEASE_MESH = -DCANCEL_PATCH -DDIRECT_PATCH -DCUT_RANGE -DPACK_FACES -DSLICE_PATCH -DREUSE_FACES -DSPECIAL_RUN -DSKIP_AXES -DCROSS_TAIL=2 -DCROSS_DRAFT -DCROSS_PLANE -DCROWD_SPLICE -DCROWD_FLAKES -DACTIVE_DIRECT
# Derive the wire protocol from the freestanding program. In particular
# the start-table version and palette shift must match before the first
# command. The overlay switches are confined to controller objects.
RELEASE_UI = -DHUD_BAR -DBAR_LINES -DHUD_HAND -DHUD_BOUNDS -DHUD_LINE -DHUD_TOOL -DFEED_ROWS=2 -DFEED_SCAN
RELEASE_ACTORS = -DACTIVE_POSE
RELEASE_WIRE = $(filter -DLENS_FRAME -DSHADE_STEP -DSTART_TABLES=% -DSKY_MARK -DTOP_TOKEN=%,$(RELEASE_ARM))
RELEASE_DIRECT = $(if $(filter -DROW_PREFIX=% -DTOP_DIRECT=%,$(RELEASE_ARM)),-DFEED_DIRECT)
$(OUT)/obj/src/game/stream.c.o $(OUT)/obj/src/game/mesh.c.o $(OUT)/obj/src/game/world.c.o: CPPFLAGS += $(RELEASE_MESH)
$(OUT)/obj/src/game/session.c.o: CPPFLAGS += $(RELEASE_WIRE) -DSHADOW_CLIP
$(OUT)/obj/src/game/hud.c.o $(OUT)/obj/src/game/session.c.o $(OUT)/obj/src/game/display.c.o: CPPFLAGS += $(RELEASE_UI)
$(OUT)/obj/src/game/display.c.o: CPPFLAGS += $(RELEASE_DIRECT)
$(OUT)/obj/src/game/pose.S.o: CPPFLAGS += $(RELEASE_ACTORS)
$(OUT)/obj/%.o: % Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
-include $(wildcard $(OUT)/obj/src/*/*.d $(OUT)/obj/tests/*.d)
$(OUT)/mineclonia: $(call obj,$(COMMON) $(DISPLAY) $(GAMESRC))
	$(CC) $(CFLAGS) $(LINK) -o $@ $^

ENGINE_LAYOUT = src/engine/code_layout.h
ENGINE_SRC = src/engine/terrain.S src/engine/core.c src/engine/loop.S src/engine/arm.S src/engine/output.S
ENGINE_FLAGS = -std=gnu11 -fno-pie -fno-pic -ffreestanding -fomit-frame-pointer -fno-stack-protector -fno-strict-aliasing -fno-unwind-tables -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -Os -fstack-usage -march=armv5te -mtune=arm926ej-s -marm -msoft-float -Wall -Wextra
# Keep the exact benchmark switches in one place. tests/check-engine
# checks the image delivered to the SD card as well as its linked twin.
RELEASE_ARM = -DLENS_FRAME -DSPAN_LIMIT=16 -DWALK_PLANE -DGRAZE_SHIFT=4 -DGRAZE_PLUS=1 -DGRAZE_MIN=4 -DPAIR_SHIFT -DMERGE_TAIL -DPIPE_TEX -DPIPE_SPAN -DFACE_LUT -DALIGN_SEEDS -DDSP_UV -DROW_CLEAR -DPAIR_LOOP -DFLAT_ROW -DKEPT_ROW -DLOCAL_SPAN -DSINGLE_FETCH -DFIFO_LINK -DSHADE_STEP -DFLOW_UV -DINLINE_UV -DQUICK_UV -DPAIR_TOP -DDOUBLE_LUT -DTOP_SCALE -DTOP_LATE -DTOP_PIPE -DTOP_CARRY -DARM_ORDER -DRECT_ROWS -DFRONT_FACE -DDENSE_MERGE -DNEG_LINK -DSKIP_R4 -DRIGHT_Z -DTOP_TAIL -DTEX_BAND -DBAND2 -DTOP_PHASE=5 -DTOP_TWIN -DTOP_BURST=7 -DWINDOW_ROWS -DWINDOW_TIGHT -DFIT_CODE=3 -DTOP_PACKED=2 -DTOP_WEAVE -DFRONT_KEY=2 -DLEAF_GATE -DLEAF_SLIM -DGATE_ROOM -DLEAF_FIRST -DDEFER_GATE -DSTART_TABLES=5 -DPATCH_COLUMNS -DCOLUMN_WALK -DTOP_CHAIN -DTOP_DUET -DTOP_HIDE=1 -DROW_BURST=8 -DROW_PREFIX=1 -DROW_CMP
.PHONY: voxel_engine
voxel_engine: $(OUT)/voxel_engine
$(OUT)/voxel_engine: $(ENGINE_SRC) $(ENGINE_LAYOUT) src/engine/skin_size.h src/engine/engine.h src/engine/wave.inc src/engine/seeds.inc src/engine/edge_math.h src/engine/fog_depth.h src/engine/recip_runs.h src/engine/shade_rows.h tests/check-engine Makefile | $(OUT)
	$(CC) $(ENGINE_FLAGS) $(RELEASE_ARM) -static -nostdlib -no-pie -Wl,--gc-sections,--build-id=none,-Map,$@.map -o $@.elf $(ENGINE_SRC) -lgcc
	sh tests/check-engine "$(CROSS)" "$@.elf" "$@"

HOSTCC ?= cc
$(OUT)/kalyazin: art/kalyazin.c $(wildcard art/*.h) | $(OUT)
	$(HOSTCC) -std=c11 -O2 -o $@ $<
$(OUT)/kalyazin2: art/revisions/rev2/kalyazin.c $(wildcard art/revisions/rev2/*.h art/*.h) | $(OUT)
	$(HOSTCC) -Iart -std=c11 -O2 -o $@ $<
$(OUT)/rt64.rle: $(OUT)/kalyazin
	$< $@ $(OUT)/rt64.rgb565
$(OUT)/rt64-rev2.rle: $(OUT)/kalyazin2
	$< $@ $(OUT)/rt64-rev2.rgb565
wallpaper: $(OUT)/rt64.rle $(OUT)/rt64-rev2.rle
renderer: voxel_engine
game: mineclonia voxel_engine
check: desktop
	mkdir -p $(OUT)/frames
	SMARTBOOK_ART="$(abspath $(OUT))/rt64.rle" SMARTBOOK_ART2="$(abspath $(OUT))/rt64-rev2.rle" $(OUT)/smartshell --self-test $(OUT)/frames

# Build in a throwaway directory. Publish only the generated headers into
# the object tree, and leave the last successful bank intact on failure.
PYTHON ?= python3
MEDIA ?= out/local-media
BANK = $(MEDIA)/.ready
.PHONY: media
media: $(BANK)
$(BANK): $(filter-out tools/fixtures.py,$(wildcard tools/*.py)) $(wildcard data/*.jsonl) src/ui/atlas.h src/engine/atlas.c src/game/catalog.inc src/game/spells.inc src/game/rules.h src/game/expansion.h $(wildcard art/*.h art/kalyazin.c) | $(OUT)/rt64.rle
	@test -n "$(MCL)" || { echo 'Set MCL to an unpacked Mineclonia 0.124.1 game directory.' >&2; exit 2; }
	@set -eu; mkdir -p "$(MEDIA)"; staging=$$(mktemp -d "$(MEDIA)/bake.XXXXXXXX"); \
	 trap 'rm -rf "$$staging"' EXIT; \
	 $(PYTHON) -B tools/bake.py "$(MCL)" "$$staging" "$(OUT)/rt64.rle"; \
	 for f in $$staging/src/game/*.inc; do \
	   name=$$(basename "$$f"); if [ ! -f "src/game/$$name" ]; then mv "$$f" "$(MEDIA)/$$name"; fi; \
	 done; touch "$@"

$(call obj,$(GAMESRC) $(COMMON) $(DISPLAY)): $(BANK)
$(call obj,$(GAMESRC) $(COMMON) $(DISPLAY)): CPPFLAGS += -I$(MEDIA)
.PHONY: generated-journey
generated-journey: $(OUT)/route-check
route_src = src/game/main.c src/game/check.c src/game/journey_test.c
route_obj = $(patsubst src/game/%.c,$(OUT)/journey/%.o,$(route_src))
route_base = $(call obj,$(COMMON) $(DISPLAY) $(filter-out $(route_src),$(GAMESRC)))
$(OUT)/journey/%.o: src/game/%.c Makefile $(BANK)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(MEDIA) -DGENERATED_JOURNEY -MMD -MP -c $< -o $@
-include $(route_obj:.o=.d)
$(OUT)/route-check: $(route_base) $(route_obj)
	$(CC) $(CFLAGS) $(LINK) -o $@ $^

.PHONY: services
services: $(OUT)/desktop-session $(OUT)/smart-gauge
$(OUT)/desktop-session: src/platform/desktop-session.c | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Os $(LINK) -o $@ $<
$(OUT)/smart-gauge: src/power/gauge.c src/platform/battery-rail.h | $(OUT)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Os $(LINK) -o $@ $<
