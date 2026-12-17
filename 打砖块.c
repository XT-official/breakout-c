/*
打砖块 6关卡版（修复版）
平台：Windows
操作：A/D 或 左/右方向键移动，ESC 退出
编译：gcc -std=c11 打砖块_修复版.c -o 打砖块.exe

修复内容：
1) 砖块第0行画不出也打不到，导致永远过不了关 -> 砖块整体下移一行，占用第1~4行
2) 顶墙反弹和砖块碰撞互相抵消，球会穿出上边界卡死 -> 加下限保护并夹紧坐标
3) 球跑到第0行以上时 brick[by][col] 变成 brick[-1][...] 数组越界读写 -> 判定加范围检查
4) 挡板画在第13行、反弹却在第12行，视觉错位 -> 两行都可接球
5) 方向键的 0/224 前缀码没被吃掉，会吞掉一帧按键 -> 正确读取扩展键
6) 源码是 UTF-8，控制台默认 GBK 会乱码 -> 切到 65001； 换成纯文字
7) 用了 exit() 却没包含 stdlib.h -> 补上
*/
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <conio.h>

#define W 30
#define H 15
#define BRICK_ROW 4          /* 砖块共4行，显示在第 1~BRICK_ROW 行 */
#define BRICK_COL 10
#define BRICK_TOP 1          /* 砖块最上面一行所在的屏幕行 */
#define BRICK_BOT (BRICK_TOP + BRICK_ROW - 1)
#define BRICK_X0 2           /* 砖块最左一列所在的屏幕列 */
#define BRICK_X1 (BRICK_X0 + BRICK_COL * 2)   /* 不含，右边界 */
#define PAD_ROW (H - 2)      /* 挡板所在行 */
#define LV_COUNT 6

/* 6关砖块布局，1=砖块存在，0=空 */
int level[LV_COUNT][BRICK_ROW][BRICK_COL] = {
    /* 第1关 满砖 */
    {
        {1,1,1,1,1,1,1,1,1,1},
        {1,1,1,1,1,1,1,1,1,1},
        {0,0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0,0}
    },
    /* 第2关 交错 */
    {
        {1,0,1,0,1,0,1,0,1,0},
        {0,1,0,1,0,1,0,1,0,1},
        {0,0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0,0}
    },
    /* 第3关 三行 */
    {
        {1,1,1,1,1,1,1,1,1,1},
        {1,1,1,1,1,1,1,1,1,1},
        {1,1,1,1,1,1,1,1,1,1},
        {0,0,0,0,0,0,0,0,0,0}
    },
    /* 第4关 中间一条 */
    {
        {0,0,0,0,0,0,0,0,0,0},
        {0,1,1,1,1,1,1,1,1,0},
        {0,0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0,0,0}
    },
    /* 第5关 金字塔 */
    {
        {0,0,0,1,1,1,1,0,0,0},
        {0,0,1,1,1,1,1,1,0,0},
        {0,1,1,1,1,1,1,1,1,0},
        {1,1,1,1,1,1,1,1,1,1}
    },
    /* 第6关 分散 */
    {
        {1,0,0,1,0,0,1,0,0,1},
        {0,1,0,0,1,0,0,1,0,0},
        {0,0,1,0,0,1,0,0,1,0},
        {0,0,0,0,0,0,0,0,0,0}
    }
};

int bx, by;
int vx, vy;
int pad_x;
const int pad_len = 6;
int brick[BRICK_ROW][BRICK_COL];
int score = 0;
int now_lv = 0;

void gotoxy(int x, int y)
{
    COORD pos;
    pos.X = (SHORT)x;
    pos.Y = (SHORT)y;
    SetConsoleCursorPosition(GetStdHandle(STD_OUTPUT_HANDLE), pos);
}

void hide_cursor(void)
{
    CONSOLE_CURSOR_INFO info;
    info.dwSize = 1;
    info.bVisible = FALSE;
    SetConsoleCursorInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info);
}

/* 第 r 行砖块对应的屏幕行 */
int brick_screen_row(int r) { return BRICK_TOP + r; }
/* 屏幕列对应的砖块列，越界返回 -1 */
int brick_col_of(int x)
{
    if(x < BRICK_X0 || x >= BRICK_X1) return -1;
    return (x - BRICK_X0) / 2;
}

