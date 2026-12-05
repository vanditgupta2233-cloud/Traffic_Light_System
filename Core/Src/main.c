/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include "i2c_lcd.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum {
    STATE_NS_GREEN,      // North-South Green, East-West Red
    STATE_NS_YELLOW,     // North-South Yellow, East-West Red
    STATE_EW_GREEN,      // East-West Green, North-South Red
    STATE_EW_YELLOW,     // East-West Yellow, North-South Red
    STATE_PED_CROSS,     // All Cars Red, Pedestrian Crossing Active
    STATE_EMERGENCY,     // All Cars Red, Emergency Override
    STATE_NIGHT_MODE     // Low-Power STOP Mode + RTC 10s Blink
} TrafficState_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

I2C_HandleTypeDef hi2c1;

RTC_HandleTypeDef hrtc;

TIM_HandleTypeDef htim4;
TIM_HandleTypeDef htim6;

UART_HandleTypeDef huart2;

/* USER CODE BEGIN PV */
volatile TrafficState_t currentState = STATE_NS_GREEN;
volatile uint8_t stateTimer = 10;       // Countdown in seconds
volatile uint8_t tick1sFlag = 0;        // Set every 1s by TIM6 ISR
volatile uint8_t pedRequestFlag = 0;    // Set by PC13 EXTI ISR
volatile uint8_t emergencyFlag = 0;     // Toggled by PB10 EXTI ISR
volatile uint8_t rtcWakeupFlag = 0;     // Set by RTC WakeUp ISR

uint8_t uartRxByte = 0;                 // 1-byte buffer for UART IT
volatile uint8_t uartCmdFlag = 0;       // Set when a UART command arrives
volatile char uartCmdChar = 0;

uint8_t greenDuration = 10;             // Dynamic duration from ADC (5–20s)
const uint8_t yellowDuration = 3;
const uint8_t pedDuration = 7;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_I2C1_Init(void);
static void MX_RTC_Init(void);
static void MX_TIM4_Init(void);
static void MX_TIM6_Init(void);
static void MX_USART2_UART_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
// Sends "[HH:MM:SS] <msg>\r\n" over USART2 using live RTC time
void UART_Log(const char *msg) {
    RTC_TimeTypeDef sTime;
    RTC_DateTypeDef sDate;
    char buf[96];

    // STM32 HAL requires reading both Time and Date to unlock shadow registers
    HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN);

    int len = snprintf(buf, sizeof(buf), "[%02d:%02d:%02d] %s\r\n",
                       sTime.Hours, sTime.Minutes, sTime.Seconds, msg);
    HAL_UART_Transmit(&huart2, (uint8_t *)buf, len, 100);
}

