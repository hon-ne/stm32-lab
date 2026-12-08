#include "stm32f1xx_hal.h"
#include "OLED_Font.h"

/* I2C1 is configured by CubeMX on PB8/PB9 (remapped), handle is defined in main.c */
extern I2C_HandleTypeDef hi2c1;

#define OLED_ADDR       0x78
#define OLED_CTRL_CMD   0x00
#define OLED_CTRL_DATA  0x40

/* ------------------------------------------------------------------ */
/* low level: send one control byte + payload                          */
/* ------------------------------------------------------------------ */
static void OLED_WriteCommand(uint8_t Command)
{
    uint8_t buf[2];
    buf[0] = OLED_CTRL_CMD;
    buf[1] = Command;
    HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDR, buf, 2, 100);
}

void OLED_WriteData(uint8_t Data)
{
    uint8_t buf[2];
    buf[0] = OLED_CTRL_DATA;
    buf[1] = Data;
    HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDR, buf, 2, 100);
}

/* write up to 128 data bytes in one I2C frame (much faster) */
static void OLED_WriteDataBuffer(const uint8_t *pData, uint16_t Len)
{
    uint8_t buf[129];
    uint16_t i;

    if (Len > 128) Len = 128;
    buf[0] = OLED_CTRL_DATA;
    for (i = 0; i < Len; i++) buf[i + 1] = pData[i];
    HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDR, buf, Len + 1, 100);
}

/* Y = page (0..7), X = column (0..127) */
static void OLED_SetCursor(uint8_t Y, uint8_t X)
{
    uint8_t cmd[4];
    cmd[0] = OLED_CTRL_CMD;
    cmd[1] = 0xB0 | (Y & 0x07);
    cmd[2] = 0x00 | (X & 0x0F);
    cmd[3] = 0x10 | ((X >> 4) & 0x0F);
    HAL_I2C_Master_Transmit(&hi2c1, OLED_ADDR, cmd, 4, 100);
}

/* ------------------------------------------------------------------ */
/* display                                                             */
/* ------------------------------------------------------------------ */
void OLED_Clear(void)
{
    uint8_t zero[128];
    uint8_t i, Page;

    for (i = 0; i < 128; i++) zero[i] = 0x00;

    for (Page = 0; Page < 8; Page++)
    {
        OLED_SetCursor(Page, 0);
        OLED_WriteDataBuffer(zero, 128);
    }
}

void OLED_ShowChar(uint8_t Line, uint8_t Column, char Char)
{
    uint8_t Index = (uint8_t)(Char - ' ');

    OLED_SetCursor((Line - 1) * 2, (Column - 1) * 8);
    OLED_WriteDataBuffer(&OLED_F8x16[Index][0], 8);

    OLED_SetCursor((Line - 1) * 2 + 1, (Column - 1) * 8);
    OLED_WriteDataBuffer(&OLED_F8x16[Index][8], 8);
}

void OLED_ShowString(uint8_t Line, uint8_t Column, char *String)
{
    uint8_t i;
    for (i = 0; String[i] != '\0'; i++)
    {
        OLED_ShowChar(Line, Column + i, String[i]);
    }
}

static uint32_t OLED_Pow(uint32_t X, uint32_t Y)
{
    uint32_t Result = 1;
    while (Y--) Result *= X;
    return Result;
}

void OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i;
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, Column + i, Number / OLED_Pow(10, Length - i - 1) % 10 + '0');
    }
}

void OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length)
{
    uint8_t i;
    uint32_t Number1;

    if (Number >= 0)
    {
        OLED_ShowChar(Line, Column, '+');
        Number1 = (uint32_t)Number;
    }
    else
    {
        OLED_ShowChar(Line, Column, '-');
        Number1 = (uint32_t)(-Number);
    }
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, Column + i + 1, Number1 / OLED_Pow(10, Length - i - 1) % 10 + '0');
    }
}

void OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i, SingleNumber;
    for (i = 0; i < Length; i++)
    {
        SingleNumber = Number / OLED_Pow(16, Length - i - 1) % 16;
        if (SingleNumber < 10)
            OLED_ShowChar(Line, Column + i, (char)(SingleNumber + '0'));
        else
            OLED_ShowChar(Line, Column + i, (char)(SingleNumber - 10 + 'A'));
    }
}

void OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
    uint8_t i;
    for (i = 0; i < Length; i++)
    {
        OLED_ShowChar(Line, Column + i, (char)(Number / OLED_Pow(2, Length - i - 1) % 2 + '0'));
    }
}

/* ------------------------------------------------------------------ */
/* init                                                                */
/* ------------------------------------------------------------------ */
void OLED_Init(void)
{
    HAL_Delay(100);                 /* power-on delay */

    OLED_WriteCommand(0xAE);        /* display off */
    OLED_WriteCommand(0xD5); OLED_WriteCommand(0x80);
    OLED_WriteCommand(0xA8); OLED_WriteCommand(0x3F);
    OLED_WriteCommand(0xD3); OLED_WriteCommand(0x00);
    OLED_WriteCommand(0x40);
    OLED_WriteCommand(0xA1);
    OLED_WriteCommand(0xC8);
    OLED_WriteCommand(0xDA); OLED_WriteCommand(0x12);
    OLED_WriteCommand(0x81); OLED_WriteCommand(0xCF);
    OLED_WriteCommand(0xD9); OLED_WriteCommand(0xF1);
    OLED_WriteCommand(0xDB); OLED_WriteCommand(0x30);
    OLED_WriteCommand(0xA4);
    OLED_WriteCommand(0xA6);
    OLED_WriteCommand(0x8D); OLED_WriteCommand(0x14);   /* charge pump ON */
    OLED_WriteCommand(0xAF);        /* display on */

    OLED_Clear();
}
