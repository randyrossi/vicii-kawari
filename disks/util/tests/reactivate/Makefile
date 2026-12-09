all: reactivate.prg

OBJS=reactivate.o ../../common/util.o

reactivate.prg: $(OBJS)
	cl65 -o reactivate.prg $(OBJS)

reactivate.o: reactivate.c ../../include/util.h ../../include/kawari.h
	cl65 --include-dir ../../include -c reactivate.c -o reactivate.o

%.o: %.c
	cl65 --include-dir ../../include -o $@ -c $<

clean:
	rm -f *.o reactivate.prg
