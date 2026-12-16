BIN    = gpsp

VPATH  += ..
VPATH  += ../arm

CFLAGS += -DARM_ARCH
CFLAGS += -DXT897_BUILD
#CFLAGS += -O3
CFLAGS += -mcpu=cortex-a9
CFLAGS += -mtune=cortex-a9
CFLAGS += -mfpu=neon
CFLAGS += -marm
CFLAGS += -ggdb
CFLAGS += `sdl-config --cflags`

LIBS   += -lz
LIBS   += -lrt
LIBS   += -ldl
LIBS   += -lpthread
LIBS   += `sdl-config --libs`

OBJS   = xt897.o \
		 zip.o \
		 cpu.o \
		 gui.o \
		 warm.o \
         main.o \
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
	rm -f *.o $(BIN)
