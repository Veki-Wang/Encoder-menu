#include "menu.h"
#include "OLED.h"
#include "Key.h"
#include "Encoder.h"
#include "gimbal_comm.h"

/* ===================== 常量 / 类型 ===================== */

typedef enum
{
    MENU_LEVEL_1 = 0,
    MENU_LEVEL_2,
    MENU_LEVEL_3
} MenuLevel;

typedef enum
{
    MENU_PAGE_GIMBAL = 0,
    MENU_PAGE_VISION = 1
} MenuPage;

/* OLED 每屏可显示的行数 (8x16 字体, 128x64 屏幕 → 最多4行) */
#define OLED_LINES_L2   4U   /* Level 2: 4 行参数 */

/* ===================== 全局变量 (供通讯模块使用) ===================== */

/* Gimbal 参数名称: Px,Ix,Dx, Py,Iy,Dy, K0~K5 (12个) */
const char* gimbalParamNames[GIMBAL_PARAM_COUNT] = {
    "Px:", "Ix:", "Dx:",
    "Py:", "Iy:", "Dy:",
    "K0:", "K1:", "K2:",
    "K3:", "K4:", "K5:"
};

/* Gimbal PID + 前馈系数, 默认全 0, 可通过串口从云台读取 */
float gimbalPid[GIMBAL_PARAM_COUNT] = {0.0f};

/* ===================== 静态变量 ===================== */

static MenuLevel menuLevel  = MENU_LEVEL_1;
static MenuPage menuPage    = MENU_PAGE_GIMBAL;
static uint8_t  menuIndex   = 0;    /* 当前选中项的全局索引 (0 ~ paramCount-1) */
static uint8_t  editIndex   = 0;    /* Level3 正在编辑的参数索引 */
static uint8_t  pidEditPart = 0;    /* 0 = 整数位编辑, 1 = 小数位编辑 */
static uint8_t  scrollOffset = 0;   /* 当前屏顶行的全局索引 */

/* Vision 参数 */
static int16_t visionRgb[3] = {0, 0, 0};

/* 编码器 */
static int16_t lastEncoder  = 0;
static int16_t encoderDelta = 0;

/* ===================== 内部辅助函数 ===================== */

/* 获取当前页面参数总数 */
static uint8_t Menu_GetItemCount(void)
{
    if (menuPage == MENU_PAGE_GIMBAL)
        return GIMBAL_PARAM_COUNT;   /* 9 */
    else
        return 3;                    /* Vision R/G/B */
}

/* 当前 Level 的可见行数 */
static uint8_t Menu_GetVisibleLines(void)
{
    if (menuLevel == MENU_LEVEL_2)
        return OLED_LINES_L2;        /* 4 */
    else
        return OLED_LINES_L2;        /* 3 (Level3 底部留给 I/F) */
}

/* 300ms 闪烁判断 */
static uint8_t Menu_BlinkOn(void)
{
    return ((HAL_GetTick() / 300U) % 2U) == 0U;
}

/* 更新 scrollOffset, 确保 menuIndex (或 editIndex) 落在可见窗口内 */
static void Menu_UpdateScroll(uint8_t targetIndex)
{
    uint8_t visibleLines = Menu_GetVisibleLines();
    uint8_t itemCount    = Menu_GetItemCount();

    if (targetIndex < scrollOffset)
    {
        scrollOffset = targetIndex;
    }
    else if (targetIndex >= scrollOffset + visibleLines)
    {
        scrollOffset = targetIndex - visibleLines + 1;
    }

    /* 防止越界: scrollOffset 最大为 itemCount - visibleLines */
    if (scrollOffset + visibleLines > itemCount)
    {
        if (itemCount >= visibleLines)
            scrollOffset = itemCount - visibleLines;
        else
            scrollOffset = 0;
    }
}

/* 编码器步进处理 (方向 + 总量 + 回绕) */
static void Menu_ApplyEncoderStep(int8_t direction)
{
    uint8_t maxIndex = Menu_GetItemCount() - 1;

    if (direction > 0)
    {
        menuIndex++;
    }
    else /* direction < 0 */
    {
        if (menuIndex == 0)
        {
            menuIndex = maxIndex;
        }
        else
        {
            menuIndex--;
        }
    }

    if (menuIndex > maxIndex)
    {
        menuIndex = 0;
    }

    Menu_UpdateScroll(menuIndex);
}

