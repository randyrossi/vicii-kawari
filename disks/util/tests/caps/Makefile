all: caps.prg

OBJS=caps.o ../../common/util.o

caps.prg: $(OBJS)
	cl65 -o caps.prg $(OBJS)

caps.o: caps.c ../../include/util.h ../../include/kawari.h
	cl65 --include-dir ../../include -c caps.c -o caps.o

%.o: %.c
	cl65 --include-dir ../../include -o $@ -c $<

clean:
	rm -f *.o caps.prg
