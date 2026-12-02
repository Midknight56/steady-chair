$(call host_program,chair-clinic-tool,src/clinic/tool.c src/control/filter.c src/control/stop.c,-lm)
$(call qnx_program,chair-clinic-state,src/clinic/state.c,-lm)

.PHONY: t7
t7: build/host/chair-clinic-tool
	@python3 -B src/clinic/t7.py
