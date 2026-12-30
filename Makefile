BIN     = mygba
CC		= ccache gcc

#CFLAGS += -O2
CFLAGS += -mcpu=cortex-a9
CFLAGS += -mtune=cortex-a15
CFLAGS += -mfpu=neon-vfpv4
CFLAGS += -marm
CFLAGS += -MMD
CFLAGS += -MP
CFLAGS += -ggdb
CFLAGS += -pipe
CFLAGS += -DXT897
CFLAGS += -D_GNU_SOURCE
CFLAGS += -I/usr/include/freetype2

# libc must be the first library with TLS: on hybris the Android GLES
# driver keeps its context in a TLS slot that is only safe while libc's TLS
# block comes first (libEGL first -> the context is clobbered after a frame)
LIBS   += -lc
LIBS   += -lz
LIBS   += -lpng
LIBS   += -lpthread
LIBS   += -lfreetype
LIBS   += -lwayland-client
LIBS   += -lwayland-egl
LIBS   += -lEGL
LIBS   += -lGLESv2

VPATH   = .
OBJS    = main.o \
		 jit.o \
		 zip.o \
		 cpu.o \
		 menu.o \
		 timer.o \
		 input.o \
		 video.o \
		 gfx.o \
		 blend.o \
		 sound.o \
         cheat.o \
		 memory.o \
		 dynarec.o

all: $(BIN)

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

$(BIN): $(OBJS)
	$(CC) $(OBJS) $(LIBS) -o $(BIN)

clean:
	rm -f *.o *.d $(BIN)

-include $(OBJS:.o=.d)
