#ifndef SNAROS_STREAM64_CHECK_H
#define SNAROS_STREAM64_CHECK_H
#include "stream64.h"

/* The same read-only check runs on the hosted fixture and after VirtIO mount. */
static inline int stream64_check(void)
{
    struct stream64 s;
    uint8_t bytes[16];
    size_t n;
    if (!stream64_open(&s, "/docs/chain.txt")) return 0;
    int ok = stream64_seek(&s, 1019) &&
             stream64_read(&s, bytes, sizeof bytes, &n) && n == sizeof bytes;
    for (unsigned i = 0; ok && i < sizeof bytes; ++i)
        ok = bytes[i] == 'A' + (1019 + i) % 26;
    ok = ok && stream64_seek(&s, 1300) &&
         stream64_read(&s, bytes, sizeof bytes, &n) && n == 1 &&
         bytes[0] == 'A' && stream64_eof(&s) &&
         stream64_read(&s, bytes, 1, &n) && !n &&
         !stream64_seek(&s, 1302) && stream64_eof(&s) &&
         stream64_seek(&s, 1) && !stream64_eof(&s) &&
         stream64_read(&s, bytes, 1, &n) && n == 1 && bytes[0] == 'B';
    stream64_close(&s);
    return ok && !stream64_seek(&s, 0);
}
#endif
