/*
 * Breakout 打砖块 —— C 语言控制台版（Windows）
 *
 * 操作：A / D 或 ← / → 方向键移动挡板，ESC 退出
 * 编译：gcc -std=c11 breakout.c -o breakout.exe
 *
 * 规则：
 *   1. 小球撞砖块得分，砖块消失
 *   2. 挡板把球弹回去；球落在挡板哪一侧，就朝哪一侧反弹
 *   3. 球掉出挡板下方扣一条命，共 3 条命
 *   4. 清空当前关卡全部砖块，自动进入下一关
 *   5. 打完第 6 关全部通关
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <windows.h>
#include <conio.h>

#define W 30
#define H 15
#define BRICK_ROW 4                    /* 砖块行数 */
#define BRICK_COL 10                   /* 砖块列数 */
#define BRICK_TOP 1                    /* 砖块最上面一行所在的屏幕行 */
#define BRICK_BOT (BRICK_TOP + BRICK_ROW - 1)
#define BRICK_X0 2                     /* 砖块最左一列所在的屏幕列 */
#define BRICK_X1 (BRICK_X0 + BRICK_COL * 2)   /* 不含，右边界 */
#define PAD_ROW (H - 2)                /* 挡板所在行 */
#define PAD_LEN 6                      /* 挡板长度 */
#define LV_COUNT 6
#define START_LIVES 3

/* 6 关砖块布局，1=砖块存在，0=空 */
static int level[LV_COUNT][BRICK_ROW][BRICK_COL] = {
    /* 第 1 关 满砖 */
    {
        {1,1,1,1,1,1,1,1,1,1},
        {1,1,1,1,1,1,1,1,1,1},
        {0,0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0,0}
    },
    /* 第 2 关 交错 */
    {
        {1,0,1,0,1,0,1,0,1,0},
        {0,1,0,1,0,1,0,1,0,1},
        {0,0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0,0}
    },
    /* 第 3 关 三行 */
    {
        {1,1,1,1,1,1,1,1,1,1},
        {1,1,1,1,1,1,1,1,1,1},
        {1,1,1,1,1,1,1,1,1,1},
        {0,0,0,0,0,0,0,0,0,0}
    },
    /* 第 4 关 中间一条 */
    {
        {0,0,0,0,0,0,0,0,0,0},
        {0,1,1,1,1,1,1,1,1,0},
        {0,0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0,0}
    },
    /* 第 5 关 金字塔 */
    {
        {0,0,0,1,1,1,1,0,0,0},
        {0,0,1,1,1,1,1,1,0,0},
        {0,1,1,1,1,1,1,1,1,0},
        {1,1,1,1,1,1,1,1,1,1}
    },
    /* 第 6 关 分散 */
    {
        {1,0,0,1,0,0,1,0,0,1},
        {0,1,0,0,1,0,0,1,0,0},
        {0,0,1,0,0,1,0,0,1,0},
        {0,0,0,0,0,0,0,0,0,0}
    }
};

static int bx, by;                     /* 小球坐标 */
static int vx, vy;                     /* 小球方向 */
static int pad_x;                      /* 挡板左端坐标 */
static int brick[BRICK_ROW][BRICK_COL];
static int score = 0;
static int now_lv = 0;
static int lives = START_LIVES;
static HANDLE hConsole;

/* 每行砖块的配色（控制台颜色号）：红 / 黄 / 绿 / 青 */
static const int brick_color[BRICK_ROW] = { 12, 14, 10, 11 };

static void set_color(int c)
{
    SetConsoleTextAttribute(hConsole, (WORD)c);
}

static void reset_color(void)
{
    SetConsoleTextAttribute(hConsole, (WORD)7);
}

static void gotoxy(int x, int y)
{
    COORD pos;
    pos.X = (SHORT)x;
    pos.Y = (SHORT)y;
    SetConsoleCursorPosition(GetStdHandle(STD_OUTPUT_HANDLE), pos);
}

static void hide_cursor(void)
{
    CONSOLE_CURSOR_INFO info;
    info.dwSize = 1;
    info.bVisible = FALSE;
    SetConsoleCursorInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info);
}

/* 屏幕列对应的砖块列，越界返回 -1 */
static int brick_col_of(int x)
{
    if (x < BRICK_X0 || x >= BRICK_X1) return -1;
    return (x - BRICK_X0) / 2;
}

/* 把小球放回挡板上方，准备发射 */
static void reset_ball(void)
{
    bx = 15;
    by = PAD_ROW - 1;
    vx = 1;
    vy = -1;
    pad_x = 12;
}

/* 加载当前关卡，保留分数 */
static void load_level(int lv)
{
    int r, c;
    for (r = 0; r < BRICK_ROW; r++)
        for (c = 0; c < BRICK_COL; c++)
            brick[r][c] = level[lv][r][c];
    reset_ball();
}

static int all_clear(void)
{
    int r, c;
    for (r = 0; r < BRICK_ROW; r++)
        for (c = 0; c < BRICK_COL; c++)
            if (brick[r][c]) return 0;
    return 1;
}

/* 在画面下方消息行写一句话，先整行清空避免残留旧字 */
static void show_message(const char *fmt, ...)
{
    char buf[64];
    va_list ap;
    int i;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    gotoxy(0, H + 1);
    for (i = 0; i < W; i++) printf(" ");
    gotoxy(0, H + 1);
    set_color(14);
    printf("%s", buf);
    reset_color();
}

