#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <crt0.h>
#include <dpmi.h>
#include "platform/plat.h"
#include "platform/plat_memory.h"

static FILE *out;
static int failures, mode, fail_alloc, old_calls;

int __wrap___dpmi_get_capabilities(int *flags, char *vendor);
int __real___dpmi_get_capabilities(int *flags, char *vendor);
int __wrap___dpmi_get_memory_information(__dpmi_memory_info *info);
int __real___dpmi_get_memory_information(__dpmi_memory_info *info);
int __real___dpmi_get_free_memory_information(__dpmi_free_mem_info *info);
int __wrap___dpmi_get_free_memory_information(__dpmi_free_mem_info *info);
int __wrap___dpmi_allocate_memory(__dpmi_meminfo *info);
int __real___dpmi_allocate_memory(__dpmi_meminfo *info);

int
__wrap___dpmi_get_capabilities(int *flags, char *vendor)
{
    if (mode == 6) return __real___dpmi_get_capabilities(flags, vendor);
    memset(vendor, 0, 128);
    *flags = 0;
    if (mode >= 7) {
        vendor[0] = mode == 10 ? 5 : 7;
        memcpy(vendor + 2, "CWSDPMI", 8);
        if (mode == 11) {
            memcpy(vendor + 2, "OTHER", 6);
        }
        return 0;
    }
    return -1;
}

int
__wrap___dpmi_get_memory_information(__dpmi_memory_info *info)
{
    if (mode == 6) return __real___dpmi_get_memory_information(info);
    if (mode == 13) {
        memset(info, 0xff, sizeof(*info));
        info->total_allocated_bytes_of_virtual_memory_host = 44ul * 1024ul;
        return 0;
    }
    if (mode >= 2) return -1;
    memset(info, 0xff, sizeof(*info));
    if (mode == 0) {
        info->total_allocated_bytes_of_virtual_memory_host = 123ul * 1024ul;
        info->total_available_bytes_of_virtual_memory_host = 0;
        info->total_allocated_bytes_of_virtual_memory_client = 7ul * 1024ul;
    }
    return 0;
}

int
__wrap___dpmi_get_free_memory_information(__dpmi_free_mem_info *info)
{
    if (mode == 6) return __real___dpmi_get_free_memory_information(info);
    old_calls++;
    memset(info, 0xff, sizeof(*info));
    info->largest_available_free_block_in_bytes = 64ul * 1024ul * 1024ul;
    if (mode == 2) {
        info->linear_address_space_size_in_pages = 1048576ul;
        info->free_linear_address_space_in_pages = 1024ul;
    } else if (mode == 4) {
        info->linear_address_space_size_in_pages = 1;
        info->free_linear_address_space_in_pages = 2;
    }
    if (mode >= 7) {
        info->total_number_of_physical_pages = 4096;
        info->size_of_paging_file_partition_in_pages = mode == 8 ? 0 : 8192;
        info->maximum_unlocked_page_allocation_in_pages = mode == 7 ? 11264 : 3072;
        if (mode == 9) {
            info->maximum_unlocked_page_allocation_in_pages = 12289;
        }
        if (mode == 12) {
            info->size_of_paging_file_partition_in_pages = ULONG_MAX;
        }
        if (mode == 14) {
            info->maximum_unlocked_page_allocation_in_pages = 0;
        }
        if (mode == 15) {
            info->total_number_of_physical_pages = 131072;
            info->size_of_paging_file_partition_in_pages = 917504;
            info->maximum_unlocked_page_allocation_in_pages = 524288;
        }
    }
    return mode == 5 ? -1 : 0;
}

int
__wrap___dpmi_allocate_memory(__dpmi_meminfo *info)
{
    if (fail_alloc) return -1;
    return __real___dpmi_allocate_memory(info);
}

static void
expect(int yes, const char *message)
{
    if (!yes) {
        fprintf(out, "FAIL %s\n", message);
        failures++;
    }
}

static void
test_stats(void)
{
    PlatMemStats stats;
    unsigned long used, phys;
    int i;

    plat_mem_stats(NULL);
    mode = 0;
    plat_mem_stats(&stats);
    expect(stats.have_virtual_allocated && stats.virtual_allocated_k == 123,
           "050Bh uses host total, not client total");
    expect(stats.have_virtual_available && stats.virtual_available_k == 0,
           "zero available is valid");
    expect(old_calls == 0, "050Bh success skips legacy query");
    expect(stats.used_k >= __djgpp_memory_handle_size[0] / 1024ul && stats.used_k > 0,
           "program total includes startup allocation");
    plat_mem_info(&phys, &used);
    expect(used == stats.used_k, "compatibility accessor agrees");
    mode = 1;
    plat_mem_stats(&stats);
    expect(!stats.have_virtual_allocated && !stats.have_virtual_available,
           "sentinel fields remain unavailable");
    mode = 2;
    plat_mem_stats(&stats);
    expect(stats.have_virtual_allocated
               && stats.virtual_allocated_k == (1048576ul - 1024ul) * 4ul,
           "legacy allocated ranges near 4 GiB do not overflow");
    expect(!stats.have_virtual_available, "largest free block is not total available");
    for (i = 3; i <= 5; i++) {
        mode = i;
        plat_mem_stats(&stats);
        expect(!stats.have_virtual_allocated && !stats.have_virtual_available,
               "missing, inconsistent, or failed legacy data is unavailable");
    }
    mode = 7;
    plat_mem_stats(&stats);
    expect(stats.have_virtual_allocated && stats.virtual_allocated_k == 4096,
           "CWSDPMI allocated equals physical plus swap minus remaining");
    expect(stats.have_virtual_available && stats.virtual_available_k == 45056,
           "CWSDPMI remaining backed virtual capacity");
    mode = 8;
    plat_mem_stats(&stats);
    expect(stats.have_virtual_allocated && stats.virtual_allocated_k == 4096
               && stats.have_virtual_available && stats.virtual_available_k == 12288,
           "CWSDPMI without swap still reports virtual allocation and capacity");
    for (i = 9; i <= 12; i++) {
        mode = i;
        plat_mem_stats(&stats);
        expect(
            !stats.have_virtual_allocated && !stats.have_virtual_available,
            "CWSDPMI fallback rejects bad totals, unknown releases/hosts and sentinels");
    }
    mode = 13;
    plat_mem_stats(&stats);
    expect(stats.have_virtual_allocated && stats.virtual_allocated_k == 44
               && stats.have_virtual_available && stats.virtual_available_k == 12288,
           "legacy supplement preserves a valid 050Bh field");
    mode = 14;
    plat_mem_stats(&stats);
    expect(stats.have_virtual_available && stats.virtual_available_k == 0,
           "CWSDPMI zero remaining capacity is valid");
    mode = 15;
    plat_mem_stats(&stats);
    expect(stats.have_virtual_allocated && stats.virtual_allocated_k == 2097152ul
               && stats.have_virtual_available
               && stats.virtual_available_k == 2097152ul,
           "CWSDPMI 4 GiB capacity converts without overflow");
    fputs("050Bh host totals, zero, sentinels, legacy fields and failures checked\n",
          out);
}

