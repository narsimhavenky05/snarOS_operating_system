#ifndef LIB110_H
#define LIB110_H
#include "abi110.h"
extern int errno;
extern char **environ;
long sys110(long,long,long,long);
long read(int,void *,size_t);
long write(int,const void *,size_t);
long open(const char *,int);
long close(int);
long lseek(int,long);
long getpid(void);
long getppid(void);
void *memcpy(void *,const void *,size_t);
void *memmove(void *,const void *,size_t);
void *memset(void *,int,size_t);
int memcmp(const void *,const void *,size_t);
size_t strlen(const char *);
int strcmp(const char *,const char *);
int strncmp(const char *,const char *,size_t);
int decimal(const char *,unsigned *);
void number(unsigned);
void print(const char *);
void line(const char *);
char *getenv(const char *);
int setenv(const char *,const char *,int);
int unsetenv(const char *);
int envinit(char **);
int tokens(char *,char **);
#endif