static void draw(void)
{
    int x, y;
    gotoxy(0, 0);
    for (y = 0; y < H; y++)
    {
        for (x = 0; x < W; x++)
        {
            if (y == 0 || y == H - 1 || x == 0 || x == W - 1)
            {
                set_color(8);                 /* 边框：深灰 */
                printf("#");
            }
            else if (y == by && x == bx)
            {
                set_color(14);                /* 小球：亮黄圆球 */
                printf("●");
            }
            else if (y == PAD_ROW && x >= pad_x && x < pad_x + PAD_LEN)
            {
                set_color(11);                /* 挡板：青色横条 */
                printf("═");
            }
            else if (y >= BRICK_TOP && y <= BRICK_BOT)
            {
                int col = brick_col_of(x);
                if (col >= 0 && brick[y - BRICK_TOP][col])
                {
                    set_color(brick_color[y - BRICK_TOP]);
                    printf("█");              /* 砖块：实心方块，按行配色 */
                }
                else
                {
                    set_color(7);
                    printf(" ");
                }
            }
            else
            {
                set_color(7);
                printf(" ");
            }
        }
        printf("\n");
    }
    gotoxy(0, H);
    set_color(10);
    printf("关卡:%d  分数:%d  生命:%d  A/D或←→移动 ESC退出",
           now_lv + 1, score, lives);
    reset_color();
}

static void handle_keys(void)
{
    while (_kbhit())
    {
        int k = _getch();
        if (k == 27) exit(0);
        if (k == 0 || k == 224)            /* 方向键前缀，再读一次才是真正键值 */
        {
            int k2 = _getch();
            if (k2 == 75 && pad_x > 1) pad_x--;              /* 左 */
            else if (k2 == 77 && pad_x + PAD_LEN < W - 1) pad_x++; /* 右 */
        }
        else if (k == 'a' || k == 'A')
        {
            if (pad_x > 1) pad_x--;
        }
        else if (k == 'd' || k == 'D')
        {
            if (pad_x + PAD_LEN < W - 1) pad_x++;
        }
    }
}

static void update(void)
{
    int hit_brick = 0;
    int col;

    handle_keys();

    /* 左右墙反弹 */
    if (bx <= 1 || bx >= W - 2) vx = -vx;

    /* 砖块碰撞（只在砖块区内判定，避免数组越界） */
    if (by >= BRICK_TOP && by <= BRICK_BOT)
    {
        col = brick_col_of(bx);
        if (col >= 0 && brick[by - BRICK_TOP][col])
        {
            brick[by - BRICK_TOP][col] = 0;
            vy = -vy;
            score += 10;
            hit_brick = 1;
        }
    }

    /* 顶墙反弹（本帧刚打碎砖就不重复反弹） */
    if (!hit_brick && by <= 1) vy = -vy;

    /* 挡板反弹：按击中位置决定左右方向 */
    if (vy > 0 && (by == PAD_ROW || by == PAD_ROW - 1) &&
        bx >= pad_x && bx < pad_x + PAD_LEN)
    {
        int hit = bx - pad_x;
        vy = -1;
        if (hit <= 1) vx = -1;                 /* 左边缘 → 向左弹 */
        else if (hit >= PAD_LEN - 2) vx = 1;   /* 右边缘 → 向右弹 */
        else vx = (vx < 0) ? -1 : 1;           /* 中间 → 保持原方向 */
    }

    /* 球掉出挡板：扣一条命 */
    if (by >= PAD_ROW && !(bx >= pad_x && bx < pad_x + PAD_LEN))
    {
        lives--;
        if (lives <= 0)
        {
            show_message("游戏结束！总分：%d", score);
            Sleep(2000);
            exit(0);
        }
        show_message("球没接住！剩余生命：%d", lives);
        Sleep(800);
        reset_ball();
    }

    bx += vx;
    by += vy;

    /* 夹紧坐标，保证球不会跑出盒子 */
    if (bx < 1) bx = 1;
    if (bx > W - 2) bx = W - 2;
    if (by < 1) { by = 1; vy = 1; }
    if (by > PAD_ROW) by = PAD_ROW;

    /* 通关检测 */
    if (all_clear())
    {
        now_lv++;
        if (now_lv >= LV_COUNT)
        {
            show_message("全部通关！总分：%d", score);
            Sleep(3000);
            exit(0);
        }
        show_message("进入第 %d 关！", now_lv + 1);
        load_level(now_lv);
        Sleep(800);
    }
}

static void show_start(void)
{
    int i;
    gotoxy(0, 0);
    for (i = 0; i < H; i++)
    {
        int x;
        for (x = 0; x < W; x++) printf(" ");
        printf("\n");
    }

    gotoxy(6, 4);
    set_color(11);
    printf("══════════════════════════════");
    gotoxy(7, 6);
    set_color(13);
    printf("BREAKOUT 打砖块");
    gotoxy(6, 8);
    set_color(11);
    printf("══════════════════════════════");

    gotoxy(5, 10);
    set_color(7);
    printf("A/D 或 左右方向键 移动挡板");
    gotoxy(7, 12);
    set_color(14);
    printf("按任意键开始（ESC 退出）");
    reset_color();

    while (1)
    {
        if (_kbhit())
        {
            int k = _getch();
            if (k == 27) exit(0);
            break;
        }
        Sleep(30);
    }
}

int main(void)
{
    /* 控制台编码自适应：命令行 gcc 默认 UTF-8，小熊猫 IDE 默认按系统 GBK；
       探测“中”字编译后的实际字节，自动切换输出代码页，避免乱码。 */
    {
        const char *enc_probe = "中";
        if ((unsigned char)enc_probe[0] == 0xE4 &&
            (unsigned char)enc_probe[1] == 0xB8 &&
            (unsigned char)enc_probe[2] == 0xAD)
            SetConsoleOutputCP(65001);
        else
            SetConsoleOutputCP(936);
    }

    hide_cursor();
    hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    show_start();
    load_level(0);

    while (1)
    {
        draw();
        update();
        Sleep(80);
    }
    return 0;
}
