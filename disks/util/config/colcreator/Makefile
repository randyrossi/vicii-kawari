all: colcreator.prg

# The saved program's start-up code comes from the shared Kawari library.
KAWARI_LIB ?= ../../../../../vicii-kawari-lib

OBJS=main.o menu.o stub.o ../../common/data.o ../../common/util.o

colcreator.prg: ${OBJS}
	cl65 -o colcreator.prg ${OBJS}

%.o: %.c
	cl65 --include-dir ../../include -c $*.c -o $*.o

menu.o: menu.c ../../include/util.h ../../include/kawari.h
	cl65 --include-dir ../../include -c menu.c -o menu.o

stub.o: stub.s $(KAWARI_LIB)/util/ca65/kawari-util.inc
	cl65 --asm-include-dir $(KAWARI_LIB)/util/ca65 -c stub.s -o stub.o

clean:
	rm -f *.o *.prg
