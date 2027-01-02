#ifndef ACCOUNT120_H
#define ACCOUNT120_H
#include <stdint.h>
struct credential120 { unsigned uid,gid; };
struct credential120 active120(void);
struct credential120 caller120(void);
int allow120(const char *,int);
void login120(void);
int command120(char *);
int ended120(void);
const char *name120(void);
const char *home120(void);
void reset120(void);
void cleanjobs120(void);
void derive120(const char *,const uint8_t *,uint32_t,uint8_t *);
void wipe120(void *,unsigned);
#endif
