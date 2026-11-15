/* the kernel inside V32BIOS: no C compiler baked in (see mod/ccfiles.h, made by `make cc`) */
#define CCFILE_CC_SIZE 0
#define CCFILE_DOSMOD_SIZE 0
#define CCFILE_DOSAPI_SIZE 0
char *ccfile_cc = "";
char *ccfile_dosmod = "";
char *ccfile_dosapi = "";
#define CCFILE_SAMPLES 1
char *ccsample_name[CCFILE_SAMPLES];
char *ccsample_data[CCFILE_SAMPLES];
int ccsample_size[CCFILE_SAMPLES];
void ccsample_init(void) { }