/* 在指定 Y 坐标显示一个参数的值 (Gimbal 用) */
static void Menu_ShowGimbalValue(uint8_t y, uint8_t idx)
{
    /* 参数名已经在调用处显示, 这里只显示数值 */
    OLED_ShowFloatNum(24, y, gimbalPid[idx], 2, 3, OLED_8X16);
}

/* ===================== 前向声明 ===================== */
static void Menu_ShowLevel1(void);
static void Menu_ShowLevel2(void);
static void Menu_ShowLevel3(void);

/* ===================== 公开接口 ===================== */

void Menu_Init(void)
{
    menuLevel    = MENU_LEVEL_1;
    menuPage     = MENU_PAGE_GIMBAL;
    menuIndex    = 0;
    editIndex    = 0;
    pidEditPart  = 0;
    scrollOffset = 0;
    lastEncoder  = enc_diff;
    encoderDelta = 0;
}

void Menu_Task(void)
{
    unsigned char key = Key_GetCode();
    int16_t currentEncoder = enc_diff;
    encoderDelta += (int16_t)(currentEncoder - lastEncoder);
    lastEncoder = currentEncoder;

    /* ========== LEVEL 1: 页面选择 ========== */
    if (menuLevel == MENU_LEVEL_1)
    {
        if (encoderDelta != 0)
        {
            if (encoderDelta > 0)
            {
                menuPage = MENU_PAGE_VISION;
            }
            else
            {
                menuPage = MENU_PAGE_GIMBAL;
            }
            encoderDelta = 0;
        }

        if (key == 1)   /* KEY1: 进入 Level 2 */
        {
            menuLevel    = MENU_LEVEL_2;
            menuIndex    = 0;
            scrollOffset = 0;
        }
        Menu_ShowLevel1();
    }
    /* ========== LEVEL 2: 参数选择 ========== */
    else if (menuLevel == MENU_LEVEL_2)
    {
        if (key == 2)   /* KEY2: 返回 Level 1 */
        {
            menuLevel    = MENU_LEVEL_1;
            menuIndex    = 0;
            scrollOffset = 0;
        }
        else if (key == 1)   /* KEY1: 进入 Level 3 编辑 */
        {
            menuLevel = MENU_LEVEL_3;
            editIndex = menuIndex;
            pidEditPart = 0;
            encoderDelta = 0;
            /* 确保 editIndex 在 Level3 的 3 行窗口内可见 */
            Menu_UpdateScroll(editIndex);
        }
        else
        {
            if (encoderDelta != 0)
            {
                Menu_ApplyEncoderStep((encoderDelta > 0) ? 1 : -1);
                encoderDelta = 0;
            }
        }
        Menu_ShowLevel2();
    }
    /* ========== LEVEL 3: 参数编辑 ========== */
    else
    {
        if (menuPage == MENU_PAGE_GIMBAL)
        {
            /* --- Gimbal 编辑 --- */
            if (key == 2)       /* KEY2: I → L → R → I 循环 */
            {
                pidEditPart++;
                if (pidEditPart >= 3) pidEditPart = 0;
            }
            else if (key == 1)  /* KEY1: 返回 Level 2, 并发送数据到云台 */
            {
                menuLevel = MENU_LEVEL_2;
                encoderDelta = 0;
                GimbalComm_Send();   /* 将修改后的 PID/前馈 发送给云台 */
            }
            else if (encoderDelta != 0)
            {
                if (pidEditPart == 0)
                {
                    gimbalPid[editIndex] += (float)encoderDelta;          /* I: 整数 */
                }
                else if (pidEditPart == 1)
                {
                    gimbalPid[editIndex] += (float)encoderDelta * 0.01f;  /* L: 前两位小数 */
                }
                else
                {
                    gimbalPid[editIndex] += (float)encoderDelta * 0.001f; /* R: 第三位小数 */
                }
                encoderDelta = 0;
            }
        }
        else
        {
            /* --- Vision 编辑 (保持不变) --- */
            if (key == 1)
            {
                menuLevel = MENU_LEVEL_2;
                encoderDelta = 0;
            }
            else if (encoderDelta != 0)
            {
                visionRgb[editIndex] += encoderDelta;
                encoderDelta = 0;
            }
        }
        Menu_ShowLevel3();
    }
}

