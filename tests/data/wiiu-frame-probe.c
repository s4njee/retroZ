#include <coreinit/debug.h>
#include <whb/gfx.h>
#include <whb/proc.h>

int main(void) {
    WHBProcInit();
    if (!WHBGfxInit()) {
        OSReport("retroZ Wii U smoke: GX2 initialization failed\n");
        WHBProcShutdown();
        return 1;
    }
    OSReport("retroZ Wii U smoke: GX2 initialized\n");

    unsigned frames = 0;
    while (WHBProcIsRunning()) {
        float red = frames / 40 % 2 ? 0.85f : 0.10f;
        float green = frames / 40 % 2 ? 0.20f : 0.70f;
        WHBGfxBeginRender();
        WHBGfxBeginRenderTV();
        WHBGfxClearColor(red, green, 0.23f, 1.0f);
        WHBGfxFinishRenderTV();
        WHBGfxBeginRenderDRC();
        WHBGfxClearColor(0.12f, 0.18f, 0.76f, 1.0f);
        WHBGfxFinishRenderDRC();
        WHBGfxFinishRender();
        if (++frames == 30)
            OSReport("retroZ Wii U smoke: 30 GX2 frames\n");
    }

    WHBGfxShutdown();
    WHBProcShutdown();
    return 0;
}
