/*
 * psp_selfreport - guarded app self-report for the PSP Performance Studio sampler.
 *
 * The kernel sampler cannot always query a user module's text range. The app reports its
 * own name, base and size to host0:/sampler/app.txt; the sampler appends that entry to
 * its module table so hotpaths can attribute user samples to symbols.
 *
 * Compiled only under PSP_PROFILE_SELF=1. PSP_PROFILE_SELF=0 builds compile every call
 * out, so default probe and sample behaviour is unchanged.
 */

#ifndef PSP_SELFREPORT_H
#define PSP_SELFREPORT_H

#ifndef PSP_PROFILE_SELF
#define PSP_PROFILE_SELF 0
#endif

#if PSP_PROFILE_SELF

#include <pspiofilemgr.h>
#include <pspmodulemgr.h>
#include <stdio.h>
#include <string.h>

static inline void PspProfileSelfReport(const char *module)
{
    sceIoMkdir("host0:/sampler", 0777);
    SceUID ids[64];
    int count = 0;
    if (sceKernelGetModuleIdList(ids, 64, &count) < 0) return;
    for (int i = 0; i < count; ++i)
    {
        SceKernelModuleInfo info;
        info.size = sizeof(info);
        if (sceKernelQueryModuleInfo(ids[i], &info) < 0) continue;
        char clean[28];
        const char *src = info.name;
        int n = 0;
        if (*src == '"') ++src;
        while (*src != '\0' && *src != '"' && n < 27) clean[n++] = *src++;
        clean[n] = '\0';
        if (strcmp(clean, module) != 0) continue;
        char line[128];
        snprintf(line, sizeof(line), "name=%s\nbase=%u\nsize=%u\n", clean,
                 (unsigned int)info.text_addr, (unsigned int)info.text_size);
        SceUID fd = sceIoOpen("host0:/sampler/app.txt", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0666);
        if (fd >= 0) { sceIoWrite(fd, line, (SceSize)strlen(line)); sceIoClose(fd); }
        return;
    }
}

#define PSP_PROFILE_SELF_REPORT(module) PspProfileSelfReport(module)

#else

#define PSP_PROFILE_SELF_REPORT(module) ((void)0)

#endif

#endif
