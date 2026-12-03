CHAIR_LOOP_SOURCES := src/filter/loop.c src/control/filter.c src/control/limits.c
CHAIR_REPLAY_SOURCES := src/filter/replay_test.c $(CHAIR_LOOP_SOURCES) sim/headless/world.c
$(call qnx_program,chair-filter,src/filter/main.c src/filter/settings.c $(CHAIR_LOOP_SOURCES),-lm)
T5_FILTER_OBJECT := build/qnx/obj/src/filter/filter-t5-inline.o
$(T5_FILTER_OBJECT): CPPFLAGS += -DCHAIR_FILTER_T5_INLINE_GUARD
$(T5_FILTER_OBJECT): src/filter/main.c
	@mkdir -p $(@D)
	$(QNX_CC) $(CPPFLAGS) $(CFLAGS) -Wc,-MMD,-MP,-MF,$(@:.o=.d),-MT,$@ -c $< -o $@
build/qnx/chair-filter-t5-inline: $(T5_FILTER_OBJECT) $(patsubst %.c,build/qnx/obj/%.o,src/filter/settings.c $(CHAIR_LOOP_SOURCES) src/guard/guard.c src/control/stop.c)
	$(QNX_CC) $(LDFLAGS) $^ -lm -o $@
DEPS += $(T5_FILTER_OBJECT:.o=.d)
$(call host_program,chair-loop-t4,$(CHAIR_REPLAY_SOURCES),-lm)
$(call qnx_program,chair-loop-t4,$(CHAIR_REPLAY_SOURCES),-lm)
$(call qnx_program,chair-link-t4,src/filter/link_test.c,-lsocket)
PACKAGE_TESTS += build/host/chair-loop-t4
$(call host_program,chair-door-t4,src/filter/door_test.c $(CHAIR_LOOP_SOURCES) sim/headless/world.c,-lm)
