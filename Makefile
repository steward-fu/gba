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
CFLAGS += -I/usr/include/SDL

LIBS   += -lz
LIBS   += -lpng
LIBS   += -lpthread
LIBS   += -lSDL
LIBS   += -lSDL_ttf
LIBS   += -lSDL_image

VPATH   = .
OBJS    = main.o \
		 zip.o \
		 cpu.o \
		 menu.o \
		 timer.o \
		 input.o \
		 video.o \
		 blend.o \
		 sound.o \
         cheat.o \
		 memory.o \
		 arm_stub.o \
		 threaded.o

all: $(BIN)

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

$(BIN): $(OBJS)
	$(CC) $(OBJS) $(LIBS) -o $(BIN)

clean:
	rm -f *.o *.d $(BIN)

-include $(OBJS:.o=.d)
