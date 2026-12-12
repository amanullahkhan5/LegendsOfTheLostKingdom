# Legends of the Lost Kingdom - PSP build (requires the PSPDEV toolchain: https://pspdev.github.io)
TARGET = LOTLK
OBJS = src/game.o src/gfx.o src/audio.o src/world.o src/entities.o

INCDIR =
CFLAGS = -O2 -G0 -Wall -Wno-misleading-indentation -ffast-math
CXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1

LIBDIR =
LDFLAGS =
LIBS = -lpspgum -lpspgu -lpspaudiolib -lpspaudio -lpspdebug -lpsprtc -lpsppower -lm

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = Legends of the Lost Kingdom
PSP_EBOOT_ICON = assets/ICON0.PNG
PSP_EBOOT_PIC1 = assets/PIC1.PNG

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
