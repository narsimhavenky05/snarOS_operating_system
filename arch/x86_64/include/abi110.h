#ifndef ABI110_H
#define ABI110_H
#include <stdint.h>
#include <stddef.h>
#define ARG110 16
#define ENV110 16
#define STAGES110 4
enum { LEGACY110=12, SPAWN110, WAIT110, MODE110, EXPORT110, CWD110, STATUS110 };
/* Fixed-size inline arguments. No user pointers inside a spawn request. */
struct arg110 { unsigned argc; char packed[192]; };
struct launch110 { unsigned count; struct arg110 stage[STAGES110]; };
struct env110 { char entry[ENV110][128]; };
#endif