/* 加载当前关卡 */
void load_level(int lv)
{
    int r, c;
    for(r = 0; r < BRICK_ROW; r++)
        for(c = 0; c < BRICK_COL; c++)
            brick[r][c] = level[lv][r][c];
    bx = 15;
    by = 12;
    vx = 1;
    vy = -1;
    pad_x = 12;
}

/* 判断本关砖块打完没 */
int all_clear(void)
{
    int r, c;
    for(r = 0; r < BRICK_ROW; r++)
        for(c = 0; c < BRICK_COL; c++)
            if(brick[r][c]) return 0;
    return 1;
}

void draw(void)
{
    int x, y;
    gotoxy(0, 0);
    for(y = 0; y < H; y++)
    {
        for(x = 0; x < W; x++)
        {
            if(y == 0 || y == H - 1 || x == 0 || x == W - 1)
                printf("#");
            else if(y == by && x == bx)
                printf("O");
            else if(y == PAD_ROW && x >= pad_x && x < pad_x + pad_len)
                printf("=");
            else if(y >= BRICK_TOP && y <= BRICK_BOT)
            {
                int col = brick_col_of(x);
                if(col >= 0 && brick[y - BRICK_TOP][col])
                    printf("#");
                else
                    printf(" ");
            }
            else
                printf(" ");
        }
        printf("\n");
    }
    printf("关卡：%d | 分数：%d  A/D或左右键移动 ESC退出", now_lv + 1, score);
}

void update(void)
{
    int hit_brick = 0;
    int col;

    if(_kbhit())
    {
        int k = _getch();
        if(k == 27) exit(0);
        if(k == 0 || k == 224)            /* 方向键前缀，再读一次才是真正的键值 */
        {
            int k2 = _getch();
            if(k2 == 75 && pad_x > 1) pad_x--;                 /* 左 */
            else if(k2 == 77 && pad_x + pad_len < W - 1) pad_x++; /* 右 */
        }
        else if(k == 'a' || k == 'A')
        {
            if(pad_x > 1) pad_x--;
        }
        else if(k == 'd' || k == 'D')
        {
            if(pad_x + pad_len < W - 1) pad_x++;
        }
    }

    /* 左右墙反弹 */
    if(bx <= 1 || bx >= W - 2) vx = -vx;

    /* 砖块碰撞（只在砖块区内判定，杜绝数组越界） */
    if(by >= BRICK_TOP && by <= BRICK_BOT)
    {
        col = brick_col_of(bx);
        if(col >= 0 && brick[by - BRICK_TOP][col])
        {
            brick[by - BRICK_TOP][col] = 0;
            vy = -vy;                     /* 上下撞砖都反弹；顶墙这一帧不再重复反弹 */
            score += 10;
            hit_brick = 1;
        }
    }

    /* 顶墙反弹（这一帧刚打碎砖就不重复反弹） */
    if(!hit_brick && by <= 1) vy = -vy;

    /* 挡板反弹：允许在挡板行或其上一行接住 */
    if(vy > 0 && (by == PAD_ROW || by == PAD_ROW - 1) &&
       bx >= pad_x && bx < pad_x + pad_len)
        vy = -vy;

    /* 掉到底，游戏结束 */
    if(by >= PAD_ROW && !(bx >= pad_x && bx < pad_x + pad_len))
    {
        gotoxy(0, H + 1);
        printf("游戏结束！总分：%d\n", score);
        Sleep(2000);
        exit(0);
    }

    bx += vx;
    by += vy;

    /* 夹紧坐标，任何情况下球都不会跑出盒子 */
    if(bx < 1) bx = 1;
    if(bx > W - 2) bx = W - 2;
    if(by < 1) { by = 1; vy = 1; }
    if(by > PAD_ROW) by = PAD_ROW;

    /* 通关检测 */
    if(all_clear())
    {
        now_lv++;
        if(now_lv >= LV_COUNT)
        {
            gotoxy(0, H + 1);
            printf("全部通关！总分：%d\n", score);
            Sleep(3000);
            exit(0);
        }
        gotoxy(0, H + 1);
        printf("进入第 %d 关！", now_lv + 1);
        load_level(now_lv);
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
    load_level(0);
    while(1)
    {
        draw();
        update();
        Sleep(80);
    }
    return 0;
}
