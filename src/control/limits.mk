LIMITS_SOURCES := src/control/limits.c src/control/stop.c

$(call host_program,limits-check,src/control/limits_test.c $(LIMITS_SOURCES),-lm)
PACKAGE_TESTS += build/host/limits-check
