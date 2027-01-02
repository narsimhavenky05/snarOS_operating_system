#ifndef SNAROS_SHELL55_H
#define SNAROS_SHELL55_H
struct edit55 { char text[128]; unsigned len,pos; };
void edit55_key(struct edit55 *,int);
void edit55_replace(struct edit55 *,const char *);
void edit55_end(struct edit55 *);
void shell55_line(char *);
void shell90_result(int);
int shell100_launch(const char **,unsigned);
void shell55_trace(const char *cmd);
void shell55_builtin(char *);
const char *storage64_cwd(void);
#endif
