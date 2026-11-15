/* ****************************************************************************
 *  asmhost.c -- run mod/asm.c on a PC, to test the assembler without the
 *  console: a fake `os` with plain files and stdout.
 *
 *      cc -w -I mod -o asmhost examples/asmhost.c
 *      ./asmhost "-c -o out.vbn prog.asm"
 *
 *  The options and file names are ONE argument (the DOS command tail).
 *  The exit status is the errorlevel ASM set (0 success, 1 failure).
 *  Not part of the cartridge.
 * ****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define main asm_main
#include "asm.c"
#undef main
#undef slen
#undef scopy
#undef sappend
#undef upch
#undef streq
static FILE *files[16];
static int h_fopen(char *n, int w){ int i; for(i=1;i<16;i++) if(!files[i]){ files[i]=fopen(n,w?"wb":"rb"); return files[i]?i:-1;} return -1;}
static int h_fgetc(int h){ return fgetc(files[h]); }
static int h_fputc(int h,int c){ return fputc(c,files[h]); }
static int h_fclose(int h){ fclose(files[h]); files[h]=0; return 0; }
static void h_puts(char*s){ fputs(s,stdout);} static void h_putc(int c){ putchar(c);} static void h_putd(int n){ printf("%d",n);}
static void *h_malloc(int w){ return calloc(w,sizeof(void*)); } static void h_free(void*p){ free(p);}
static int h_slen(char*s){return strlen(s);} static void h_scopy(char*d,char*s){strcpy(d,s);} static void h_sappend(char*d,char*s){strcat(d,s);}
static void h_pe(void){ perror("file"); }
static int errlvl; static void h_sel(int n){ errlvl=n; }
int main(int argc,char**argv){
  static struct dos_api a; os=&a; a.args=argv[1]?argv[1]:"";
  a.puts=h_puts;a.putc=h_putc;a.putd=h_putd;a.malloc=h_malloc;a.free=h_free;a.slen=h_slen;a.scopy=h_scopy;a.sappend=h_sappend;
  a.fopen=h_fopen;a.fgetc=h_fgetc;a.fputc=h_fputc;a.fclose=h_fclose;a.print_error=h_pe;a.set_errorlevel=h_sel;a.version=DOSAPI_VERSION;
  asm_main(); return errlvl; }   /* the exit status is the errorlevel ASM left */
