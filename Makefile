BIN    = gpsp

VPATH  += .

#CFLAGS += -O2
CFLAGS += -DARM_ARCH
CFLAGS += -DXT897_BUILD
CFLAGS += -mcpu=cortex-a9
CFLAGS += -mtune=cortex-a15
CFLAGS += -mfpu=neon-vfpv4
CFLAGS += -marm
CFLAGS += -ggdb
CFLAGS += `sdl-config --cflags`

LIBS   += -lz
LIBS   += -lpulse
LIBS   += -lpthread
LIBS   += -lSDL_ttf
LIBS   += -lSDL_image
LIBS   += `sdl-config --libs`

OBJS   = main.o \
		 zip.o \
		 cpu.o \
		 gui.o \
		 warm.o \
		 input.o \
		 video.o \
		 sound.o \
         cheats.o \
		 memory.o \
		 arm_stub.o \
		 video_blend.o \
		 cpu_threaded.o

all: $(BIN)

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

$(BIN): $(OBJS)
	$(CC) $(OBJS) $(LIBS) -o $(BIN)

clean:
	rm -f *.o $(BIN) *.cfg *.svs
