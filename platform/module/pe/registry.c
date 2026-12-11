/**
 * @file registry.c
 * @brief 从主程序的 PE 段收集模块表。
 * @copyright Copyright (c) 2026 Simon Xiao (eventhub_os, MIT)
 * @copyright Copyright (c) 2026 nanosig contributors
 */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include <nanosig/internal/ns_module_registry.h>
#include <nanosig/nanosig_status.h>
#include <nanosig_platform_module.h>

static int is_module_section(const IMAGE_SECTION_HEADER *section)
{
    const BYTE *name = section->Name;
    return memcmp(name, NS_PE_MODULE_SECTION_PREFIX, 3) == 0 &&
           name[3] >= '0' && name[3] <= '9' && name[4] == '.' &&
           name[5] >= '0' && name[5] <= '9' && name[6] == '.' &&
           name[7] >= '0' && name[7] <= '9';
}

int ns_module_registry_open(ns_module_registry_t *registry)
{
    *registry = (ns_module_registry_t){0};
    const unsigned char *base = (const unsigned char *)GetModuleHandleW(NULL);
    if (base == NULL) {
        return NS_E_CORRUPT;
    }
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)(const void *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) {
        return NS_E_CORRUPT;
    }
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(const void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return NS_E_CORRUPT;
    }

    const IMAGE_SECTION_HEADER *sections = IMAGE_FIRST_SECTION(nt);
    const IMAGE_SECTION_HEADER *ordered[64];
    size_t count = 0;
    size_t bytes = 0;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const IMAGE_SECTION_HEADER *section = &sections[i];
        if (!is_module_section(section)) {
            continue;
        }
        const size_t size = section->Misc.VirtualSize;
        if (size % sizeof(ns_module_record_t) != 0 || size > SIZE_MAX - bytes) {
            return NS_E_CORRUPT;
        }
        if (count == sizeof(ordered) / sizeof(ordered[0])) {
            return NS_E_RANGE;
        }
        size_t pos = count;
        while (pos > 0 && memcmp(ordered[pos - 1]->Name, section->Name, sizeof(section->Name)) > 0) {
            ordered[pos] = ordered[pos - 1];
            --pos;
        }
        ordered[pos] = section;
        ++count;
        bytes += size;
    }
    if (bytes == 0) {
        return NS_OK;
    }

    ns_module_record_t *records = malloc(bytes);
    if (records == NULL) {
        return NS_E_NOMEM;
    }
    unsigned char *output = (unsigned char *)records;
    for (size_t i = 0; i < count; ++i) {
        const void *source = base + ordered[i]->VirtualAddress;
        memcpy(output, source, ordered[i]->Misc.VirtualSize);
        output += ordered[i]->Misc.VirtualSize;
    }
    registry->records = records;
    registry->count = bytes / sizeof(*records);
    return NS_OK;
}

void ns_module_registry_close(ns_module_registry_t *registry)
{
    free((void *)registry->records);
    *registry = (ns_module_registry_t){0};
}
