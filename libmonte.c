/*------------------------------------------------------------ -*- C -*-
 *  2 Kernel Monte a.k.a. Linux loading Linux on x86
 *  libmonte.c:  User level kernel loader/interpreter library
 *
 *  Erik Arjan Hendriks <hendriks@lanl.gov>
 *  Copyright (C) 2000 Scyld Computing Corporation
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 *
 *  $Id: libmonte.c,v 1.1.1.1 2001/08/28 14:53:30 ehendriks Exp $
 *--------------------------------------------------------------------*/
#define _GNU_SOURCE		/* needed for mremap() */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <syscall.h>

#define MAXREGIONS 10
#include "monte.h"

struct monte_boot_t {
    struct monte_param_t   param;
    struct monte_region_t  regions[MAXREGIONS];
    struct kernel_setup_t *setup;
};

/*static struct monte_param_t  params = {0, 0, 0, 0};
  static struct monte_region_t regionlist[MAXREGIONS+1];*/

/* For x86 */
#define PAGE_SIZE                 4096
#define PAGE_MASK                 (~(PAGE_SIZE-1))

/*--- Memory management -------------------------------------------------*/
/* We need to get together the chunks for monte in a nice and page
 * aligned way.  Hence the wackiness down here with mmap. */
static
struct monte_region_t *region_new(struct monte_boot_t *boot, void *destaddr) {
    int fd;
    void *addr;

    fd = open("/dev/zero", O_RDWR);
    if (fd == -1) {
	perror("/dev/zero");
	exit(1);
    }

    addr = mmap(0, PAGE_SIZE, PROT_READ|PROT_WRITE, MAP_PRIVATE, fd, 0);
    if (addr == MAP_FAILED) {
	perror("mmap(/dev/zero)");
	exit(1);
    }
    close(fd);

    /* Add this thing to the region list */
    boot->regions[boot->param.nregions].addr     = addr;
    boot->regions[boot->param.nregions].destaddr = destaddr;
    boot->regions[boot->param.nregions].size     = PAGE_SIZE;
    boot->param.nregions++;
    return &boot->regions[boot->param.nregions-1];
}

static
void *region_size(struct monte_region_t *r, long size) {
    size = (size + PAGE_SIZE-1) & PAGE_MASK;
    if (r->size < size) {
	r->addr = mremap(r->addr, r->size, size, MREMAP_MAYMOVE);
	if (r->addr == MAP_FAILED) {
	    perror("mremap");
	    exit(1);
	}
	r->size = size;
    }
    return r->addr;
}

/* This is important since we might be reading from sockets or other
 * weird kinds of file descriptors which don't have the same blocking
 * semantics as a normal file. */
static
ssize_t read_all(int fd, void *buf, size_t len) {
    ssize_t r;
    size_t bytes = 0;
    while (len) {
	if ((r = read(fd, buf, len)) <= 0) {
	    if (bytes) return bytes;
	    return r;
	}
	len -= r;
	bytes += r;
	buf += r;
    }
    return bytes;
}

static
int s_read_all(int fd, void *buf, size_t len) {
    ssize_t r;
    r = read_all(fd, buf, len);
    if (r != len) {
	if (r == -1)
	    perror("read");
	else
	    fprintf(stderr, "Short read.  (expected %d; got %d)\n",
		    (int)len, (int)r);
	return -1;
    }
    return 0;
}

/*--- Definitions specific to loading Linux ---*/
/* Linux loading memory map:
 * 0x00090000  Setup sectors            <- Loaded directly from vmlinuz
 *      (48K)
 * 0x0009C000  Kernel command line
 *
 * 0x00100000  Kernel Data              <- Loaded directly from vmlinuz
 *
 * 0x?????000  Initial ram disk data.
 */
#define MAX_SETUP_SECTS             96
#define MONTE_SETUP_BEGIN   0x00090000
#define MONTE_CMDLINE_BEGIN 0x0009C000
#define MONTE_KERNEL_BEGIN  0x00100000
#define BS_SIG_VAL              0xaa55
#define SETUP_SIG_VAL           "HdrS"
#define CMDLINE_MAGIC           0xA33F
#define DFL_SETUP_SECTS              4