// Helper to set all 6 traffic LEDs cleanly in one call
void Set_Traffic_LEDs(uint8_t nsR, uint8_t nsY, uint8_t nsG,
                      uint8_t ewR, uint8_t ewY, uint8_t ewG) {
    HAL_GPIO_WritePin(LED_NS_R_GPIO_Port, LED_NS_R_Pin, nsR ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LED_NS_Y_GPIO_Port, LED_NS_Y_Pin, nsY ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LED_NS_G_GPIO_Port, LED_NS_G_Pin, nsG ? GPIO_PIN_SET : GPIO_PIN_RESET);

    HAL_GPIO_WritePin(LED_EW_R_GPIO_Port, LED_EW_R_Pin, ewR ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LED_EW_Y_GPIO_Port, LED_EW_Y_Pin, ewY ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LED_EW_G_GPIO_Port, LED_EW_G_Pin, ewG ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

// Reads Potentiometer (ADC1 on PA0) and maps 0..4095 -> 5..20 seconds
uint8_t Read_Dynamic_Green_Time(void) {
    HAL_ADC_Start(&hadc1);
    if (HAL_ADC_PollForConversion(&hadc1, 20) == HAL_OK) {
        uint32_t adcVal = HAL_ADC_GetValue(&hadc1);
        HAL_ADC_Stop(&hadc1);
        return (uint8_t)(5 + (adcVal * 15) / 4095);
    }
    HAL_ADC_Stop(&hadc1);
    return 10; // Fallback default
}

// Updates both lines of the 16x2 I2C LCD
void Update_LCD(const char *line1, uint8_t secondsLeft) {
    char buf[17];
    LCD_SetCursor(0, 0);
    snprintf(buf, sizeof(buf), "%-16s", line1);
    LCD_Print(buf);

    LCD_SetCursor(1, 0);
    if (secondsLeft > 0) {
        snprintf(buf, sizeof(buf), "Time Left: %2ds  ", secondsLeft);
    } else {
        snprintf(buf, sizeof(buf), "Status: ACTIVE  ");
    }
    LCD_Print(buf);
}
// Handles all outputs when transitioning into a new state
    void Enter_State(TrafficState_t nextState) {
        currentState = nextState;

        // Default: turn off Pedestrian PWM (TIM4 CH1) and Emergency LED (PB7)
        __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_1, 0);
        HAL_GPIO_WritePin(EMERG_LED_GPIO_Port, EMERG_LED_Pin, GPIO_PIN_RESET);

        switch (currentState) {
            case STATE_NS_GREEN:
                greenDuration = Read_Dynamic_Green_Time();
                stateTimer = greenDuration;
                Set_Traffic_LEDs(0, 0, 1, 1, 0, 0); // NS Green, EW Red
                Update_LCD("NS:GO    EW:STOP", stateTimer);
                UART_Log("STATE -> NS_GREEN (Dynamic ADC timing)");
                break;

            case STATE_NS_YELLOW:
                stateTimer = yellowDuration;
                Set_Traffic_LEDs(0, 1, 0, 1, 0, 0); // NS Yellow, EW Red
                Update_LCD("NS:WAIT  EW:STOP", stateTimer);
                UART_Log("STATE -> NS_YELLOW");
                break;

            case STATE_EW_GREEN:
                greenDuration = Read_Dynamic_Green_Time();
                stateTimer = greenDuration;
                Set_Traffic_LEDs(1, 0, 0, 0, 0, 1); // NS Red, EW Green
                Update_LCD("NS:STOP  EW:GO  ", stateTimer);
                UART_Log("STATE -> EW_GREEN (Dynamic ADC timing)");
                break;

            case STATE_EW_YELLOW:
                stateTimer = yellowDuration;
                Set_Traffic_LEDs(1, 0, 0, 0, 1, 0); // NS Red, EW Yellow
                Update_LCD("NS:STOP  EW:WAIT", stateTimer);
                UART_Log("STATE -> EW_YELLOW");
                break;

            case STATE_PED_CROSS:
                stateTimer = pedDuration;
                pedRequestFlag = 0;
                Set_Traffic_LEDs(1, 0, 0, 1, 0, 0); // All Cars Red
                __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_1, 5000); // 50% PWM brightness/tone
                Update_LCD("PEDESTRIAN CROSS", stateTimer);
                UART_Log("STATE -> PEDESTRIAN CROSSING");
                break;

            case STATE_EMERGENCY:
                stateTimer = 0;
                Set_Traffic_LEDs(1, 0, 0, 1, 0, 0); // All Cars Red
                Update_LCD("!! EMERGENCY !! ", 0);
                UART_Log("ALERT -> EMERGENCY OVERRIDE ACTIVE");
                break;

            case STATE_NIGHT_MODE:
                stateTimer = 0;
                Set_Traffic_LEDs(0, 0, 0, 0, 0, 0); // All Off before sleep
                Update_LCD("NIGHT MODE SLEEP", 0);
                UART_Log("MODE -> ENTERING NIGHT MODE (STOP)");
                break;
        }
    }

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_ADC1_Init();
  MX_I2C1_Init();
  MX_RTC_Init();
  MX_TIM4_Init();
  MX_TIM6_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
  LCD_Init(&hi2c1);

  // Brief 1.5-second welcome screen on boot
  LCD_SetCursor(0, 0);
  LCD_Print("Smart Traffic");
  LCD_SetCursor(1, 0);
  LCD_Print("System Ready!");
  HAL_Delay(1500);

  // Start peripherals and enter initial traffic state
  HAL_TIM_Base_Start_IT(&htim6);                   // Start 1-second state tick
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_1);        // Start Pedestrian PWM
  HAL_UART_Receive_IT(&huart2, &uartRxByte, 1);    // Enable UART RX interrupt

  UART_Log("=== Smart Traffic Controller Booted ===");
  Enter_State(STATE_NS_GREEN);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1) {
      /* 1. Handle UART Remote Commands */
      if (uartCmdFlag) {
          uartCmdFlag = 0;
          if (uartCmdChar == 'E' || uartCmdChar == 'e') {
              emergencyFlag = !emergencyFlag;
              UART_Log("UART CMD -> Toggled Emergency");
          } else if (uartCmdChar == 'P' || uartCmdChar == 'p') {
              pedRequestFlag = 1;
              UART_Log("UART CMD -> Pedestrian Requested");
          } else if (uartCmdChar == 'R' || uartCmdChar == 'r') {
              emergencyFlag = 0;
              Enter_State(STATE_NS_GREEN);
              UART_Log("UART CMD -> System Reset");
          }
      }

      /* 2. Check Emergency Override (Highest Priority) */
            if (emergencyFlag) {
                static uint32_t lastEmergFlashTick = 0;

                if (currentState != STATE_EMERGENCY) {
                    Enter_State(STATE_EMERGENCY);
                    HAL_GPIO_WritePin(EMERG_LED_GPIO_Port, EMERG_LED_Pin, GPIO_PIN_SET);
                    lastEmergFlashTick = HAL_GetTick();
                }

                // Rapid-flash PB7 (EMERG_LED) every 100 ms (5 Hz) while active
                if ((HAL_GetTick() - lastEmergFlashTick) >= 100) {
                    lastEmergFlashTick = HAL_GetTick();
                    HAL_GPIO_TogglePin(EMERG_LED_GPIO_Port, EMERG_LED_Pin);
                }
                continue; // Hold all-red until emergency is cleared
            } else if (currentState == STATE_EMERGENCY) {
                HAL_GPIO_WritePin(EMERG_LED_GPIO_Port, EMERG_LED_Pin, GPIO_PIN_RESET);
                Enter_State(STATE_NS_GREEN); // Resume normal operation
            }

      /* 3. Check Night Mode Switch (PC0) */
      // Assumes active-LOW switch (GND when ON). Change to GPIO_PIN_SET if active-HIGH.
      if (HAL_GPIO_ReadPin(NIGHT_SW_GPIO_Port, NIGHT_SW_Pin) == GPIO_PIN_RESET) {
          if (currentState != STATE_NIGHT_MODE) {
              Enter_State(STATE_NIGHT_MODE);
          }

          // Brief yellow caution blink on wake-up
          Set_Traffic_LEDs(0, 1, 0, 0, 1, 0);
          HAL_Delay(300);
          Set_Traffic_LEDs(0, 0, 0, 0, 0, 0);

          // Enter Low-Power STOP Mode (wakes every 10s via RTC or on button EXTI)
          rtcWakeupFlag = 0;
          HAL_TIM_Base_Stop_IT(&htim6);
          HAL_SuspendTick(); // Prevent 1ms SysTick from waking MCU immediately

          HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);

          // --- MCU WAKES UP HERE ---
          SystemClock_Config(); // Restore 84 MHz PLL clock (STOP reverts to HSI)
          HAL_ResumeTick();
          HAL_TIM_Base_Start_IT(&htim6);

          if (rtcWakeupFlag) {
              UART_Log("NIGHT MODE -> RTC 10s Wake-Up Blink");
          }
          continue;
      } else if (currentState == STATE_NIGHT_MODE) {
          UART_Log("MODE -> EXITING NIGHT MODE");
          Enter_State(STATE_NS_GREEN);
      }

      /* 4. Normal 1-Second State Machine Tick */
      if (tick1sFlag) {
          tick1sFlag = 0;

          if (stateTimer > 0) {
              stateTimer--;
          }

          // Refresh countdown on LCD
          switch (currentState) {
              case STATE_NS_GREEN:  Update_LCD("NS:GO    EW:STOP", stateTimer); break;
              case STATE_NS_YELLOW: Update_LCD("NS:WAIT  EW:STOP", stateTimer); break;
              case STATE_EW_GREEN:  Update_LCD("NS:STOP  EW:GO  ", stateTimer); break;
              case STATE_EW_YELLOW: Update_LCD("NS:STOP  EW:WAIT", stateTimer); break;
              case STATE_PED_CROSS: Update_LCD("PEDESTRIAN CROSS", stateTimer); break;
              default: break;
          }

          // Transition when countdown hits 0
          if (stateTimer == 0) {
              switch (currentState) {
                  case STATE_NS_GREEN:
                      Enter_State(STATE_NS_YELLOW);
                      break;
                  case STATE_NS_YELLOW:
                      Enter_State(pedRequestFlag ? STATE_PED_CROSS : STATE_EW_GREEN);
                      break;
                  case STATE_EW_GREEN:
                      Enter_State(STATE_EW_YELLOW);
                      break;
                  case STATE_EW_YELLOW:
                      Enter_State(pedRequestFlag ? STATE_PED_CROSS : STATE_NS_GREEN);
                      break;
                  case STATE_PED_CROSS:
                      Enter_State(STATE_NS_GREEN);
                      break;
                  default:
                      Enter_State(STATE_NS_GREEN);
                      break;
              }
          }
      }
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSI|RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_BYPASS;
  RCC_OscInitStruct.LSEState = RCC_LSE_OFF;
  RCC_OscInitStruct.LSIState = RCC_LSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 168;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Configure the global features of the ADC (Clock, Resolution, Data Alignment and number of conversion)
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B;
  hadc1.Init.ScanConvMode = DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 1;
  hadc1.Init.DMAContinuousRequests = DISABLE;
  hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure for the selected ADC regular channel its corresponding rank in the sequencer and its sample time.
  */
  sConfig.Channel = ADC_CHANNEL_0;
  sConfig.Rank = 1;
  sConfig.SamplingTime = ADC_SAMPLETIME_3CYCLES;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief RTC Initialization Function
  * @param None
  * @retval None
  */
