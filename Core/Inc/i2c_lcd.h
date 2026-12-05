/*
 * i2c_lcd.h
 *
 *  Created on: 23-Nov-2026
 *      Author: VANDIT GUPTA
 */

#ifndef INC_I2C_LCD_H_
#define INC_I2C_LCD_H_

#include "stm32f4xx_hal.h"

// Default I2C address for PCF8574 backpack (0x27 << 1 = 0x4E).
// If your LCD does not respond, change 0x27 to 0x3F.
#define LCD_I2C_ADDR  (0x27 << 1)

void LCD_Init(I2C_HandleTypeDef *hi2c);
void LCD_Clear(void);
void LCD_SetCursor(uint8_t row, uint8_t col);
void LCD_Print(char *str);

#endif /* INC_I2C_LCD_H_ */
