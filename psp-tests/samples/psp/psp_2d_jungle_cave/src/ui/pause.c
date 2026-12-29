#include "cave.h"
#include "pause.h"

static int prevUp = 0, prevDown = 0, prevLeft = 0, prevRight = 0;

void openPauseMenu(const CaveInput *in)
{
    gameState = GS_PAUSE;
    g_ui.pauseSel = 0;
    g_ui.pauseOptSel = 0;
    g_ui.pauseSub = 0;
    prevUp = (in != NULL)? in->up : 0;
    prevDown = (in != NULL)? in->down : 0;
    prevLeft = (in != NULL)? in->left : 0;
    prevRight = (in != NULL)? in->right : 0;
    caveLogSpool(LOG_INFO, "CAVE pause open");
}

static void pauseResume(void)
{
    gameState = GS_PLAY;
    g_ui.pauseSub = 0;
    g_ui.pauseSel = 0;
    g_ui.pauseOptSel = 0;
    jumpCut = 0;
    caveLogSpool(LOG_INFO, "CAVE pause resume");
}

static void pauseReturnTitle(void)
{
    saveHighScore();
    gameState = GS_TITLE;
    setBackdropFilter(1);
    menuSel = 0;
    creditsIntro = 0.0f;
    creditsScroll = 0.0f;
    if (creditsFontSmooth)
    {
        SetTextureFilter(GetFontDefault().texture, TEXTURE_FILTER_POINT);
        creditsFontSmooth = 0;
    }
    g_ui.titleIdleTicks = 0;
    g_ui.pauseSel = 0;
    g_ui.pauseOptSel = 0;
    g_ui.pauseSub = 0;
    jumpCut = 0;
    caveLogSpool(LOG_INFO, "CAVE pause return title");
}

void updatePauseMenu(float dt, const CaveInput *in)
{
    (void)dt;
    int up = in->up && !prevUp;
    int down = in->down && !prevDown;
    int left = in->left && !prevLeft;
    int right = in->right && !prevRight;
    /* MIDDLE_LEFT (SELECT) also sets nextPressed/backPressed in readInput(): derive the
     * pause edges so SELECT only resumes/backs and never confirms+resumes the same tick */
    int select = in->menuPressed;
    int confirm = in->jumpPressed || (in->nextPressed && !in->menuPressed);
    int back = in->backPressed && !in->menuPressed;
    prevUp = in->up; prevDown = in->down; prevLeft = in->left; prevRight = in->right;

    if (g_ui.pauseSub == 0)
    {
        int n = 3 + (hal_caps()->has_quit? 1 : 0);
        if (select || back)
        {
            pauseResume();
            return;
        }
        if (up) { g_ui.pauseSel = (g_ui.pauseSel + n - 1) % n; audio_play_coin(); }
        if (down) { g_ui.pauseSel = (g_ui.pauseSel + 1) % n; audio_play_coin(); }
        if (confirm)
        {
            if (g_ui.pauseSel == 0)
            {
                pauseResume();
                return;
            }
            if (g_ui.pauseSel == 1)
            {
                g_ui.pauseSub = 1;
                g_ui.pauseOptSel = 0;
                audio_play_coin();
            }
            else if (g_ui.pauseSel == 2)
            {
                pauseReturnTitle();
                return;
            }
            else if ((g_ui.pauseSel == 3) && hal_caps()->has_quit)
            {
                saveHighScore();
                caveLogSpool(LOG_INFO, "CAVE pause quit game");
                hal_request_quit();
                return;
            }
        }
    }
    else
    {
        if (select || back)
        {
            g_ui.pauseSub = 0;
            audio_play_coin();
            return;
        }
        int optN = ui_option_count();
        int backIdx = optN - 1;
        if (up) { g_ui.pauseOptSel = (g_ui.pauseOptSel + optN - 1) % optN; audio_play_coin(); }
        if (down) { g_ui.pauseOptSel = (g_ui.pauseOptSel + 1) % optN; audio_play_coin(); }
        int toggle = ((g_ui.pauseOptSel < backIdx) && (left || right));
        if (confirm)
        {
            if (g_ui.pauseOptSel < backIdx) toggle = 1;
            else
            {
                g_ui.pauseSub = 0;
                audio_play_coin();
                return;
            }
        }
        if (toggle) ui_toggle_option(g_ui.pauseOptSel);
    }
}

void drawPauseMenu(float t)
{
    (void)t;
    const int W = VW*S, H = VH*S;
    DrawRectangle(0, 0, W, H, (Color){ 4, 6, 12, 165 });
    const char *heading = (g_ui.pauseSub == 0)? "PAUSED" : "OPTIONS";
    int hw = MeasureText(heading, 16);
    DrawText(heading, (W - hw)/2 + 1, 71, 16, (Color){ 8, 10, 16, 180 });
    DrawText(heading, (W - hw)/2, 70, 16, (Color){ 255, 232, 168, 255 });

    if (g_ui.pauseSub == 0)
    {
        static const char *items[4] = { "RESUME", "OPTIONS", "RETURN TO TITLE", "QUIT GAME" };
        int n = 3 + (hal_caps()->has_quit? 1 : 0);
        for (int i = 0; i < n; i++)
        {
            int y = 112 + i*20;
            int w = MeasureText(items[i], 10);
            int x = (W - w)/2;
            int sel = (i == g_ui.pauseSel);
            if (sel)
            {
                DrawRectangle(x - 14, y - 3, w + 28, 16, (Color){ 26, 22, 20, 190 });
                DrawRectangleLines(x - 14, y - 3, w + 28, 16, (Color){ 226, 190, 110, 180 });
            }
            DrawText(items[i], x + 1, y + 1, 10, (Color){ 8, 10, 16, 170 });
            DrawText(items[i], x, y, 10, sel? (Color){ 255, 238, 176, 255 } : (Color){ 206, 196, 170, 225 });
        }
    }
    else
    {
        int optN = ui_option_count();
        for (int i = 0; i < optN; i++)
        {
            int y = 112 + i*20;
            char line[32];
            ui_option_label(i, line, (int)sizeof(line));
            int w = MeasureText(line, 10);
            int x = (W - w)/2;
            int sel = (i == g_ui.pauseOptSel);
            if (sel)
            {
                DrawRectangle(x - 14, y - 3, w + 28, 16, (Color){ 26, 22, 20, 190 });
                DrawRectangleLines(x - 14, y - 3, w + 28, 16, (Color){ 226, 190, 110, 180 });
            }
            DrawText(line, x + 1, y + 1, 10, (Color){ 8, 10, 16, 170 });
            DrawText(line, x, y, 10, sel? (Color){ 255, 238, 176, 255 } : (Color){ 206, 196, 170, 225 });
        }
    }
    const char *hint = (g_ui.pauseSub == 0)? CAVE_PAUSE_HINT_ROOT : CAVE_PAUSE_HINT_SUB;
    int hintW = MeasureText(hint, 10);
    DrawText(hint, (W - hintW)/2, 236, 10, (Color){ 200, 192, 170, 220 });
}
