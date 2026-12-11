/**
 * @file registry.c
 * @brief 从主程序的 Mach-O 段收集模块表。
 * @copyright Copyright (c) 2025 Simon Xiao (eventhub_os, MIT)
 * @copyright Copyright (c) 2026 nanosig contributors
 */

#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <nanosig/internal/ns_module_registry.h>
#include <nanosig/nanosig_status.h>
#include <nanosig_platform_module.h>

static int find_module_segment(const struct mach_header_64 *header,
                               const struct segment_command_64 **result)
{
    const unsigned char *commands = (const unsigned char *)(header + 1);
    size_t remaining = header->sizeofcmds;

    for (uint32_t i = 0; i < header->ncmds; ++i) {
        if (remaining < sizeof(struct load_command)) {
            return NS_E_CORRUPT;
        }
        const struct load_command *command = (const struct load_command *)(const void *)commands;
        if (command->cmdsize < sizeof(*command) || command->cmdsize > remaining ||
            command->cmdsize % _Alignof(struct segment_command_64) != 0) {
            return NS_E_CORRUPT;
        }
        if (command->cmd == LC_SEGMENT_64) {
            const struct segment_command_64 *segment = (const struct segment_command_64 *)(const void *)commands;
            if (command->cmdsize < sizeof(*segment) ||
                segment->nsects > (command->cmdsize - sizeof(*segment)) / sizeof(struct section_64)) {
                return NS_E_CORRUPT;
            }
            if (strncmp(segment->segname, NS_MACHO_MODULE_SEGMENT, sizeof(segment->segname)) == 0) {
                *result = segment;
                break;
            }
        }
        remaining -= command->cmdsize;
        commands += command->cmdsize;
    }
    return NS_OK;
}

int ns_module_registry_open(ns_module_registry_t *registry)
{
    *registry = (ns_module_registry_t){0};
    const struct mach_header_64 *header = (const struct mach_header_64 *)(const void *)_dyld_get_image_header(0);
    if (header == NULL || header->magic != MH_MAGIC_64) {
        return NS_E_CORRUPT;
    }
    const struct segment_command_64 *segment = NULL;
    int rc = find_module_segment(header, &segment);
    if (rc != NS_OK || segment == NULL || segment->nsects == 0) {
        return rc;
    }

    const struct section_64 *sections = (const struct section_64 *)(const void *)(segment + 1);
    size_t bytes = 0;
    for (uint32_t i = 0; i < segment->nsects; ++i) {
        if (sections[i].size % sizeof(ns_module_record_t) != 0 || sections[i].size > SIZE_MAX - bytes) {
            return NS_E_CORRUPT;
        }
        bytes += sections[i].size;
    }
    if (bytes == 0) {
        return NS_OK;
    }

    const struct section_64 **ordered = malloc((size_t)segment->nsects * sizeof(*ordered));
    if (ordered == NULL) {
        return NS_E_NOMEM;
    }
    // 与 EH 一样按段名排序，保留相同优先级段内的链接顺序。
    for (uint32_t i = 0; i < segment->nsects; ++i) {
        uint32_t pos = i;
        while (pos > 0 && strncmp(ordered[pos - 1]->sectname, sections[i].sectname,
                                  sizeof(sections[i].sectname)) > 0) {
            ordered[pos] = ordered[pos - 1];
            --pos;
        }
        ordered[pos] = &sections[i];
    }

    ns_module_record_t *records = malloc(bytes);
    if (records == NULL) {
        free(ordered);
        return NS_E_NOMEM;
    }
    const uintptr_t slide = (uintptr_t)_dyld_get_image_vmaddr_slide(0);
    unsigned char *output = (unsigned char *)records;
    for (uint32_t i = 0; i < segment->nsects; ++i) {
        const void *source = (const void *)((uintptr_t)ordered[i]->addr + slide);
        memcpy(output, source, ordered[i]->size);
        output += ordered[i]->size;
    }
    free(ordered);
    registry->records = records;
    registry->count = bytes / sizeof(*records);
    return NS_OK;
}

void ns_module_registry_close(ns_module_registry_t *registry)
{
    free((void *)registry->records);
    *registry = (ns_module_registry_t){0};
}
