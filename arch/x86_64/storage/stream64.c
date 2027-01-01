#include "stream64.h"

/* Read-only stream. Reopen after changes to the file or volume.
 * One caller owns a stream. Output buffers must not alias its state. */
void stream64_close(struct stream64 *s)
{
    if (!s) return;
    s->opened = 0;
    s->position = 0;
    s->buffer_offset = 0;
    s->buffer_length = 0;
}

int stream64_open(struct stream64 *s, const char *path)
{
    if (!s) return 0;
    stream64_close(s);
    if (!path || path[0] != '/' || !vfs64_lookup(path, &s->node) ||
        s->node.directory || s->node.size > VFS64_FILE_LIMIT)
        return 0;

    s->opened = 1;
    return 1;
}

int stream64_seek(struct stream64 *s, size_t pos)
{
    if (!s || !s->opened || pos > s->node.size) return 0;
    s->position = pos;
    return 1;
}

int stream64_eof(const struct stream64 *s)
{
    return s && s->opened && s->position == s->node.size;
}

static int refill(struct stream64 *s)
{
    size_t start = s->position - s->position % STREAM64_BUFFER_SIZE;
    size_t count = s->node.size - start;
    if (count > STREAM64_BUFFER_SIZE) count = STREAM64_BUFFER_SIZE;

    /* A failed range read may partially overwrite the old cache. */
    s->buffer_length = 0;
    if (!vfs64_read_range(&s->node, start, s->buffer, count)) return 0;
    s->buffer_offset = start;
    s->buffer_length = count;
    return 1;
}

/* EOF is a successful short read. On I/O failure, bytes_read and position
 * reflect only the prefix already delivered from valid cache windows. */
int stream64_read(struct stream64 *s, void *destination, size_t bytes,
                  size_t *bytes_read)
{
    if (!bytes_read) return 0;
    *bytes_read = 0;
    if (!s || !s->opened || (!destination && bytes) ||
        s->position > s->node.size) return 0;

    uint8_t *out = destination;
    size_t remaining = s->node.size - s->position;
    if (bytes > remaining) bytes = remaining;

    while (bytes) {
        if (s->position < s->buffer_offset ||
            s->position - s->buffer_offset >= s->buffer_length) {
            if (!refill(s)) return 0;
        }
        size_t offset = s->position - s->buffer_offset;
        size_t count = s->buffer_length - offset;
        if (count > bytes) count = bytes;
        for (size_t i = 0; i < count; i++)
            out[i] = s->buffer[offset + i];
        out += count;
        *bytes_read += count;
        s->position += count;
        bytes -= count;
    }
    return 1;
}
