#ifndef STREAM64_H
#define STREAM64_H

#include "storage64.h"

#define STREAM64_BUFFER_SIZE 1024u

struct stream64 {
    struct vfs64_node node;

    size_t position;
    size_t buffer_offset;
    size_t buffer_length;

    uint8_t buffer[STREAM64_BUFFER_SIZE];

    unsigned opened;
};

int stream64_open(struct stream64 *stream,
                  const char *path);

int stream64_read(struct stream64 *stream,
                  void *destination,
                  size_t bytes,
                  size_t *bytes_read);

int stream64_seek(struct stream64 *stream,
                  size_t position);

int stream64_eof(const struct stream64 *stream);

void stream64_close(struct stream64 *stream);

#endif
