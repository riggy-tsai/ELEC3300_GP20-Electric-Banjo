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
#include "lcd.h"
#include <math.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/

/* USER CODE BEGIN PTD */
#define AUDIO_BUFFER_SIZE   512      // 256 stereo frames (Left + Right)
#define SAMPLE_RATE         48000U   // 48 kHz
#define AMPLITUDE           8000     // Max 32767 for 16-bit signed
#define LUT_SIZE            256U     // Must be a power of 2

/* Timing Configuration (in stereo audio frames) */
#define NOTE_DURATION_FRAMES  23040U // 480 ms at 48 kHz
#define GAP_DURATION_FRAMES   960U   // 20 ms silence gap at 48 kHz
#define TOTAL_STEP_FRAMES     (NOTE_DURATION_FRAMES + GAP_DURATION_FRAMES) // 24000 frames (500 ms)

/* Pre-calculated 16.16 Fixed-Point Phase Increments for 48 kHz:
 * Formula: (Freq_Hz * LUT_SIZE * 65536) / 48000 */
const uint32_t scale_phase_inc[] = {
    91626U,  // C4 (261.63 Hz)
    102843U, // D4 (293.66 Hz)
    115440U, // E4 (329.63 Hz)
    122304U, // F4 (349.23 Hz)
    137282U, // G4 (392.00 Hz)
    154093U  // A4 (440.00 Hz)
};
#define NUM_NOTES (sizeof(scale_phase_inc) / sizeof(scale_phase_inc[0]))

/* State Variables */
int16_t  sine_lut[LUT_SIZE];
int16_t  audio_buffer[AUDIO_BUFFER_SIZE];
uint8_t  current_note_idx = 0;
uint32_t frame_counter    = 0;
uint32_t phase_acc        = 0; // 16.16 fixed-point phase accumulator
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

I2S_HandleTypeDef hi2s2;
DMA_HandleTypeDef hdma_spi2_tx;

TIM_HandleTypeDef htim1;

SRAM_HandleTypeDef hsram1;

/* USER CODE BEGIN PV */
static void Tone(uint32_t Frequency, uint32_t Duration);
static void noTone();
int map(int value,int curr_min,int curr_max, int new_min,int new_max) {
	return (int) (value-curr_min) *  (new_max - new_min) /  (curr_max - curr_min )  + new_min;
}
// Call ONCE in main() before starting I2S DMA
void Init_Sine_LUT(void) {
    for (uint16_t i = 0; i < LUT_SIZE; i++) {
        sine_lut[i] = (int16_t)(AMPLITUDE * sinf((2.0f * 3.14159265f * (float)i) / (float)LUT_SIZE));
    }
}

// Runs inside DMA ISR using pure integer operations (takes < 30 microseconds!)
void Fill_Audio_Buffer(int16_t *buf, uint16_t num_elements) {
    uint32_t phase_inc = scale_phase_inc[current_note_idx];

    for (uint16_t i = 0; i < num_elements; i += 2) {
        int16_t sample = 0;

        if (frame_counter < NOTE_DURATION_FRAMES) {
            // Top 8 bits of 16.16 fixed-point phase_acc give LUT index (0..255)
            uint8_t lut_idx = (uint8_t)((phase_acc >> 16) & (LUT_SIZE - 1));
            sample = sine_lut[lut_idx];
            phase_acc += phase_inc;
        } else {
            sample = 0;
            phase_acc = 0;
        }

        buf[i]     = sample; // Left Channel
        buf[i + 1] = sample; // Right Channel

        frame_counter++;
        if (frame_counter >= TOTAL_STEP_FRAMES) {
            frame_counter = 0;
            current_note_idx++;
            if (current_note_idx >= NUM_NOTES) {
                current_note_idx = 0;
            }
            phase_inc = scale_phase_inc[current_note_idx];
        }
    }
}
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_FSMC_Init(void);
static void MX_TIM1_Init(void);
static void MX_ADC1_Init(void);
static void MX_I2S2_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void Tone(uint32_t Frequency, uint32_t Duration)
{
	int timer = 0;
//	if (HAL_GetTick() - timer )

    TIM1->ARR = (1000000UL / Frequency) - 1; // Set The PWM Frequency
    TIM1->CCR1 = (TIM1->ARR)>>1; // Set Duty Cycle 50%
//    HAL_Delay(Duration);
}

