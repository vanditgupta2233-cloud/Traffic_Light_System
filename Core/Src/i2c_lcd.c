/*
 * i2c_lcd.c
 *
 *  Created on: 23-Nov-2026
 *      Author: VANDIT GUPTA
 */


#include "i2c_lcd.h"

static I2C_HandleTypeDef *lcd_i2c;

static void LCD_SendCmd(uint8_t cmd) {
    uint8_t data_u = (cmd & 0xF0);
    uint8_t data_l = ((cmd << 4) & 0xF0);
    uint8_t data_t[4];

    data_t[0] = data_u | 0x0C; // en=1, rs=0, backlight=1
    data_t[1] = data_u | 0x08; // en=0, rs=0, backlight=1
    data_t[2] = data_l | 0x0C; // en=1, rs=0, backlight=1
    data_t[3] = data_l | 0x08; // en=0, rs=0, backlight=1

    HAL_I2C_Master_Transmit(lcd_i2c, LCD_I2C_ADDR, data_t, 4, 100);
}

static void LCD_SendData(uint8_t data) {
    uint8_t data_u = (data & 0xF0);
    uint8_t data_l = ((data << 4) & 0xF0);
    uint8_t data_t[4];

    data_t[0] = data_u | 0x0D; // en=1, rs=1, backlight=1
    data_t[1] = data_u | 0x09; // en=0, rs=1, backlight=1
    data_t[2] = data_l | 0x0D; // en=1, rs=1, backlight=1
    data_t[3] = data_l | 0x09; // en=0, rs=1, backlight=1

    HAL_I2C_Master_Transmit(lcd_i2c, LCD_I2C_ADDR, data_t, 4, 100);
}

void LCD_Init(I2C_HandleTypeDef *hi2c) {
    lcd_i2c = hi2c;
    HAL_Delay(50);
    LCD_SendCmd(0x30); HAL_Delay(5);
    LCD_SendCmd(0x30); HAL_Delay(1);
    LCD_SendCmd(0x30); HAL_Delay(10);
    LCD_SendCmd(0x20); HAL_Delay(10); // 4-bit mode

    LCD_SendCmd(0x28); HAL_Delay(1);  // 2 lines, 5x8 font
    LCD_SendCmd(0x08); HAL_Delay(1);  // Display off
    LCD_SendCmd(0x01); HAL_Delay(2);  // Clear display
    LCD_SendCmd(0x06); HAL_Delay(1);  // Entry mode
    LCD_SendCmd(0x0C); HAL_Delay(1);  // Display on, cursor off
}

void LCD_Clear(void) {
    LCD_SendCmd(0x01);
    HAL_Delay(2);
}

void LCD_SetCursor(uint8_t row, uint8_t col) {
    uint8_t addr = (row == 0) ? (0x80 + col) : (0xC0 + col);
    LCD_SendCmd(addr);
}

void LCD_Print(char *str) {
    while (*str) {
        LCD_SendData((uint8_t)(*str++));
    }
}