struct kernel_setup_t {
    char __pad1[32];
    unsigned short cmd_magic;	/*  32: Command line magic 0xA33F */
    unsigned short cmd_offset;	/*  34: Command line offset from 0x90000 */
    char __pad2[461];
    unsigned char  setup_sects; /* 497: setup size in sectors (512) */
    unsigned short root_flags;	/* 498: 1 = ro ; 0 = rw */
    unsigned short kernel_para;	/* 500: kernel size in paragraphs (16) */
    unsigned short swap_dev;	/* 502: */
    unsigned short ram_size;	/* 504: */
    unsigned short vid_mode;	/* 506: */
    unsigned short root_dev;	/* 508: */
    unsigned short boot_flag;	/* 510: signature*/
    unsigned short jump;        /* 512: jump to startup code */
    char signature[4];          /* 514: "HdrS" */
    unsigned short version;     /* 518: header version */
    unsigned short x,y,z;       /* 520: LOADLIN hacks */
    unsigned short ver_offset;  /* 526: kernel version string */
    unsigned char loader;       /* 528: loader type */
    unsigned char flags;        /* 529: loader flags */
    unsigned short a;           /* 530: more LOADLIN hacks */
    unsigned long start;        /* 532: kernel start, filled in by loader */
    unsigned long ramdisk;      /* 536: RAM disk start address */
    unsigned long ramdisk_size; /* 540: RAM disk size */
    unsigned short b,c;         /* 544: bzImage hacks */
    unsigned short heap_end_ptr;/* 548: end of free area after setup code */
};
/*static struct kernel_setup_t *setup_header;*/

static
void save_old_setup(struct monte_boot_t *boot) {
    int fd, rootdev;
    rootdev = boot->setup->root_dev;
    fd = open("/dev/mem", O_RDONLY);
    if (fd == -1) {
	perror("/dev/mem");
	exit(1);
    }
    if (lseek(fd, MONTE_SETUP_BEGIN, SEEK_SET) != MONTE_SETUP_BEGIN) {
	perror("lseek");
	exit(1);
    }
    if (read(fd, boot->setup, 512) != 512) {
	perror("read");
	exit(1);
    }
    close(fd);
    boot->setup->root_dev = rootdev;
}

#if 0
void monte_set_flags(int flags) {
    params.flags = flags;
}

void monte_entry_point(unsigned long addr) {
    params.entrypoint = addr;
}
#endif

int monte_load_linux_kernel_from_fd(struct monte_boot_t *boot, int fd) {
    int r, len;
    void *setup_data, *kernel_data;
    
    struct monte_region_t *region;

    /* Setup the region for the setup code */
    region = region_new(boot, (void *)MONTE_SETUP_BEGIN);
    setup_data = region_size(region, 512); boot->setup = setup_data;

    if (s_read_all(fd, setup_data, 512)) return -1; /* read first sector */
    if (boot->setup->boot_flag != BS_SIG_VAL) { /* Check for the kernel setup signature */
	fprintf(stderr, "monte: Boot signature not found.\n");
	return -1;
    }
    if (boot->setup->setup_sects > MAX_SETUP_SECTS) { /* Sanity check number of sectors */
	fprintf(stderr, "monte: number of setup sectors too large: %d (max %d)\n",
		(int) boot->setup->setup_sects, MAX_SETUP_SECTS);
	return -1;
    }
    printf("monte: Loading %d sectors of setup code at %p\n", (int) boot->setup->setup_sects, (void*)MONTE_SETUP_BEGIN);
    setup_data = region_size(region, boot->setup->setup_sects*512); boot->setup = setup_data;
    if (s_read_all(fd, setup_data+512, boot->setup->setup_sects*512)) return -1;

    /* Check for that setup signature. */
    if (strncmp(boot->setup->signature, SETUP_SIG_VAL, strlen(SETUP_SIG_VAL)) != 0) {
	fprintf(stderr, "monte: Kernel image setup signature not found.\n");
	return -1;
    }

    /* Load the kernel code region */
    len = boot->setup->kernel_para*16;
    printf("monte: Loading kernel data at %p\n", (void *) boot->setup->start);

    region = region_new(boot, (void*)boot->setup->start);
    kernel_data = region_size(region, len);
    r = read_all(fd, kernel_data, len);
    if (r < 0) {
	perror("read");
	return -1;
    }
    if (len - r > 16) {
	fprintf(stderr, "monte: short read on kernel data.  (expected %d; got %d)\n", len, r);
	return -1;
    }
    printf("monte: Loaded %d bytes of kernel data.\n", r);

    if (boot->param.flags & MONTE_PROTECTED) {
	save_old_setup(boot);
	boot->param.entrypoint = boot->setup->start;
    } else
	boot->param.entrypoint = 0x90200000;

    boot->setup->loader       = 0x50;	/* Set the loader type. */
    boot->setup->ramdisk      = 0;
    boot->setup->ramdisk_size = 0;
    boot->setup->cmd_magic    = 0;
    boot->setup->cmd_offset   = 0;

    return 0;
}

