/*------------------------------------------------------------ -*- C -*-
 *  kver.c: prints the version a kernel module was built against.
 *  Copyright (C) 2000 Scyld Computing Corporation
 *  Erik Arjan Hendriks <hendriks@lanl.gov>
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
 *  $Id: kver.c,v 1.1.1.1 2001/08/28 14:53:30 ehendriks Exp $
 *--------------------------------------------------------------------*/
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <bfd.h>
int main(int argc, char *argv[]) {
    bfd *objfile;
    FILE *file;
    long symtabsize, numsyms, offset, i;
    char ch;
    asymbol **symtab;

    if (argc != 2) {
	fprintf(stderr, "Usage: %s objfile\n", argv[0]);
	exit(1);
    }
    file = fopen(argv[1], "r");
    if (!file) {
	perror(argv[1]);
	exit(1);
    }
    bfd_init();
    objfile = bfd_openr(argv[1], 0);
    if (!objfile) {
	bfd_perror(argv[1]);
	exit(1);
    }
    if (!bfd_check_format(objfile, bfd_object)) {
	bfd_perror(argv[1]);
	exit(1);
    }
    /* Get the symbol table */
    symtabsize = bfd_get_symtab_upper_bound(objfile);
    symtab = (asymbol **) malloc (symtabsize);
    if (!symtab) {
	fprintf(stderr, "Out of memory.\n");
	exit(1);
    }
    numsyms = bfd_canonicalize_symtab(objfile, symtab);
    /* Walk the symbol table */
    for (i=0; i < numsyms; i++)
	if (strcmp(bfd_asymbol_name(symtab[i]),"__module_kernel_version")==0){
	    offset = symtab[i]->value + symtab[i]->section->filepos;
	    fseek(file, offset, SEEK_SET);
	    /* lazy lazy strcpy w/o buffers. */
	    do {ch=fgetc(file);} while(ch && ch!= '=');/* Skip to the '=' */
	    ch = fgetc(file); while (ch){fputc(ch,stdout); ch = fgetc(file);}
	    fputc('\n',stdout);
	    exit(0);
	}
    fprintf(stderr, "Symbol \"__module_kernel_version\" not found.\n");
    exit(1);
}

/*
 * Local variables:
 * c-basic-offset: 4
 * End:
 */
