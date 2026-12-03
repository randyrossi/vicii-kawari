all: enhspr.prg

OBJS=enhspr.o ../../common/util.o ../../common/hires.o

enhspr.prg: $(OBJS)
	cl65 -o enhspr.prg $(OBJS)

enhspr.o: enhspr.c ../../include/util.h ../../include/kawari.h ../../include/hires.h
	cl65 --include-dir ../../include -c enhspr.c -o enhspr.o

%.o: %.c
	cl65 --include-dir ../../include -o $@ -c $<

clean:
	rm -f *.o enhspr.prg
