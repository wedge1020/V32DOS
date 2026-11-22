/* the kernel inside V32BIOS: no C compiler baked in (see mod/ccfiles.h, made by `make cc`) */
#define CCFILE_CC_SIZE 0
#define CCFILE_VAS_SIZE 0
char *ccfile_cc = "";
char *ccfile_vas = "";
#define CCFILE_SAMPLES 1
char *ccsample_name[CCFILE_SAMPLES];
char *ccsample_data[CCFILE_SAMPLES];
int ccsample_size[CCFILE_SAMPLES];
void ccsample_init(void) { }
#define CCFILE_INCS 1
char *ccinc_name[CCFILE_INCS];
char *ccinc_data[CCFILE_INCS];
int ccinc_size[CCFILE_INCS];
void ccinc_init(void) { }
