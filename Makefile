# Package fragments add programs by name, sources and libraries.
.DEFAULT_GOAL := host
HOST_CC := gcc
QNX_CC := qcc -Vgcc_ntox86_64
CPPFLAGS += -Iinclude -Isrc/control -Isim/headless -Itests/host
CFLAGS += -std=gnu11 -O2 -Wall -Wextra -Werror
HOST_BINS :=
QNX_BINS :=
PACKAGE_TESTS :=
DEPS :=

define program
$(2)_BINS += build/$(1)/$(3)
build/$(1)/$(3): $(patsubst %.c,build/$(1)/obj/%.o,$(4))
	$($(2)_CC) $(LDFLAGS) $$^ $(5) -o $$@
DEPS += $(patsubst %.c,build/$(1)/obj/%.d,$(4))
endef

host_program = $(eval $(call program,host,HOST,$(1),$(2),$(3)))
qnx_program = $(eval $(call program,qnx,QNX,$(1),$(2),$(3)))

include $(wildcard src/*/*.mk sim/*/*.mk bench/*.mk tests/target/*.mk)
HOST_TESTS := $(basename $(notdir $(wildcard tests/host/test_*.c)))
$(foreach t,$(HOST_TESTS),$(call host_program,$(t),tests/host/$(t).c $($(t)_SOURCES),$($(t)_LIBS)))

.PHONY: host qnx test
host: $(HOST_BINS)
qnx: $(QNX_BINS)
test: host
	@set -e; for t in $(HOST_TESTS); do echo "$$t"; build/host/$$t; done
	@set -e; for t in $(PACKAGE_TESTS); do "$$t"; done
	@set -e; for t in $(wildcard tests/host/test_*.sh); do bash "$$t"; done

build/host/obj/%.o: %.c
	@mkdir -p $(@D)
	$(HOST_CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/qnx/obj/%.o: %.c
	@mkdir -p $(@D)
	$(QNX_CC) $(CPPFLAGS) $(CFLAGS) -Wc,-MMD,-MP,-MF,$(@:.o=.d),-MT,$@ -c $< -o $@

-include $(sort $(DEPS))
