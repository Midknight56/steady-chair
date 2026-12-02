$(call host_program,chair-bench,bench/fixture.c $(WORLD_SOURCES),-lm)
$(call host_program,chair-bench-replay,bench/replay.c src/control/filter.c src/control/limits.c $(WORLD_SOURCES),-lm)

.PHONY: bench-report bench-records bench-check
bench-report: build/host/chair-bench-replay
	@bash bench/report.sh

bench-records: build/host/chair-bench-replay
	@bash bench/report.sh --records

bench-check:
	@python3 bench/test_report.py
