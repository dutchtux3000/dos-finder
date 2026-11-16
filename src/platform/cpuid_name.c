#include <stdio.h>
#include <string.h>
#ifdef __DJGPP__
#include <dpmi.h>
#endif
#include "platform/plat.h"
#include "libcpuid.h"

/* libcpuid.h is included only here. It pulls in stdbool.h. */

static int
copy_name(char *out, int n, const char *name)
{
    int i;

    if (name == NULL || name[0] == '\0') {
        return 0;
    }
    i = 0;
    while (name[i] != '\0' && i < n - 1) {
        out[i] = name[i];
        i++;
    }
    out[i] = '\0';
    return 1;
}

static int
name_from_id(const struct cpu_id_t *id, char *out, int n)
{
    const char *name;

    name = id->brand_str[0] != '\0' ? id->brand_str : id->cpu_codename;
    return copy_name(out, n, name);
}

#ifndef __DJGPP__
static int
linux_model_name(char *out, int n)
{
    FILE *fp;
    char line[256];
    const char *p;
    int i;

    if (out == NULL || n < 2) {
        return 0;
    }
    out[0] = '\0';
    fp = fopen("/proc/cpuinfo", "r");
    if (fp == NULL) {
        return 0;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (strncmp(line, "model name", 10) != 0) {
            continue;
        }
        p = line + 10;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p != ':') {
            continue;
        }
        p++;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        i = 0;
        while (p[i] != '\0' && p[i] != '\n' && p[i] != '\r' && i < n - 1) {
            out[i] = p[i];
            i++;
        }
        while (i > 0 && (out[i - 1] == ' ' || out[i - 1] == '\t')) {
            i--;
        }
        out[i] = '\0';
        fclose(fp);
        return i > 0;
    }
    fclose(fp);
    return 0;
}
#endif

int
plat_cpu_identify(char *out, int n)
{
    struct cpu_raw_data_t raw;
    struct cpu_id_t id;

    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (out == NULL || n < 2) {
        return 0;
    }
    /* NULL disables warnf. Identification must not print. */
    cpuid_set_warn_function(NULL);
    if (cpuid_get_raw_data(&raw) != 0) {
        return 0;
    }
    if (cpu_identify(&raw, &id) != 0) {
        return 0;
    }
    return name_from_id(&id, out, n);
}

int
plat_cpu_identify_file(const char *path, char *out, int n)
{
    struct cpu_raw_data_t raw;
    struct cpu_id_t id;

    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (path == NULL || out == NULL || n < 2) {
        return 0;
    }
    cpuid_set_warn_function(NULL);
    if (cpuid_deserialize_raw_data(&raw, path) != 0) {
        return 0;
    }
    if (cpu_identify(&raw, &id) != 0) {
        return 0;
    }
    return name_from_id(&id, out, n);
}

int
plat_cpu_name(char *out, int n)
{
#ifdef __DJGPP__
    __dpmi_version_ret vr;
#endif

    if (plat_cpu_identify(out, n)) {
        return 1;
    }
#ifdef __DJGPP__
    if (out == NULL || n < 2) {
        return 0;
    }
    out[0] = '\0';
    if (__dpmi_get_version(&vr) != 0) {
        return 0;
    }
    return plat_cpu_label(vr.cpu, out, n);
#else
    return linux_model_name(out, n);
#endif
}
