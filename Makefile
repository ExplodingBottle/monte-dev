# 2 Kernel Monte
# $Id: Makefile,v 1.1.1.1 2001/08/28 14:53:30 ehendriks Exp $
VERSION="%PACKAGE_VERSION%"

prefix=
CC=gcc
CFLAGS=-Wall -g -DPACKAGE_VERSION='$(VERSION)'
AS86=as86
LD86=ld86
CPP=gcc -E

LINUX=/usr/src/linux
KCFLAGS=-Wall -O2 -I$(LINUX)/include -D__KERNEL__ -DMODULE -DPACKAGE_VERSION='$(VERSION)'

all: monte kmonte.o libmonte.a
clean:
	rm -f monte kmonte.o libmonte.o libmonte.a kver
	rm -f monte.txt monte*.html

kmonte.o: kmonte.c monte.h
	$(CC) $(KCFLAGS) -c -o $@ $<


monte: monte.c monte.h libmonte.a
	$(CC) $(CFLAGS) -o $@ $< -L. -lmonte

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
	kver=`./kver kmonte.o` && install -m 644 kmonte.o $(prefix)/lib/modules/$$kver/misc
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
