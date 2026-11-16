#include "libcpuid.h"
#include "recog_arm.h"

/*
 * x86 identify still references the ARM entry points. The ARM sources
 * are not compiled. These stubs are unused on x86 identification.
 */

int
cpuid_identify_arm(struct cpu_raw_data_t *raw, struct cpu_id_t *data)
{
    (void)raw;
    (void)data;
    return ERR_CPU_UNKN;
}

void
cpuid_get_list_arm(cpu_vendor_t vendor, struct cpu_list_t *list)
{
    (void)vendor;
    (void)list;
}

cpu_purpose_t
cpuid_identify_purpose_arm(struct cpu_raw_data_t *raw)
{
    (void)raw;
    return PURPOSE_GENERAL;
}
