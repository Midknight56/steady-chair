$(call qnx_program,read-state,tests/target/read_state.c,)
$(call qnx_program,chair-fault-t6,tests/target/t6.c,-lsocket)
$(call qnx_program,chair-boot-t8,tests/target/t8_boot.c,)
