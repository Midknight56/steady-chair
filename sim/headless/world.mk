WORLD_SOURCES := sim/headless/stub/world.c
test_world_SOURCES := $(WORLD_SOURCES)
test_world_LIBS := -lm
$(call host_program,chair-world-stub,sim/headless/stub/server.c $(WORLD_SOURCES),-lm)
$(call qnx_program,chair-world-stub,sim/headless/stub/server.c $(WORLD_SOURCES),-lsocket -lm)
