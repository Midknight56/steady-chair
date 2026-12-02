WORLD_SOURCES := sim/headless/world.c
test_world_SOURCES := $(WORLD_SOURCES)
test_world_LIBS := -lm
$(call host_program,chair-world-stub,sim/headless/stub/server.c $(WORLD_SOURCES),-lm)
$(call qnx_program,chair-world-stub,sim/headless/stub/server.c $(WORLD_SOURCES),-lsocket -lm)
$(call host_program,chair-world-t2,sim/headless/test_t2.c $(WORLD_SOURCES),-lm)
$(call qnx_program,chair-world-t2,sim/headless/test_t2.c $(WORLD_SOURCES),-lm)
PACKAGE_TESTS += build/host/chair-world-t2