static void
test_accounting(void)
{
    PlatMemStats before, during, after;
    unsigned char *p;
    unsigned long long direct;
    unsigned long i;

    p = plat_block_alloc(65536);
    plat_block_free(p);
    mode = 0;
    plat_mem_stats(&before);
    direct = plat_block_direct_bytes();
    p = plat_block_alloc(2ul * 1024ul * 1024ul);
    expect(p != NULL, "large block allocated");
    if (p == NULL) return;
    for (i = 0; i < 2ul * 1024ul * 1024ul; i += 4096) {
        p[i] = 1;
    }
    plat_mem_stats(&during);
    expect(plat_block_direct_bytes() >= direct + 2ul * 1024ul * 1024ul,
           "large allocation counted separately from heap");
    expect(during.used_k >= before.used_k + 2048ul,
           "Finder total includes large picture allocation");
    expect(plat_block_realloc(p, 65536) == p, "shrinking retains allocation");
    expect(plat_block_direct_bytes() > direct + 65536ul,
           "shrink counts reserved allocation, not requested size");
    plat_block_free(p);
    plat_mem_stats(&after);
    expect(plat_block_direct_bytes() == direct, "free removes direct allocation");
    expect(after.used_k <= during.used_k - 2048ul, "free reduces Finder total");
    fail_alloc = 1;
    p = plat_block_alloc(65536);
    fail_alloc = 0;
    expect(p != NULL, "DPMI failure falls back to heap");
    expect(plat_block_direct_bytes() == direct, "heap fallback is not counted twice");
    plat_block_free(p);
    fprintf(out, "Finder KiB: before=%lu image=%lu closed=%lu\n", before.used_k,
            during.used_k, after.used_k);
}

static void
test_native_host(void)
{
    PlatMemStats before, during, after;
    unsigned char *p;
    char vendor[128];
    int flags, cwsdpmi;
    unsigned long i;

    mode = 6;
    memset(vendor, 0, sizeof(vendor));
    flags = 0;
    cwsdpmi = __dpmi_get_capabilities(&flags, vendor) == 0 && vendor[0] == 7
              && vendor[1] == 0 && memcmp(vendor + 2, "CWSDPMI", 8) == 0;
    fprintf(out, "Native host: %.126s release %u.%u\n", vendor + 2,
            (unsigned)(unsigned char)vendor[0], (unsigned)(unsigned char)vendor[1]);
    plat_mem_stats(&before);
    expect(before.physical_k > 0 && before.used_k > 0,
           "native host preserves physical and program totals");
    if (cwsdpmi) {
        expect(before.have_virtual_allocated && before.have_virtual_available,
               "real CWSDPMI r7 supplies both virtual figures");
    }
    p = plat_block_alloc(2ul * 1024ul * 1024ul);
    expect(p != NULL, "native virtual accounting allocation");
    if (p == NULL) return;
    for (i = 0; i < 2ul * 1024ul * 1024ul; i += 4096) {
        p[i] = 1;
    }
    plat_mem_stats(&during);
    plat_block_free(p);
    plat_mem_stats(&after);
    if (cwsdpmi) {
        expect(during.virtual_allocated_k >= before.virtual_allocated_k + 2048,
               "real CWSDPMI virtual allocation rises for picture block");
        expect(after.virtual_allocated_k == before.virtual_allocated_k,
               "real CWSDPMI virtual allocation returns after free");
        expect(during.virtual_available_k + 2048 <= before.virtual_available_k,
               "real CWSDPMI available budget falls for picture block");
        expect(after.virtual_available_k >= during.virtual_available_k + 2048,
               "real CWSDPMI available budget recovers after free");
    }
    fprintf(
        out,
        "Native virtual KiB: allocated=%lu -> %lu -> %lu; available=%lu -> %lu -> %lu\n",
        before.virtual_allocated_k, during.virtual_allocated_k,
        after.virtual_allocated_k, before.virtual_available_k,
        during.virtual_available_k, after.virtual_available_k);
}

int
main(void)
{
    out = fopen("MEMORY.OUT", "wt");
    if (out == NULL) return 1;
    plat_init_ex("");
    old_calls = 0;
    test_stats();
    test_accounting();
    test_native_host();
    fprintf(out, "RESULT %s\n", failures ? "FAIL" : "OK");
    fclose(out);
    return failures ? 1 : 0;
}