void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s) {
    if (hi2s->Instance == SPI2) {
        // Refill the first half while DMA is busy transmitting the second half
        Fill_Audio_Buffer(&audio_buffer[0], AUDIO_BUFFER_SIZE / 2);
    }
}

// 2. Fired when DMA finishes sending the SECOND half of audio_buffer
void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s) {
    if (hi2s->Instance == SPI2) {
        // Refill the second half while DMA wraps around to the first half
        Fill_Audio_Buffer(&audio_buffer[AUDIO_BUFFER_SIZE / 2], AUDIO_BUFFER_SIZE / 2);
    }
}

static void noTone()
{
    TIM1->CCR1 = 0; // Set Duty Cycle 0%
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
  MX_DMA_Init();
  MX_FSMC_Init();
  MX_TIM1_Init();
  MX_ADC1_Init();
  MX_I2S2_Init();
  /* USER CODE BEGIN 2 */
  LCD_INIT();
  char buf1[64];
  char buf2[32];// Create a buffer to hold the text
  char buf3[32];
  char buf4[32];
  int timer1 = 0;
  int prev_state1 = 0;
  int timer2 = 0;
  int prev_state2 = 0;
  int timer3 = 0;
  int prev_state3 = 0;
  uint32_t OctaveFour[13] = {100,150, 262, 294, 330, 349, 392, 440, 493, 600,700,800,900}; // Ocatve_4 Frequencies (C4->B4)
  uint8_t NoteIndex = 0; // 170-900
  char buf5[32];
  HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
  HAL_ADCEx_Calibration_Start(&hadc1);
  // 1. Build the sine wave lookup table once
    Init_Sine_LUT();

    // 2. Pre-fill the entire buffer before starting DMA
    Fill_Audio_Buffer(audio_buffer, AUDIO_BUFFER_SIZE);

    // 3. Start non-blocking circular DMA transmission
    HAL_I2S_Transmit_DMA(&hi2s2, (uint16_t *)audio_buffer, AUDIO_BUFFER_SIZE);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
	  HAL_ADC_Start(&hadc1);
	  HAL_ADC_PollForConversion(&hadc1,100);
	  uint16_t adc_value = HAL_ADC_GetValue(&hadc1);
	  adc_value = map(adc_value,10,4096,0,50);
	  sprintf(buf5,"ADC1 Value: %04d", adc_value);     // Format the string (use %f if value is a float)
	  LCD_DrawString(10,90,buf5);

	  uint8_t top = HAL_GPIO_ReadPin(GPIOA,GPIO_PIN_4); // A4
	  uint8_t middle = HAL_GPIO_ReadPin(GPIOA,GPIO_PIN_5); // A5
	  uint8_t bottom = HAL_GPIO_ReadPin(GPIOA,GPIO_PIN_6); // A6

	  uint8_t c_four = !HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_8); // 262
	  uint8_t d_four = !HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_12); // 294
	  uint8_t e_four = !HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_9); // 330
	  uint8_t f_four = !HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_14); // 349
	  uint8_t g_four = !HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_10); // 392
	  uint8_t a_four = !HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_7); // 440
	  uint8_t b_four = !HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_11); // 493
	  uint8_t master_button = !HAL_GPIO_ReadPin(GPIOD,GPIO_PIN_2); // master

	  if (master_button && !prev_state1 && HAL_GetTick() - timer1 > 50) {
		  timer1 = HAL_GetTick() ;
		  prev_state1 = 1;
		  if (c_four) {
			  Tone(OctaveFour[2]+adc_value, 10);
			  LCD_DrawString(10,90,"C_4 Pressed");
		  }
		  else if (d_four) {
			  Tone(OctaveFour[3]+adc_value, 10);
			  LCD_DrawString(10,90,"D4 Pressed");

		  } else if (e_four) {
			  Tone(OctaveFour[4]+adc_value, 10);
			  LCD_DrawString(10,90,"E4 Pressed");
		  } else if (f_four) {
			  Tone(OctaveFour[5]+adc_value, 10);
			  LCD_DrawString(10,90,"F4 Pressed");
		  } else if (g_four) {
			  Tone(OctaveFour[6]+adc_value, 10);
			  LCD_DrawString(10,90,"F4 Pressed");
		  }else if (a_four) {
			  Tone(OctaveFour[7]+adc_value, 10);
			  LCD_DrawString(10,90,"A4 Pressed");
		  } else if (b_four) {
			  Tone(OctaveFour[8]+adc_value, 10);
			  LCD_DrawString(10,90,"B4 Pressed");
		  }
		  LCD_DrawString(10,80,"Master Pressed");

	  }
	  else {
		  prev_state1 = 0;
		  noTone();
	  }


