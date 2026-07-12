#include "menu.h"
#include "OLED.h"
#include "Key.h"
#include "Encoder.h"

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

static MenuLevel menuLevel = MENU_LEVEL_1;
static MenuPage menuPage = MENU_PAGE_GIMBAL;
static uint8_t menuIndex = 0;
static uint8_t editIndex = 0;
static uint8_t pidEditPart = 0;

static float gimbalPid[3] = {0.0f, 0.0f, 0.0f};
static int16_t visionRgb[3] = {0, 0, 0};

static int16_t lastEncoder = 0;
static int16_t encoderDelta = 0;

static uint8_t Menu_BlinkOn(void)
{
    return ((HAL_GetTick() / 300U) % 2U) == 0U; //300ms闪一次，300ms灭一次
}

static void Menu_ApplyEncoderStep(int8_t direction)
{
    if (direction > 0)
    {
        menuIndex++;
    }
    else if (direction < 0)
    {
        if (menuIndex == 0)
        {
            menuIndex = 2;
        }
        else
        {
            menuIndex--;
        }
    }

    if (menuIndex > 2)
    {
        menuIndex = 0;
    }
}

static void Menu_ShowLevel1(void);
static void Menu_ShowLevel2(void);
static void Menu_ShowLevel3(void);

void Menu_Init(void)
{
    menuLevel = MENU_LEVEL_1;
    menuPage = MENU_PAGE_GIMBAL;
    menuIndex = 0;
    editIndex = 0;
    pidEditPart = 0;
    lastEncoder = enc_diff;
    encoderDelta = 0;
}

void Menu_Task(void)
{
    unsigned char key = Key_GetCode();
    int16_t currentEncoder = enc_diff;
    encoderDelta += (int16_t)(currentEncoder - lastEncoder);
    lastEncoder = currentEncoder;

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

        if (key == 1)
        {
            menuLevel = MENU_LEVEL_2;
            menuIndex = 0;
        }
        Menu_ShowLevel1();
    }
    else if (menuLevel == MENU_LEVEL_2)
    {
        if (key == 2)
        {
            menuLevel = MENU_LEVEL_1;
            menuIndex = 0;
        }
        else if (key == 1)
        {
            menuLevel = MENU_LEVEL_3;
            editIndex = menuIndex;
            pidEditPart = 0;
            encoderDelta = 0;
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
    else
    {
        if (menuPage == MENU_PAGE_GIMBAL)
        {
            if (key == 2)
            {
                pidEditPart ^= 1; // 切换整数部分和小数部分
            }
            else if (key == 1)
            {
                menuLevel = MENU_LEVEL_2;
                encoderDelta = 0;
            }
            else if (encoderDelta != 0)
            {
                if (pidEditPart == 0)
                {
                    gimbalPid[editIndex] += (float)encoderDelta;
                }
                else
                {
                    gimbalPid[editIndex] += (float)encoderDelta * 0.001f;
                }
                encoderDelta = 0;
            }
        }
        else
        {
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

static void Menu_ShowLevel1(void)
{
    OLED_Clear();
    OLED_ShowString(0, 0, "1.Gimbal", OLED_8X16);
    OLED_ShowString(0, 16, "2.Vision", OLED_8X16);

    if (menuPage == MENU_PAGE_GIMBAL)
    {
        OLED_ShowString(112, 0, ">", OLED_8X16);
    }
    else
    {
        OLED_ShowString(112, 16, ">", OLED_8X16);
    }

    OLED_Update();
}

static void Menu_ShowLevel2(void)
{
    OLED_Clear();

    if (menuPage == MENU_PAGE_GIMBAL)
    {
        OLED_ShowString(0, 0, "P:", OLED_8X16);
        OLED_ShowString(0, 16, "I:", OLED_8X16);
        OLED_ShowString(0, 32, "D:", OLED_8X16);
        OLED_ShowFloatNum(16, 0, gimbalPid[0], 2, 3, OLED_8X16);
        OLED_ShowFloatNum(16, 16, gimbalPid[1], 2, 3, OLED_8X16);
        OLED_ShowFloatNum(16, 32, gimbalPid[2], 2, 3, OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 0, "R:", OLED_8X16);
        OLED_ShowString(0, 16, "G:", OLED_8X16);
        OLED_ShowString(0, 32, "B:", OLED_8X16);
        OLED_ShowSignedNum(16, 0, visionRgb[0], 4, OLED_8X16);
        OLED_ShowSignedNum(16, 16, visionRgb[1], 4, OLED_8X16);
        OLED_ShowSignedNum(16, 32, visionRgb[2], 4, OLED_8X16);
    }

    OLED_ShowString(104, menuIndex * 16, "<", OLED_8X16);
    OLED_Update();
}

static void Menu_ShowValue(uint8_t line, float value)
{
    OLED_ShowFloatNum(16, (line-1) * 16, value, 2, 3, OLED_8X16);
}

static void Menu_ShowCursor(uint8_t line, uint8_t selected)
{
    if (selected && Menu_BlinkOn())
    {
        OLED_ShowString(104, (line-1) * 16, "<", OLED_8X16);
    }
}

static void Menu_ShowLevel3(void)
{
    OLED_Clear();

    if (menuPage == MENU_PAGE_GIMBAL)
    {
        OLED_ShowString(0, 0, "P:", OLED_8X16);
        OLED_ShowString(0, 16, "I:", OLED_8X16);
        OLED_ShowString(0, 32, "D:", OLED_8X16);
    }
    else
    {
        OLED_ShowString(0, 0, "R:", OLED_8X16);
        OLED_ShowString(0, 16, "G:", OLED_8X16);
        OLED_ShowString(0, 32, "B:", OLED_8X16);
    }

    if (menuPage == MENU_PAGE_GIMBAL)
    {
        Menu_ShowValue(1, gimbalPid[0]);
        Menu_ShowValue(2, gimbalPid[1]);
        Menu_ShowValue(3, gimbalPid[2]);
    }
    else
    {
        OLED_ShowSignedNum(16, 0, visionRgb[0], 4, OLED_8X16);
        OLED_ShowSignedNum(16, 16, visionRgb[1], 4, OLED_8X16);
        OLED_ShowSignedNum(16, 32, visionRgb[2], 4, OLED_8X16);
    }

    Menu_ShowCursor(1, editIndex == 0);
    Menu_ShowCursor(2, editIndex == 1);
    Menu_ShowCursor(3, editIndex == 2);

    if (menuPage == MENU_PAGE_GIMBAL)
    {
        OLED_ShowString(104, 48, pidEditPart == 0 ? "I" : "F", OLED_8X16);
    }

    OLED_Update();
}