# 2 Kernel Monte
# $Id: Makefile,v 1.2 2003/04/17 20:25:40 ehendriks Exp $
VERSION:="none"

prefix:=
CC:=gcc
CFLAGS:=-Wall -g -DPACKAGE_VERSION='$(VERSION)'
AS86:=as86
LD86:=ld86
CPP:=gcc -E

KCC:=$(CC)

LINUX=/usr/src/linux
KCFLAGS=-Wall -O2 -I$(LINUX)/include -D__KERNEL__ -DMODULE $(EXTRAKDEFS) -DPACKAGE_VERSION='$(VERSION)'

ARCH:=$(shell uname -m | sed -e s/i.86/i386/ -e s/sun4u/sparc64/ -e s/arm.*/arm/ -e s/sa110/arm/)
ifeq ($(ARCH),i386)
    KCFLAGS+=-pipe -fno-strength-reduce
endif
ifeq ($(ARCH),sparc)
    KCFLAGS+=-m32 -pipe -mno-fpu -fcall-used-g5 -fcall-used-g7
endif
ifeq ($(ARCH),alpha)
    KCFLAGS+=-pipe -mno-fp-regs -ffixed-8 -mcpu=ev6
endif


all: monte kmonte.o libmonte.a
clean:
	rm -f monte kmonte.o libmonte.o libmonte.a kver
	rm -f monte.txt monte*.html

kmonte.o: kmonte.c monte.h
	$(KCC) $(KCFLAGS) -c -o $@ $<

monte: monte.c monte.h libmonte.a
	$(CC) $(CFLAGS) -o $@ $< -L. -lmonte -lz

libmonte.o: libmonte.c monte.h
	$(CC) $(CFLAGS) -c -o $@ $<
libmonte.a: libmonte.o
	ar rcs libmonte.a libmonte.o

# disgusting hack...
#libmonte.a: monte.o
#	rm -f lmonte.o
#	objcopy --strip-symbol=main monte.o lmonte.o
#	ar rcs libmonte.a lmonte.o
#monte: monte.o
#	$(CC) -o $@ $<

install: kmonte.o monte kver
	kver=`./kver kmonte.o` && \
	    mkdir -p $(prefix)/lib/modules/$$kver/misc && \
	    install -m 644 kmonte.o $(prefix)/lib/modules/$$kver/misc
	install -m 644 monte.8  $(prefix)/usr/man/man8
	install -m 755 monte    $(prefix)/sbin

# This is only needed to do 'make install'
kver: kver.c
	$(CC) $(CFLAGS) -o $@ $< -lbfd -liberty

# Stuff for building small ASM test images.
#.SUFFIXES: .o86 .s .S .com .bin .img
.S.s:
	$(CPP) $< -o $@
.s.o86:
	if ! $(AS86) -2 -j -w $< -o $@ ; then rm -f $@ ; exit 1 ; fi
.o86.img:
	$(LD86) -d -s -o $@ $<
#
#.bin.img:
#	(cat bsect $< ; dd if=/dev/zero bs=512 count=4 2>/dev/null) > $@
#test1.img: test1.S
test.img: test.S
#test3.img: test3.S