//	  Tone(OctaveFour[NoteIndex++], 1000);
//	  if(NoteIndex == 13){
//		  NoteIndex = 0;
//	  }
//	  if (top && !prev_state1 && HAL_GetTick() - timer1 > 50) {
//		  timer1 = HAL_GetTick() ;
//		  prev_state1 = 1;
//		  sprintf(buf1,"TOP Value: %04d", top);     // Format the string (use %f if value is a float)
//		  LCD_DrawString(10,40,buf1);
//	  }
//	  else {
//		  prev_state1 = 0;
//	  }
//
//	  if (middle && !prev_state2 && HAL_GetTick() - timer2 > 50) {
//		  timer2 = HAL_GetTick() ;
//		  prev_state2 = 1;
//		  sprintf(buf2,"Middle Value: %04d", middle);     // Format the string (use %f if value is a float)
//		  LCD_DrawString(10,50,buf2);
//	  }
//	  else {
//		  prev_state2 = 0;
//	  }
//
//	  if (bottom && !prev_state3 && HAL_GetTick() - timer3 > 50) {
//		  timer3 = HAL_GetTick() ;
//		  prev_state3 = 1;
//		  sprintf(buf3,"TOP Value: %04d", bottom);     // Format the string (use %f if value is a float)
//		  LCD_DrawString(10,60,buf3);
//	  }
//	  else {
//		  prev_state3 = 0;
//	  }

	  sprintf(buf1,"TOP Value: %04d", top);     // Format the string (use %f if value is a float)
	  sprintf(buf2, "Middle Value: %04x", middle);     // Format the string (use %f if value is a float)
	  sprintf(buf3, "Botoom Value: %04x", bottom);     // Format the string (use %f if value is a float)
	  sprintf(buf4, "Pitch Value: %04x", NoteIndex);     // Format the string (use %f if value is a float)

	  LCD_DrawString(10,40,buf1);
	  LCD_DrawString(10,50,buf2);
	  LCD_DrawString(10,60,buf3);
	  LCD_DrawString(10,70,buf4);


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
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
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
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC|RCC_PERIPHCLK_I2S2;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  PeriphClkInit.I2s2ClockSelection = RCC_I2S2CLKSOURCE_SYSCLK;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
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

  /** Common config
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
  hadc1.Init.ContinuousConvMode = ENABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 1;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_8;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_1CYCLE_5;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief I2S2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2S2_Init(void)
{

  /* USER CODE BEGIN I2S2_Init 0 */

  /* USER CODE END I2S2_Init 0 */

  /* USER CODE BEGIN I2S2_Init 1 */

  /* USER CODE END I2S2_Init 1 */
  hi2s2.Instance = SPI2;
  hi2s2.Init.Mode = I2S_MODE_MASTER_TX;
  hi2s2.Init.Standard = I2S_STANDARD_PHILIPS;
  hi2s2.Init.DataFormat = I2S_DATAFORMAT_16B;
  hi2s2.Init.MCLKOutput = I2S_MCLKOUTPUT_DISABLE;
  hi2s2.Init.AudioFreq = I2S_AUDIOFREQ_48K;
  hi2s2.Init.CPOL = I2S_CPOL_LOW;
  if (HAL_I2S_Init(&hi2s2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2S2_Init 2 */

  /* USER CODE END I2S2_Init 2 */

}

/**
  * @brief TIM1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM1_Init(void)
{

  /* USER CODE BEGIN TIM1_Init 0 */

  /* USER CODE END TIM1_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};
  TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

  /* USER CODE BEGIN TIM1_Init 1 */

  /* USER CODE END TIM1_Init 1 */
  htim1.Instance = TIM1;
  htim1.Init.Prescaler = 71;
  htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim1.Init.Period = 65535;
  htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim1.Init.RepetitionCounter = 0;
  htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  if (HAL_TIM_Base_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim1, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim1, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
  sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
  sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
  sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
  sBreakDeadTimeConfig.DeadTime = 0;
  sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
  sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
  sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
  if (HAL_TIMEx_ConfigBreakDeadTime(&htim1, &sBreakDeadTimeConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM1_Init 2 */

  /* USER CODE END TIM1_Init 2 */
  HAL_TIM_MspPostInit(&htim1);

}

/**
  * Enable DMA controller clock
  */
static void MX_DMA_Init(void)
{

  /* DMA controller clock enable */
  __HAL_RCC_DMA1_CLK_ENABLE();

  /* DMA interrupt init */
  /* DMA1_Channel5_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel5_IRQn);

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
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_1, GPIO_PIN_RESET);

  /*Configure GPIO pin : PA0 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : PA4 PA5 PA6 */
  GPIO_InitStruct.Pin = GPIO_PIN_4|GPIO_PIN_5|GPIO_PIN_6;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : PB14 */
  GPIO_InitStruct.Pin = GPIO_PIN_14;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : PD12 */
  GPIO_InitStruct.Pin = GPIO_PIN_12;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pins : PC7 PC8 PC9 PC10
                           PC11 PC12 */
  GPIO_InitStruct.Pin = GPIO_PIN_7|GPIO_PIN_8|GPIO_PIN_9|GPIO_PIN_10
                          |GPIO_PIN_11|GPIO_PIN_12;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : PD2 */
  GPIO_InitStruct.Pin = GPIO_PIN_2;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pin : PE1 */
  GPIO_InitStruct.Pin = GPIO_PIN_1;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

/* USER CODE BEGIN MX_GPIO_Init_2 */
/* USER CODE END MX_GPIO_Init_2 */
}

/* FSMC initialization function */
static void MX_FSMC_Init(void)
{

  /* USER CODE BEGIN FSMC_Init 0 */

  /* USER CODE END FSMC_Init 0 */

  FSMC_NORSRAM_TimingTypeDef Timing = {0};

  /* USER CODE BEGIN FSMC_Init 1 */

  /* USER CODE END FSMC_Init 1 */

  /** Perform the SRAM1 memory initialization sequence
  */
  hsram1.Instance = FSMC_NORSRAM_DEVICE;
  hsram1.Extended = FSMC_NORSRAM_EXTENDED_DEVICE;
  /* hsram1.Init */
  hsram1.Init.NSBank = FSMC_NORSRAM_BANK1;
  hsram1.Init.DataAddressMux = FSMC_DATA_ADDRESS_MUX_DISABLE;
  hsram1.Init.MemoryType = FSMC_MEMORY_TYPE_SRAM;
  hsram1.Init.MemoryDataWidth = FSMC_NORSRAM_MEM_BUS_WIDTH_16;
  hsram1.Init.BurstAccessMode = FSMC_BURST_ACCESS_MODE_DISABLE;
  hsram1.Init.WaitSignalPolarity = FSMC_WAIT_SIGNAL_POLARITY_LOW;
  hsram1.Init.WrapMode = FSMC_WRAP_MODE_DISABLE;
  hsram1.Init.WaitSignalActive = FSMC_WAIT_TIMING_BEFORE_WS;
  hsram1.Init.WriteOperation = FSMC_WRITE_OPERATION_ENABLE;
  hsram1.Init.WaitSignal = FSMC_WAIT_SIGNAL_DISABLE;
  hsram1.Init.ExtendedMode = FSMC_EXTENDED_MODE_DISABLE;
  hsram1.Init.AsynchronousWait = FSMC_ASYNCHRONOUS_WAIT_DISABLE;
  hsram1.Init.WriteBurst = FSMC_WRITE_BURST_DISABLE;
  /* Timing */
  Timing.AddressSetupTime = 15;
  Timing.AddressHoldTime = 15;
  Timing.DataSetupTime = 255;
  Timing.BusTurnAroundDuration = 15;
  Timing.CLKDivision = 16;
  Timing.DataLatency = 17;
  Timing.AccessMode = FSMC_ACCESS_MODE_A;
  /* ExtTiming */

  if (HAL_SRAM_Init(&hsram1, &Timing, NULL) != HAL_OK)
  {
    Error_Handler( );
  }

  /** Disconnect NADV
  */

  __HAL_AFIO_FSMCNADV_DISCONNECTED();

  /* USER CODE BEGIN FSMC_Init 2 */

  /* USER CODE END FSMC_Init 2 */
}

/* USER CODE BEGIN 4 */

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

#ifdef  USE_FULL_ASSERT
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
