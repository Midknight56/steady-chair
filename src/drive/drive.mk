$(call qnx_program,chair-drive,src/drive/main.c,-lsocket -lm)
$(call qnx_program,drive-t3,src/drive/drive_t3.c,-lsocket)

# T5 load test binaries only. They are deliberately excluded from QNX_BINS.
T5_DRIVE_OBJECTS := build/qnx/obj/src/drive/drive-t5.o build/qnx/obj/src/drive/drive-t5-control.o
build/qnx/drive-t5: build/qnx/obj/src/drive/drive-t5.o
	$(QNX_CC) $(LDFLAGS) $^ -lsocket -lm -o $@
build/qnx/drive-t5-control: build/qnx/obj/src/drive/drive-t5-control.o
	$(QNX_CC) $(LDFLAGS) $^ -lsocket -lm -o $@
$(T5_DRIVE_OBJECTS): CPPFLAGS += -DCHAIR_DRIVE_T5_FIXED_PRIORITY
build/qnx/obj/src/drive/drive-t5-control.o: CPPFLAGS += -DCHAIR_DRIVE_T5_NO_GUARD_TIMEOUT
$(T5_DRIVE_OBJECTS): src/drive/main.c
	@mkdir -p $(@D)
	$(QNX_CC) $(CPPFLAGS) $(CFLAGS) -Wc,-MMD,-MP,-MF,$(@:.o=.d),-MT,$@ -c $< -o $@
DEPS += $(T5_DRIVE_OBJECTS:.o=.d)
