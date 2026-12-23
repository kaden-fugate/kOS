CC = x86_64-elf-gcc
LD = x86_64-elf-ld
NASM = nasm
READELF = x86_64-elf-readelf

OUT = out
ROOTFS_BIN = ../kernel/rootfs/bin

# Add future user programs here:
# BINS = hello sh cat ls
BINS = hello

C_SOURCES = $(addprefix bin/,$(addsuffix .c,$(BINS)))
C_OBJECTS = $(patsubst bin/%.c,$(OUT)/%.o,$(C_SOURCES))
PROGRAMS  = $(addprefix $(OUT)/,$(BINS))
ROOTFS_PROGRAMS = $(addprefix $(ROOTFS_BIN)/,$(BINS))
DEPFILES = $(C_OBJECTS:.o=.d)

CFLAGS = -m64 \
         -ffreestanding \
         -fno-stack-protector \
         -fno-pic -fno-pie \
         -fno-builtin \
         -fno-asynchronous-unwind-tables \
         -fno-unwind-tables \
         -mno-red-zone \
         -mcmodel=small \
         -Wall -Wextra \
         -MMD -MP \
         -Iinclude \
         -I../include

LDFLAGS = -T linker.ld

.PHONY: all clean inspect install

# Build the ELF files and stage them for kernel/rootfs → initramfs.
all: install

install: $(ROOTFS_PROGRAMS)

# Build crt0 once; every user executable links against it.
$(OUT)/crt0.o: crt0.asm
	@mkdir -p $(@D)
	$(NASM) -f elf64 $< -o $@

# Compile user C source.
$(OUT)/%.o: bin/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

# Link a static ELF executable.
$(OUT)/%: $(OUT)/%.o $(OUT)/crt0.o linker.ld
	@mkdir -p $(@D)
	$(LD) $(LDFLAGS) -o $@ $(OUT)/crt0.o $(OUT)/$*.o

# Copy each finished ELF into the initramfs source tree.
$(ROOTFS_BIN)/%: $(OUT)/%
	@mkdir -p $(@D)
	cp $< $@

inspect: $(OUT)/hello
	$(READELF) -h -l $(OUT)/hello

clean:
	rm -rf $(OUT)
	rm -f $(ROOTFS_PROGRAMS)

-include $(DEPFILES)