static void MX_RTC_Init(void)
{

  /* USER CODE BEGIN RTC_Init 0 */

  /* USER CODE END RTC_Init 0 */

  RTC_TimeTypeDef sTime = {0};
  RTC_DateTypeDef sDate = {0};

  /* USER CODE BEGIN RTC_Init 1 */

  /* USER CODE END RTC_Init 1 */

  /** Initialize RTC Only
  */
  hrtc.Instance = RTC;
  hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
  hrtc.Init.AsynchPrediv = 127;
  hrtc.Init.SynchPrediv = 255;
  hrtc.Init.OutPut = RTC_OUTPUT_DISABLE;
  hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
  hrtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
  if (HAL_RTC_Init(&hrtc) != HAL_OK)
  {
    Error_Handler();
  }

  /* USER CODE BEGIN Check_RTC_BKUP */

  /* USER CODE END Check_RTC_BKUP */

  /** Initialize RTC and set the Time and Date
  */
  sTime.Hours = 0x0;
  sTime.Minutes = 0x18;
  sTime.Seconds = 0x0;
  sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
  sTime.StoreOperation = RTC_STOREOPERATION_RESET;
  if (HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BCD) != HAL_OK)
  {
    Error_Handler();
  }
  sDate.WeekDay = RTC_WEEKDAY_MONDAY;
  sDate.Month = RTC_MONTH_NOVEMBER;
  sDate.Date = 0x23;
  sDate.Year = 0x26;

  if (HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BCD) != HAL_OK)
  {
    Error_Handler();
  }

  /** Enable the WakeUp
  */
  if (HAL_RTCEx_SetWakeUpTimer_IT(&hrtc, 9, RTC_WAKEUPCLOCK_CK_SPRE_16BITS) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN RTC_Init 2 */

  /* USER CODE END RTC_Init 2 */

}