int monte_load_linux_command_line(struct monte_boot_t *boot, char *cmdline) {
    struct monte_region_t *region;
    char *cmd_line;

    /* Setup the kernel command line */
    region = region_new(boot, (void *) MONTE_CMDLINE_BEGIN);
    cmd_line = region_size(region, PAGE_SIZE);
    boot->setup->cmd_magic  = CMDLINE_MAGIC;
    boot->setup->cmd_offset = MONTE_CMDLINE_BEGIN - MONTE_SETUP_BEGIN;
    strcpy(cmd_line, cmdline);
    return 0;
}

int monte_load_linux_initrd_from_fd(struct monte_boot_t *boot, int fd) {
    int r;
    long initrd_addr, bytes=0;
    void *ramdisk_data;
    struct monte_region_t *region;
    /*--- XXX Disgusting hack ---------------------------------------------
     * We can't tell how big memory is very easily from user space.
     * /proc/meminfo is close but a pain to read.  In stead we just
     * stat /proc/kcore.  This seems easiest and comes closest to the
     * correct answer.  What a mess.
     *-------------------------------------------------------------------*/
    struct stat buf;
    if (stat("/proc/kcore", &buf) == -1) {
	buf.st_size = 32*1024*1024; /* a random guess if /proc isn't mounted. */
    }

    initrd_addr = (buf.st_size/2) & PAGE_MASK;
    printf("monte: Loading initrd at 0x%08lx\n", initrd_addr);
    
    /* Next problem: We don't know how big this ram disk image is a
     * head of time so just start loading a page at a time :P */
    region = region_new(boot, (void *) initrd_addr);
    
    bytes = 0;
    do {
	ramdisk_data = region_size(region, bytes+PAGE_SIZE);
	r = read_all(fd, ramdisk_data+bytes, PAGE_SIZE);
	if (r < 0) {
	    perror("read");
	    return -1;
	}
	bytes += r;
    } while (r == PAGE_SIZE);
    printf("monte: Loaded %ld bytes of initrd data.\n", bytes);

    /* Poke this information into the setup headers */
    boot->setup->ramdisk      = initrd_addr;
    boot->setup->ramdisk_size = bytes;
    return 0;
}

struct monte_boot_t *monte_new(int flags) {
    struct monte_boot_t *boot;
    if (!(boot = malloc(sizeof(*boot)))) {
	errno = ENOMEM;
	return 0;
    }
    memset(boot, 0, sizeof(*boot));
    boot->param.flags = flags;
    boot->param.regions = boot->regions;
    return boot;
}

int monte_boot(struct monte_boot_t *boot) {
    int i, npages=0;
    
    for (i=0; i < boot->param.nregions; i++) {
	printf("monte: region: %6ld pages at %p\n",
	       boot->regions[i].size / PAGE_SIZE, boot->regions[i].destaddr);
	npages += boot->regions[i].size / PAGE_SIZE;
	if (mlock(boot->regions[i].addr, boot->regions[i].size)) {
	    perror("mlock");
	    return -1;
	}
    }
    printf("monte:         %6d pages to be relocated.\n", npages);
    if (boot->param.flags & MONTE_PROTECTED)
	printf("monte: entry point (protected mode): 0x%08lx\n", boot->param.entrypoint);
    else
	printf("monte: entry point (real mode): %04lx:%04lx\n",
	       (boot->param.entrypoint >>16) & 0xffff, boot->param.entrypoint & 0xffff);
    fflush(stdout);
    sync(); sync(); sync();
    return syscall(__NR_reboot, MONTE_MAGIC_1, MONTE_MAGIC_2, 0, &boot->param);
}

/*
 * Local variables:
 * c-basic-offset: 4
 * End:
 */
