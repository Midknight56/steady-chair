GUARD_SOURCES := src/guard/guard.c src/control/stop.c
GUARD_T5_SOURCES := src/guard/t5.c $(GUARD_SOURCES) sim/headless/world.c

$(call qnx_program,chair-guard,src/guard/main.c $(GUARD_SOURCES),-lm)
$(call host_program,chair-guard-t5,$(GUARD_T5_SOURCES),-lm)
$(call qnx_program,chair-guard-t5,$(GUARD_T5_SOURCES),-lm)
$(call qnx_program,chair-guard-live,src/guard/t5_live.c,)
$(call qnx_program,chair-guard-load,src/guard/t5_load.c,)
PACKAGE_TESTS += build/host/chair-guard-t5
