#ifndef FINDER_INI_H
#define FINDER_INI_H

#include <stddef.h>
#include <stdio.h>

/* Paths are native to the running platform. Fall back only if the primary
 * is missing. Pass NULL for no backup and zero for no file size limit. */
int ini_open(const char *path, const char *backup, size_t max_size, FILE **out);

/* Returns 1 for a line, 0 at EOF, or a negative errno. Overlong and invalid
 * lines are consumed in full. The caller supplies the line buffer. */
int ini_read_line(FILE *file, char *line, size_t capacity);
char *ini_section(char *line);
char *ini_value(char *line);

typedef struct IniWriter IniWriter;

/* The writer remembers its first error. A failed write aborts the save
 * even if the callback returns zero. Line text excludes the line ending. */
void ini_write_line(IniWriter *writer, const char *line);
void ini_write_section(IniWriter *writer, const char *section);
void ini_write_key_value(IniWriter *writer, const char *key, const char *value);
void ini_write_int(IniWriter *writer, const char *key, int value);

/* Callback and save return zero or a positive errno. Use crlf to force
 * DOS line endings even on the Linux build. */
typedef int (*IniWrite)(IniWriter *writer, void *context);
int ini_save(const char *path, const char *backup, int crlf, IniWrite write,
             void *context);

#endif