/* ===================== Level 1 显示 ===================== */

static void Menu_ShowLevel1(void)
{
    OLED_Clear();
    OLED_ShowString(0, 0,  "1.Gimbal", OLED_8X16);
    OLED_ShowString(0, 16, "2.Vision", OLED_8X16);

    if (menuPage == MENU_PAGE_GIMBAL)
    {
        OLED_ShowString(112, 0,  ">", OLED_8X16);
    }
    else
    {
        OLED_ShowString(112, 16, ">", OLED_8X16);
    }

    OLED_Update();
}

/* ===================== Level 2 显示 (滚动) ===================== */

static void Menu_ShowLevel2(void)
{
    OLED_Clear();

    if (menuPage == MENU_PAGE_GIMBAL)
    {
        /* Gimbal: 滚动显示 9 个参数, 每屏最多 4 行 */
        uint8_t visibleLines = OLED_LINES_L2;
        for (uint8_t i = 0; i < visibleLines; i++)
        {
            uint8_t idx = scrollOffset + i;
            if (idx >= GIMBAL_PARAM_COUNT) break;

            uint8_t y = i * 16;
            OLED_ShowString(0, y, (char*)gimbalParamNames[idx], OLED_8X16);
            Menu_ShowGimbalValue(y, idx);
        }

        /* 光标: 指向当前选中行 */
        if (menuIndex >= scrollOffset && menuIndex < scrollOffset + visibleLines)
        {
            uint8_t cursorY = (menuIndex - scrollOffset) * 16;
            OLED_ShowString(104, cursorY, "<", OLED_8X16);
        }
    }
    else
    {
        /* Vision: 保持不变 (3 行, 无需滚动) */
        OLED_ShowString(0, 0,  "R:", OLED_8X16);
        OLED_ShowString(0, 16, "G:", OLED_8X16);
        OLED_ShowString(0, 32, "B:", OLED_8X16);
        OLED_ShowSignedNum(16, 0,  visionRgb[0], 4, OLED_8X16);
        OLED_ShowSignedNum(16, 16, visionRgb[1], 4, OLED_8X16);
        OLED_ShowSignedNum(16, 32, visionRgb[2], 4, OLED_8X16);

        OLED_ShowString(104, menuIndex * 16, "<", OLED_8X16);
    }

    OLED_Update();
}

/* ===================== Level 3 显示 (滚动 + 闪烁光标) ===================== */

static void Menu_ShowLevel3(void)
{
    OLED_Clear();

    if (menuPage == MENU_PAGE_GIMBAL)
    {
        /* Gimbal: 滚动显示, 3 行参数 + 1 行 I/F 指示 */
        uint8_t visibleLines = OLED_LINES_L2;
        for (uint8_t i = 0; i < visibleLines; i++)
        {
            uint8_t idx = scrollOffset + i;
            if (idx >= GIMBAL_PARAM_COUNT) break;

            uint8_t y = i * 16;
            OLED_ShowString(0, y, (char*)gimbalParamNames[idx], OLED_8X16);
            Menu_ShowGimbalValue(y, idx);

            /* 仅在编辑行显示闪烁光标 < */
            if (idx == editIndex && Menu_BlinkOn())
            {
                OLED_ShowString(104, y, "<", OLED_8X16);
            }
        }

        /* 底部: I/L/R 编辑模式指示 */
        {
            const char *modeStr = (pidEditPart == 0) ? "I" :
                                  (pidEditPart == 1) ? "L" : "R";
            OLED_ShowString(104, 48, (char*)modeStr, OLED_8X16);
        }
    }
    else
    {
        /* Vision: 保持不变 */
        OLED_ShowString(0, 0,  "R:", OLED_8X16);
        OLED_ShowString(0, 16, "G:", OLED_8X16);
        OLED_ShowString(0, 32, "B:", OLED_8X16);
        OLED_ShowSignedNum(16, 0,  visionRgb[0], 4, OLED_8X16);
        OLED_ShowSignedNum(16, 16, visionRgb[1], 4, OLED_8X16);
        OLED_ShowSignedNum(16, 32, visionRgb[2], 4, OLED_8X16);

        /* 光标闪烁 */
        if (Menu_BlinkOn())
        {
            OLED_ShowString(104, editIndex * 16, "<", OLED_8X16);
        }
    }

    OLED_Update();
}
