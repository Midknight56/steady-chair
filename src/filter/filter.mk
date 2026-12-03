CHAIR_LOOP_SOURCES := src/filter/loop.c src/control/filter.c src/control/limits.c
CHAIR_REPLAY_SOURCES := src/filter/replay_test.c $(CHAIR_LOOP_SOURCES) sim/headless/world.c
$(call qnx_program,chair-filter,src/filter/main.c src/filter/settings.c $(CHAIR_LOOP_SOURCES),-lm)
$(call host_program,chair-loop-t4,$(CHAIR_REPLAY_SOURCES),-lm)
$(call qnx_program,chair-loop-t4,$(CHAIR_REPLAY_SOURCES),-lm)
$(call qnx_program,chair-link-t4,src/filter/link_test.c,-lsocket)
PACKAGE_TESTS += build/host/chair-loop-t4
$(call host_program,chair-door-t4,src/filter/door_test.c $(CHAIR_LOOP_SOURCES) sim/headless/world.c,-lm)
