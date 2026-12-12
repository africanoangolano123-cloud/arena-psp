// ARENA PSP - Fase 1: movimento, tiro, bots-alvo e paredes
// Controlos: analogico = mover | X = atirar | Start = sair do jogo (use o botao HOME)

#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <stdlib.h>
#include <math.h>

PSP_MODULE_INFO("ArenaPSP", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define BUF_WIDTH  512
#define SCR_WIDTH  480
#define SCR_HEIGHT 272

#define RGB(r,g,b) (0xFF000000 | ((b) << 16) | ((g) << 8) | (r))

static unsigned int __attribute__((aligned(16))) list[262144];

typedef struct { unsigned int color; short x, y, z; } Vertex;
typedef struct { float x, y, w, h; } Rect;
typedef struct { float x, y, dx, dy; int alive; } Bullet;
typedef struct { float x, y; int alive; int respawn; } Bot;

#define MAX_BULLETS 16
#define NUM_BOTS    4
#define NUM_WALLS   7

static Rect walls[NUM_WALLS] = {
    {0, 0, 480, 8},       // topo
    {0, 264, 480, 8},     // fundo
    {0, 0, 8, 272},       // esquerda
    {472, 0, 8, 272},     // direita
    {120, 80, 60, 20},
    {300, 150, 20, 70},
    {200, 190, 80, 16}
};

static Bullet bullets[MAX_BULLETS];
static Bot bots[NUM_BOTS];

// ---------- Callbacks de saida (botao HOME) ----------
static int exit_callback(int arg1, int arg2, void *common) {
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp) {
    int cbid = sceKernelCreateCallback("exit_cb", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void) {
    int thid = sceKernelCreateThread("cb_thread", callback_thread, 0x11, 0xFA0, 0, NULL);
    if (thid >= 0) sceKernelStartThread(thid, 0, NULL);
}

// ---------- Graficos ----------
static void init_gu(void) {
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, (void *)0x88000, BUF_WIDTH);
    sceGuDepthBuffer((void *)0x110000, BUF_WIDTH);
    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

static void draw_rect(float x, float y, float w, float h, unsigned int color) {
    Vertex *v = (Vertex *)sceGuGetMemory(2 * sizeof(Vertex));
    v[0].color = color; v[0].x = (short)x;       v[0].y = (short)y;       v[0].z = 0;
    v[1].color = color; v[1].x = (short)(x + w); v[1].y = (short)(y + h); v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
}

// ---------- Logica ----------
static int hits_wall(float x, float y, float size) {
    for (int i = 0; i < NUM_WALLS; i++) {
        Rect *w = &walls[i];
        if (x < w->x + w->w && x + size > w->x && y < w->y + w->h && y + size > w->y)
            return 1;
    }
    return 0;
}

static void respawn_bot(Bot *b) {
    do {
        b->x = 20 + rand() % 430;
        b->y = 20 + rand() % 230;
    } while (hits_wall(b->x, b->y, 12));
    b->alive = 1;
    b->respawn = 0;
}

int main(void) {
    setup_callbacks();
    init_gu();

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    const float SIZE = 12.0f;
    float px = 60, py = 130;
    float dirx = 1, diry = 0;
    int cooldown = 0;
    int score = 0;

    for (int i = 0; i < NUM_BOTS; i++) respawn_bot(&bots[i]);

    while (1) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(&pad, 1);

        // --- movimento (analogico, com zona morta) ---
        float ax = (pad.Lx - 128) / 128.0f;
        float ay = (pad.Ly - 128) / 128.0f;
        if (fabsf(ax) < 0.2f) ax = 0;
        if (fabsf(ay) < 0.2f) ay = 0;

        if (ax != 0 || ay != 0) {
            float len = sqrtf(ax * ax + ay * ay);
            dirx = ax / len;
            diry = ay / len;
        }

        float speed = 2.0f;
        float nx = px + ax * speed;
        float ny = py + ay * speed;
        if (!hits_wall(nx, py, SIZE)) px = nx;
        if (!hits_wall(px, ny, SIZE)) py = ny;

        // --- tiro ---
        if (cooldown > 0) cooldown--;
        if ((pad.Buttons & PSP_CTRL_CROSS) && cooldown == 0) {
            for (int i = 0; i < MAX_BULLETS; i++) {
                if (!bullets[i].alive) {
                    bullets[i].x = px + SIZE / 2;
                    bullets[i].y = py + SIZE / 2;
                    bullets[i].dx = dirx * 6;
                    bullets[i].dy = diry * 6;
                    bullets[i].alive = 1;
                    cooldown = 10;
                    break;
                }
            }
        }

        // --- balas ---
        for (int i = 0; i < MAX_BULLETS; i++) {
            Bullet *b = &bullets[i];
            if (!b->alive) continue;
            b->x += b->dx;
            b->y += b->dy;
            if (hits_wall(b->x - 1, b->y - 1, 3)) { b->alive = 0; continue; }
            for (int j = 0; j < NUM_BOTS; j++) {
                Bot *bt = &bots[j];
                if (bt->alive && b->x > bt->x && b->x < bt->x + SIZE &&
                    b->y > bt->y && b->y < bt->y + SIZE) {
                    bt->alive = 0;
                    bt->respawn = 120; // ~2 segundos
                    b->alive = 0;
                    score++;
                    break;
                }
            }
        }

        // --- respawn dos bots ---
        for (int j = 0; j < NUM_BOTS; j++) {
            if (!bots[j].alive && --bots[j].respawn <= 0) respawn_bot(&bots[j]);
        }

        // --- desenho ---
        sceGuStart(GU_DIRECT, list);
        sceGuClearColor(RGB(30, 60, 40));
        sceGuClear(GU_COLOR_BUFFER_BIT);

        for (int i = 0; i < NUM_WALLS; i++)
            draw_rect(walls[i].x, walls[i].y, walls[i].w, walls[i].h, RGB(110, 110, 120));

        for (int j = 0; j < NUM_BOTS; j++)
            if (bots[j].alive) draw_rect(bots[j].x, bots[j].y, SIZE, SIZE, RGB(220, 50, 50));

        for (int i = 0; i < MAX_BULLETS; i++)
            if (bullets[i].alive) draw_rect(bullets[i].x - 1, bullets[i].y - 1, 3, 3, RGB(255, 230, 80));

        draw_rect(px, py, SIZE, SIZE, RGB(60, 160, 255));
        // marcador da direcao da mira
        draw_rect(px + SIZE / 2 + dirx * 10 - 2, py + SIZE / 2 + diry * 10 - 2, 4, 4, RGB(255, 255, 255));

        // pontuacao: uma barrinha por abate (texto vem na Fase 6)
        for (int s = 0; s < score && s < 40; s++)
            draw_rect(14 + s * 6, 14, 4, 8, RGB(255, 200, 0));

        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }

    return 0;
}
