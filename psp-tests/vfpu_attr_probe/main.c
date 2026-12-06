/* vfpu_attr_probe - P11-S5 T4: does pspvfpu_initcontext() set the thread's VFPU attribute? */
#include <pspkernel.h>
#include <pspthreadman.h>
#include <pspvfpu.h>
#include <stdio.h>
#include <string.h>

PSP_MODULE_INFO("vfpu_attr_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static void Show(const char *tag)
{
    SceKernelThreadInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    sceKernelReferThreadStatus(sceKernelGetThreadId(), &info);
    printf("VFPU %s attr=0x%08X vfpu=%d\n", tag, (unsigned)info.attr,
           (info.attr & PSP_THREAD_ATTR_VFPU) ? 1 : 0);
}

int main(void)
{
    Show("boot");
    struct pspvfpu_context *ctx = pspvfpu_initcontext();
    Show("initcontext");
    if (ctx != NULL) pspvfpu_use_matrices(ctx, VMAT6 | VMAT7, 0);
    Show("use_matrices");
    if (ctx != NULL) pspvfpu_deletecontext(ctx);
    printf("VFPU DONE\n");
    sceKernelSleepThread();
    return 0;
}
