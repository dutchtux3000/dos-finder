#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "fs/ini.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifndef O_TEXT
#define O_TEXT 0
#endif

int
ini_open(const char *path, const char *backup, size_t max_size, FILE **out)
{
    struct stat status;

    *out = NULL;
    if (stat(path, &status) != 0) {
        if (errno != ENOENT || backup == NULL) return errno;
        path = backup;
        if (stat(path, &status) != 0) return errno;
    }
    if (!S_ISREG(status.st_mode)
        || (max_size && (unsigned long)status.st_size > max_size)) {
        return EINVAL;
    }
    *out = fopen(path, "r");
    return *out ? 0 : (errno ? errno : EIO);
}

int
ini_read_line(FILE *file, char *line, size_t capacity)
{
    size_t length;
    int ch, previous, error;

    if (capacity == 0) return -EINVAL;

    /* Delay the previous byte so CRLF fits wherever LF would fit. */
    length = 0;
    previous = EOF;
    error = 0;
    while ((ch = fgetc(file)) != EOF && ch != '\n') {
        if (previous != EOF) {
            if (length + 1 < capacity) {
                line[length++] = (char)previous;
            } else {
                error = ENAMETOOLONG;
            }
        }
        if (ch == '\0' && !error) {
            error = EINVAL;
        }
        previous = ch;
    }
    if (ferror(file)) return -EIO;
    if (ch == EOF && previous == EOF) return 0;
    if (previous != EOF && previous != '\r') {
        if (length + 1 < capacity) {
            line[length++] = (char)previous;
        } else {
            error = ENAMETOOLONG;
        }
    }
    line[length] = '\0';
    return error ? -error : 1;
}

char *
ini_section(char *line)
{
    size_t length;

    if (line[0] != '[') return NULL;
    length = strlen(line);
    if (length < 2 || line[length - 1] != ']') return NULL;
    line[length - 1] = '\0';
    return line + 1;
}

char *
ini_value(char *line)
{
    char *equals;

    equals = strchr(line, '=');
    if (equals == NULL) return NULL;
    *equals = '\0';
    return equals + 1;
}

struct IniWriter {
    FILE *file;
    const char *ending;
    int error;
};

void
ini_write_line(IniWriter *writer, const char *line)
{
    if (writer->error) return;
    if (strpbrk(line, "\r\n") != NULL) {
        writer->error = EINVAL;
    } else if (fprintf(writer->file, "%s%s", line, writer->ending) < 0) {
        writer->error = errno ? errno : EIO;
    }
}

void
ini_write_section(IniWriter *writer, const char *section)
{
    if (writer->error) return;
    if (!section[0] || strpbrk(section, "[]\r\n") != NULL) {
        writer->error = EINVAL;
    } else if (fprintf(writer->file, "[%s]%s", section, writer->ending) < 0) {
        writer->error = errno ? errno : EIO;
    }
}

void
ini_write_key_value(IniWriter *writer, const char *key, const char *value)
{
    if (writer->error) return;
    if (!key[0] || strchr("[;#", key[0]) != NULL || strpbrk(key, "=\r\n") != NULL
        || strpbrk(value, "\r\n") != NULL) {
        writer->error = EINVAL;
    } else if (fprintf(writer->file, "%s=%s%s", key, value, writer->ending) < 0) {
        writer->error = errno ? errno : EIO;
    }
}

void
ini_write_int(IniWriter *writer, const char *key, int value)
{
    char text[32];

    snprintf(text, sizeof(text), "%d", value);
    ini_write_key_value(writer, key, text);
}

static FILE *
open_stage(char *temp, size_t prefix, int binary)
{
    static unsigned serial;
    const char *mode;
    int flags, fd, i, error;
    FILE *file;

    mode = binary ? "wb" : "w";
    flags = O_WRONLY | O_CREAT | O_EXCL | (binary ? O_BINARY : O_TEXT);
    for (i = 0; i < 128; i++) {
        snprintf(temp + prefix, 13, "~I%05X.TMP", ++serial & 0xFFFFu);
        fd = open(temp, flags, 0600);
        if (fd >= 0) {
            file = fdopen(fd, mode);
            if (file == NULL) {
                error = errno;
                close(fd);
                unlink(temp);
                errno = error;
            }
            return file;
        }
        if (errno != EEXIST) return NULL;
    }
    return NULL;
}

static int
replace_file(const char *path, const char *backup, const char *temp)
{
    struct stat status;
    int moved, error;

    moved = 0;
    if (stat(path, &status) == 0) {
        if (!S_ISREG(status.st_mode)) return EINVAL;
        if (unlink(backup) != 0 && errno != ENOENT) return errno;
        if (rename(path, backup) != 0) return errno;
        moved = 1;
    } else if (errno != ENOENT) {
        return errno;
    }
    if (rename(temp, path) != 0) {
        error = errno ? errno : EIO;
        if (moved) {
            /* If rollback fails, leave the backup available to the reader. */
            rename(backup, path);
        }
        return error;
    }
    unlink(backup);
    return 0;
}

int
ini_save(const char *path, const char *backup, int crlf, IniWrite write, void *context)
{
    char *temp;
    size_t i, prefix;
    IniWriter writer;
    int error;

    prefix = 0;
    for (i = 0; path[i]; i++) {
        if (path[i] == '/' || path[i] == '\\' || (i == 1 && path[i] == ':')) {
            prefix = i + 1;
        }
    }
    temp = malloc(prefix + 13);
    if (temp == NULL) return ENOMEM;
    memcpy(temp, path, prefix);
    writer.file = open_stage(temp, prefix, crlf);
    if (writer.file == NULL) {
        error = errno ? errno : EIO;
    } else {
        writer.ending = crlf ? "\r\n" : "\n";
        writer.error = 0;
        error = write(&writer, context);
        if (writer.error) {
            error = writer.error;
        }
        if (fclose(writer.file) != 0 && !error) {
            error = errno ? errno : EIO;
        }
        if (!error) {
            error = replace_file(path, backup, temp);
        }
        if (error) {
            unlink(temp);
        }
    }
    free(temp);
    return error;
}
