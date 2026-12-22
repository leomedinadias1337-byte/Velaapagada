include $(DEVKITXENON)/rules

all:
	xenon-gcc -O2 $(MACHDEP) -I$(DEVKITXENON)/usr/include main.c -o vela.elf -L$(DEVKITXENON)/xenon/lib/32 -L$(DEVKITXENON)/usr/lib -T $(DEVKITXENON)/app.lds -lxenon -lm
	xenon-objcopy -O elf32-powerpc --adjust-vma 0x80000000 vela.elf xenon.elf
