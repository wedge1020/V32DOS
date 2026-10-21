/* ****************************************************************************
 *  zmhost.c -- run mod/zm.c on a PC, to test the interpreter without the
 *  console: a fake `os` (stdout for the screen, a line of stdin for each
 *  input, plain files for the file API).
 *
 *      cc -w -I mod -o zmhost examples/zmhost.c
 *      printf 'look\nopen mailbox\nquit\ny\n' | ./zmhost zork1.z3
 *
 *  (story path at most 63 characters, like a DOS path.) The status line goes
 *  to stderr. Not part of the cartridge.
 * ****************************************************************************/
/* host harness: runs mod/zm.c on a PC with a fake `os` (stdout, stdin lines) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define main zm_main
#include "zm.c"
#undef main
#undef slen
#undef scopy
#undef sappend
#undef upch
#undef streq
#include <stdio.h>
static struct dos_api api;
static FILE *files[16];
static int h_fopen(char *n, int w){ int i; for(i=1;i<16;i++) if(!files[i]){ files[i]=fopen(n,w?"wb":"rb"); return files[i]?i:-1;} return -1;}
static int h_fgetc(int h){ return fgetc(files[h]); }
static int h_fputc(int h,int c){ return fputc(c,files[h]); }
static int h_fclose(int h){ fclose(files[h]); files[h]=0; return 0; }
static void h_puts(char*s){ fputs(s,stdout);} static void h_putc(int c){ putchar(c);} static void h_putd(int n){ printf("%d",n);}
static void *h_malloc(int w){ return calloc(w,sizeof(int)); } static void h_free(void*p){ free(p);} 
static int h_slen(char*s){return strlen(s);} static void h_scopy(char*d,char*s){strcpy(d,s);} static void h_sappend(char*d,char*s){strcat(d,s);}
static int h_getline(char*buf,int max){ char t[512]; if(!fgets(t,sizeof t,stdin)){ strcpy(buf,"quit"); } int n=strlen(t); while(n&&(t[n-1]=='\n'||t[n-1]=='\r'))t[--n]=0; if(n>max-1)n=max-1; memcpy(buf,t,n); buf[n]=0; printf("%s\n",buf); return n; }
static int h_getkey(void){ return 13; } static int h_ticks(void){ return 12345; }
static void h_nop0(void){} static void h_goto(int r,int c){} static void h_attr(int a){}
static void h_text(int r,int c,char*s,int a){ if(r==0&&c==1) fprintf(stderr,"[status] %s\n",s);} static void h_fill(int r,int c,int h,int w,int cell){}
static void h_pe(void){ perror("file"); }
int main(int argc,char**argv){
  static struct dos_api a; os=&a; a.args=argv[1];
  a.puts=h_puts;a.putc=h_putc;a.putd=h_putd;a.malloc=h_malloc;a.free=h_free;a.slen=h_slen;a.scopy=h_scopy;a.sappend=h_sappend;
  a.fopen=h_fopen;a.fgetc=h_fgetc;a.fputc=h_fputc;a.fclose=h_fclose;a.print_error=h_pe;a.cls=h_nop0;
  a.getline=h_getline;a.getkey=h_getkey;a.ticks=h_ticks;a.term_goto=h_goto;a.term_attr=h_attr;a.term_text=h_text;a.term_fill=h_fill;
  zm_main(); return 0; }
