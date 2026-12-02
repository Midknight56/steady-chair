FILTER_SOURCES := src/control/filter.c
$(call host_program,filter-check,src/control/filter_test.c $(FILTER_SOURCES),-lm)
PACKAGE_TESTS += build/host/filter-check