/**
  * @brief TIM4 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM4_Init(void)
{

  /* USER CODE BEGIN TIM4_Init 0 */

  /* USER CODE END TIM4_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM4_Init 1 */

  /* USER CODE END TIM4_Init 1 */
  htim4.Instance = TIM4;
  htim4.Init.Prescaler = 8399;
  htim4.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim4.Init.Period = 9999;
  htim4.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim4.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim4) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim4, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim4) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim4, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 5000;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim4, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM4_Init 2 */

  /* USER CODE END TIM4_Init 2 */
  HAL_TIM_MspPostInit(&htim4);

}

/**
  * @brief TIM6 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM6_Init(void)
{

  /* USER CODE BEGIN TIM6_Init 0 */

  /* USER CODE END TIM6_Init 0 */

  TIM_MasterConfigTypeDef sMasterConfig = {0};

  /* USER CODE BEGIN TIM6_Init 1 */

  /* USER CODE END TIM6_Init 1 */
  htim6.Instance = TIM6;
  htim6.Init.Prescaler = 8399;
  htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim6.Init.Period = 9999;
  htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim6) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim6, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM6_Init 2 */

  /* USER CODE END TIM6_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, LED_NS_G_Pin|LED_NS_Y_Pin|LED_NS_R_Pin|LED_EW_G_Pin
                          |LED_EW_Y_Pin|LED_EW_R_Pin|EMERG_LED_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : PED_BTN_Pin */
  GPIO_InitStruct.Pin = PED_BTN_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(PED_BTN_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : NIGHT_SW_Pin */
  GPIO_InitStruct.Pin = NIGHT_SW_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(NIGHT_SW_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : LED_NS_G_Pin LED_NS_Y_Pin LED_NS_R_Pin LED_EW_G_Pin
                           LED_EW_Y_Pin LED_EW_R_Pin EMERG_LED_Pin */
  GPIO_InitStruct.Pin = LED_NS_G_Pin|LED_NS_Y_Pin|LED_NS_R_Pin|LED_EW_G_Pin
                          |LED_EW_Y_Pin|LED_EW_R_Pin|EMERG_LED_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : EMERG_BTN_Pin */
  GPIO_InitStruct.Pin = EMERG_BTN_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(EMERG_BTN_GPIO_Port, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
// 1. TIM6 1-Second State Machine Tick
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance == TIM6) {
        tick1sFlag = 1;
    }
}

// 2. External Interrupts: Pedestrian (PC13) & Emergency (PB10)
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    static uint32_t lastTick = 0;
    if (HAL_GetTick() - lastTick < 200) return; // 200ms software debounce
    lastTick = HAL_GetTick();

    if (GPIO_Pin == PED_BTN_Pin) {
        pedRequestFlag = 1;
    } else if (GPIO_Pin == EMERG_BTN_Pin) {
        emergencyFlag = !emergencyFlag; // Toggle Emergency Override
    }
}

// 3. UART Remote Command Receiver (Single-character commands)
//    'E' = Toggle Emergency | 'P' = Request Pedestrian | 'R' = Reset to NS_GREEN
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == USART2) {
        uartCmdChar = (char)uartRxByte;
        uartCmdFlag = 1;
        HAL_UART_Receive_IT(&huart2, &uartRxByte, 1); // Re-arm interrupt
    }
}

// 4. RTC 10-Second Wake-Up Callback (for Night Mode)
void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *hrtc) {
    rtcWakeupFlag = 1;
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
