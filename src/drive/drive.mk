$(call qnx_program,chair-drive,src/drive/main.c,-lsocket -lm)
$(call qnx_program,drive-t3,src/drive/drive_t3.c,-lsocket)
