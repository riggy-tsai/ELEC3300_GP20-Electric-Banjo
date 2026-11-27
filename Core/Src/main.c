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
#include "fatfs.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "lcd.h"
#include <math.h>
#include "i2s.h"
#include "fatfs.h"
#include "recording.h"
#include "ds1307_for_stm32_hal.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include "pal_font.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* State Variables */
char file_list[8][16] = {"Record"};
uint32_t OctaveFour[13] = {100,247, 262, 294, 330, 349, 392, 440, 493, 600,700,800,900}; // Ocatve_4 Frequencies (C4->B4)
char rx_buf[2]= {0};
#define RX_BUF_SIZE 512

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
extern int16_t sine_lut[LUT_SIZE];
extern int16_t audio_buffer[AUDIO_BUFFER_SIZE];
extern uint8_t current_note_idx;
extern uint32_t frame_counter;
extern uint32_t phase_acc;
extern volatile uint32_t active_phase_inc;
static DIR dir;
static FILINFO fno;
extern volatile int current_item;
extern volatile int length;
uint8_t received_byte;              // Holds 1 incoming character at a time
char received_message[512];          // Stores the full command (up to 63 chars)
char rx_file_buf[512];          // Stores the full command (up to 63 chars)
uint8_t message_length = 0;         // Current character count
volatile uint8_t message_ready = 0; // Flag set to 1 when '\n' arrives
volatile uint16_t rx_idx = 0;
volatile uint32_t last_rx_time = 0;

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;
ADC_HandleTypeDef hadc2;
ADC_HandleTypeDef hadc3;

I2C_HandleTypeDef hi2c2;

I2S_HandleTypeDef hi2s2;
DMA_HandleTypeDef hdma_spi2_tx;

SD_HandleTypeDef hsd;

SPI_HandleTypeDef hspi1;
DMA_HandleTypeDef hdma_spi1_tx;

TIM_HandleTypeDef htim1;
TIM_HandleTypeDef htim3;

UART_HandleTypeDef huart2;

SRAM_HandleTypeDef hsram1;

/* USER CODE BEGIN PV */
const char *sheet[5] = {"", "", "", "", ""};
int sheet_count = 0;

static void Tone(uint32_t Frequency, uint32_t Duration);
static void noTone();
int map(int value,int curr_min,int curr_max, int new_min,int new_max) {
	return (int) (value-curr_min) *  (new_max - new_min) /  (curr_max - curr_min )  + new_min;
}
void LCD_DrawMenu(char items[][16], int num_items, int selected_index) {
	for (int j =0; j < num_items;j++) {
		char buf[12];
		if (selected_index == j) {
			sprintf(buf,"> name:%s",items[j]);
		}
		else {
			sprintf(buf,"name:%s",items[j]);
		}
		LCD_DrawString(10,20+15*j,buf);
	}
}


void append_note(const char *array[5], int *count, const char *label) {
    if (*count < 5) {
        array[*count] = label;
        (*count)++;
    } else {
        for (int i = 0; i < 4; i++) {
            array[i] = array[i + 1];
        }
        array[4] = label;
    }
}

void parse_input(const char *str)
{
    if (str == NULL || str[0] == '\0') {
        return;
    }

    // Case 1: First char is a letter AND second char is a digit (e.g., "C5", "A4")
    if (isalpha((unsigned char)str[0]) && isdigit((unsigned char)str[1])) {
        // Your function here, e.g.:
         uint16_t f = read_and_write((char *)str);
         Set_I2S_Frequency(f);
        return;
    }

    // Case 2: Entire string is a number (e.g., "440")
    char *endptr;
    long val = strtol(str, &endptr, 10);

    if (endptr != str && *endptr == '\0') {
        int num = (int)val;
        // Use num here, e.g.:
         Set_I2S_Frequency(num);
    }
}

FRESULT save_raw_to_sd(const char *filename, const char *data, uint16_t data_len, FIL *file)
{
    UINT bw;
    FRESULT res = f_open(file, filename, FA_CREATE_ALWAYS | FA_WRITE);
    if (res == FR_OK) {
        res = f_write(file, data, data_len, &bw);
        f_close(file);
    }
    return res;
}

uint16_t get_average_freq(uint8_t b1, uint16_t f1,
                          uint8_t b2, uint16_t f2,
                          uint8_t b3, uint16_t f3,
                          uint8_t b4, uint16_t f4)
{
    uint32_t sum = 0;
    uint8_t count = 0;

    if (b1 && f1 > 0) { sum += f1; count++; }
    if (b2 && f2 > 0) { sum += f2; count++; }
    if (b3 && f3 > 0) { sum += f3; count++; }
    if (b4 && f4 > 0) { sum += f4; count++; }

    if (count == 0) {
        return 0;
    }
    return (uint16_t)(sum / count);
}

#define FB_WIDTH_BYTES  25   // 200 pixels wide
#define FB_STRIDE       26   // +1 extra 0x00 byte so MOSI ends LOW
#define FB_HEIGHT       120  // 120 rows (doubled to 240 PAL lines)

#define LINE_TICKS      4608 // 64.0 us @ 72 MHz
#define HSYNC_TICKS     338  // 4.7 us
#define VSYNC_TICKS     4270 // 59.3 us
#define VIDEO_START     864  // 12.0 us

static uint8_t fb[FB_HEIGHT][FB_STRIDE];
static volatile uint16_t current_line = 0;



/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_FSMC_Init(void);
static void MX_TIM1_Init(void);
static void MX_ADC1_Init(void);
static void MX_I2S2_Init(void);
static void MX_SDIO_SD_Init(void);
static void MX_ADC2_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_SPI1_Init(void);
static void MX_ADC3_Init(void);
static void MX_I2C2_Init(void);
static void MX_TIM3_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static void Tone(uint32_t Frequency, uint32_t Duration)
{
//	if (HAL_GetTick() - timer )

    TIM1->ARR = (1000000UL / Frequency) - 1; // Set The PWM Frequency
    TIM1->CCR1 = (TIM1->ARR)>>1; // Set Duty Cycle 50%
//    HAL_Delay(Duration);
}


static void noTone()
{
    TIM1->CCR1 = 0; // Set Duty Cycle 0%
}

void set_pixel(int x, int y, int on) {
	if (x < 0 || x >= 200 || y < 0 || y >= 120) return;
    if (x < 0 || x >= (FB_WIDTH_BYTES * 8) || y < 0 || y >= FB_HEIGHT) return;
    if (on) fb[y][x >> 3] |=  (0x80 >> (x & 7));
    else    fb[y][x >> 3] &= ~(0x80 >> (x & 7));
}

static void pal_start(void) {
    // Configure SPI1 for DMA TX and enable it
    SPI1->CR2 |= SPI_CR2_TXDMAEN;
    SPI1->CR1 |= SPI_CR1_SPE;

    // Point DMA1 Channel 3 to SPI1->DR
    DMA1_Channel3->CCR &= ~DMA_CCR_EN;
    DMA1_Channel3->CPAR = (uint32_t)&SPI1->DR;
    DMA1_Channel3->CCR  = DMA_CCR_DIR | DMA_CCR_MINC | DMA_CCR_PL_1;

    // Configure TIM3 for 64 us PAL lines (PWM Mode 2 on CH2 -> PB5)
    TIM3->CR1   = 0;
    TIM3->PSC   = 0;
    TIM3->ARR   = LINE_TICKS - 1;
    TIM3->CCMR1 = (7U << 12) | TIM_CCMR1_OC2PE; // CH2: PWM Mode 2 + Preload
    TIM3->CCER  = TIM_CCER_CC2E;                // Enable CH2 output on PB5
    TIM3->CCR2  = HSYNC_TICKS;                  // Sync pulse width on CH2
    TIM3->CCR1  = VIDEO_START;                  // Video start trigger on CH1
    TIM3->DIER  = TIM_DIER_UIE | TIM_DIER_CC1IE;
    TIM3->EGR   = TIM_EGR_UG;
    TIM3->CR1   = TIM_CR1_ARPE | TIM_CR1_CEN;
}

void pal_tim3_isr(void) {
    if (TIM3->SR & TIM_SR_UIF) {
        TIM3->SR &= ~TIM_SR_UIF;

        current_line++;
        if (current_line >= 312) current_line = 0;

        uint16_t next_line = (current_line + 1 >= 312) ? 0 : (current_line + 1);
        TIM3->CCR2 = (next_line < 3) ? VSYNC_TICKS : HSYNC_TICKS;
    }

    if (TIM3->SR & TIM_SR_CC1IF) {
        TIM3->SR &= ~TIM_SR_CC1IF;

        if (current_line >= 40 && current_line < 240) {
            uint16_t row = (current_line - 40) >> 1;

            // 1. Prepare DMA while timing doesn't matter yet
            DMA1_Channel3->CCR &= ~DMA_CCR_EN;
            DMA1->IFCR = DMA_IFCR_CGIF3;
            DMA1_Channel3->CMAR  = (uint32_t)fb[row];
            DMA1_Channel3->CNDTR = FB_STRIDE;

            // 2. Wait for an exact hardware timer tick to cancel interrupt latency
            while (TIM3->CNT < (VIDEO_START + 500));

            // 3. Fire DMA at the exact same horizontal position every line
            DMA1_Channel3->CCR |= DMA_CCR_EN;
        }
    }
}

static const uint8_t glyph_H[7] = {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
static const uint8_t glyph_E[7] = {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
static const uint8_t glyph_L[7] = {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
static const uint8_t glyph_O[7] = {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};

static void draw_glyph(int x, int y, const uint8_t glyph[7], int scale) {
    for (int row = 0; row < 7; row++) {
        for (int col = 0; col < 5; col++) {
            if (glyph[row] & (0x10 >> col)) {
                for (int sy = 0; sy < scale; sy++) {
                    for (int sx = 0; sx < scale; sx++) {
                        set_pixel(x + col * scale + sx, y + row * scale + sy, 1);
                    }
                }
            }
        }
    }
}

static void draw_hello(int x, int y, int scale) {
    const uint8_t *word[5] = {glyph_H, glyph_E, glyph_L, glyph_L, glyph_O};
    int step = 6 * scale; // 5px glyph + 1px space

    for (int i = 0; i < 5; i++) {
        draw_glyph(x + i * step, y, word[i], scale);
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
  MX_DMA_Init();
  MX_FSMC_Init();
  MX_TIM1_Init();
  MX_ADC1_Init();
  MX_I2S2_Init();
  MX_FATFS_Init();
  MX_SDIO_SD_Init();
  MX_ADC2_Init();
  MX_USART2_UART_Init();
  MX_SPI1_Init();
  MX_ADC3_Init();
  MX_I2C2_Init();
  MX_TIM3_Init();
  /* USER CODE BEGIN 2 */
  LCD_INIT();
//  char buf1[64];
//  char buf2[32];// Create a buffer to hold the text
//  char buf3[32];
//    char buf5[32];

//  char buf6[32];
  int timer1 = 0;
  int prev_state1 = 0;
  int timer2 = 0;
  int prev_state2 = 0;
  int timer3 = 0;
  int timer4=0;
  int prev_state3 = 0;
  int timer5=0;
  int cont = 0;
  int timer6 = 0;
  int prev_state4=0;

//  int prev_state3 = 0;
  int recording = 0;
//  char buf7[32];
//  char buf8[32];
  int prev_freq = 0;
  int freq = 0;
  int freq2 = 0;
  int play_record_timer = 0;
  int record_playing = 0;
  int counter_for_playing_recording = 0;
  int current_playing = 0;
  int prev_recording_freq = 0;
  uint32_t record_timer =0;
  int play_timer = 0;
  int select_state = 0;
  int master_button_state_3 = 0;
  int master_button_timer_3 = 0;
  int master_button_state_4 = 0;
  int master_button_timer_4 = 0;
  uint16_t freq4=0;
  uint16_t freq3=0;
  int beep_active1 = 0;
  int i2c_timer = 0;
  char pending_filename[16] = {0};
  int max_visible = 4;
  int start_idx = 0;
  int append_timer = 0;
  int len = 0;
//  char *sheet[5];

//  int play_from_


//HAL_Delay(500); // Give SD card 500ms to power up
  HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
  HAL_ADCEx_Calibration_Start(&hadc1);
  HAL_ADCEx_Calibration_Start(&hadc2);
  HAL_ADCEx_Calibration_Start(&hadc3);

  // 1. Build the sine wave lookup table once
	Init_Sine_LUT();

	// 2. Pre-fill the entire buffer before starting DMA
	Fill_Audio_Buffer(audio_buffer, AUDIO_BUFFER_SIZE);

	// 3. Start non-blocking circular DMA transmission
	HAL_I2S_Transmit_DMA(&hi2s2, (uint16_t *)audio_buffer, AUDIO_BUFFER_SIZE);

	FATFS myFATFS;
	FIL myFILE;
	UINT numberofbytes;
	FRESULT res;
	char* FileName;

	recording_t recorded_array[MAX_RECORDING_SIZE];
	HAL_Delay(900); // Give SD card 500ms to power up
	res = f_mount(&SDFatFS, (TCHAR const*)SDPath, 1);
	if (res == FR_OK) {
		char buff2[32];
		sprintf(buff2,"OK code:%04d",res);
		LCD_DrawString(10,200,"SD installed and read to use");
	} else {
		char buf13[32];
		sprintf(buf13,"Error code:%04d",res);
		LCD_DrawString(10,200,buf13);
	}


	// reading directory from memory
//	LCD_DrawString(10,220,"All working until now");
	HAL_Delay(500); // Give SD card 500ms to power up

	length = read_file_number(&dir,&fno,file_list,10);
//	char buf14[32];
//	sprintf(buf14,"Error code:%04d",length);
//	LCD_DrawString(10,230,buf14);

////	int length = 0;
////	strcpy(file_list,);

////
	HAL_Delay(700);

	  HAL_ADC_Start(&hadc1);
	  HAL_ADC_PollForConversion(&hadc1,100);

	  HAL_ADC_Start(&hadc2);
	  HAL_ADC_PollForConversion(&hadc2,100);

	  HAL_ADC_Start(&hadc3);
	  HAL_ADC_PollForConversion(&hadc3,100);
	  //	if (length>0) {
//		char buf[32];
//		sprintf(buf,"No.of file:%04d",length);
//		LCD_DrawString(10,220,buf);
//	}
//	else {
//		LCD_DrawString(10,220,"Error in reading dir");
//
//	}
		HAL_Delay(700);

		const char *DAYS_OF_WEEK[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
		/* Start DS1307 timing. Pass user I2C handle pointer to function. */
		DS1307_Init(&hi2c2);
		/* To test leap year correction. */
//		DS1307_SetTimeZone(+8, 00);
//		DS1307_SetDate(26);
//		DS1307_SetMonth(11);
//		DS1307_SetYear(2026);
//		DS1307_SetDayOfWeek(4);
//		DS1307_SetHour(18);
//		DS1307_SetMinute(14);
//		DS1307_SetSecond(00);
//	}

	//loading from memory
//	int len = read_from_file_recording("fun.txt",&myFILE,recorded_array);
//	int len = 0;
//	if (len >0 ) {
//		char buf12[32];
//		sprintf(buf12,"No.of notes:%04d",len);
//		LCD_DrawString(10,180,buf12);
//	}
	HAL_Delay(700);
	HAL_UART_Receive_IT(&huart2, &received_byte, 1);

	// Draw test pattern: white border + checkerboard
	// Clear framebuffer
	for (int y = 0; y < FB_HEIGHT; y++) {
	    for (int x = 0; x < FB_STRIDE; x++) {
	        fb[y][x] = 0;
	    }
	}

	// Draw centered "HELLO" (scale 4 = 116x28 pixels)
//	draw_hello(42, 46, 4);

	pal_start();
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
//	  drawString(10, 10, "STM32 PAL VIDEO\nLINE 2: OK");
//	  const char *sheet[5] = {"C4", "E4", "G4", "B4", "C5"};
//	  drawMusicSheet(10, 70, sheet);
//	  drawMusicSheet(10, 70, sheet);
	  // Use 50ms timeout: fast enough for live notes, long enough to catch a full file dump
	  if (rx_idx > 0 && (HAL_GetTick() - last_rx_time > 500))
	  {
	      uint16_t bytes_received = rx_idx;
	      rx_file_buf[bytes_received] = '\0';

	      char *data_start = rx_file_buf;
	      uint16_t data_len = bytes_received;

	      // 1. Check if this packet starts with "NAME:"
	      if (strncmp(rx_file_buf, "NAME:", 5) == 0)
	      {
	          char *newline = strchr(rx_file_buf, '\n');
	          size_t name_len = (newline != NULL)
	                            ? (size_t)(newline - (rx_file_buf + 5))
	                            : strlen(rx_file_buf + 5);

	          // Strip trailing '\r' if present
	          while (name_len > 0 && (rx_file_buf[5 + name_len - 1] == '\r' ||
	                                  rx_file_buf[5 + name_len - 1] == '\n')) {
	              name_len--;
	          }
	          if (name_len >= sizeof(pending_filename)) {
	              name_len = sizeof(pending_filename) - 1;
	          }

	          memcpy(pending_filename, rx_file_buf + 5, name_len);
	          pending_filename[name_len] = '\0';

	          // If note data arrived in the same transfer, advance past the header
	          if (newline != NULL) {
	              data_start = newline + 1;
	              data_len = bytes_received - (uint16_t)(data_start - rx_file_buf);
	          } else {
	              data_len = 0;
	          }

	          // Header arrived alone — wait for the next packet with the actual notes
	          if (data_len == 0) {
	              LCD_DrawString(10, 130, "Got name, waiting...");
	              rx_idx = 0;
	              continue;
	          }
	      }

	      // 2. Save to SD if we have note data (contains ',' or a pending filename is set)
	      if (strchr(data_start, ',') != NULL || pending_filename[0] != '\0')
	      {
	          char filename[16];
	          if (pending_filename[0] != '\0') {
	              strncpy(filename, pending_filename, sizeof(filename));
	              pending_filename[0] = '\0'; // Clear after use
	          } else {
	              snprintf(filename, sizeof(filename), "bt%04lu.txt", HAL_GetTick() % 10000);
	          }
			  TIM3->CR1 &= ~TIM_CR1_CEN;                              // Pause PAL video

	          FRESULT save_res = save_raw_to_sd(filename, data_start, data_len, &myFILE);

	          char msg[32];
	          if (save_res == FR_OK) {
	              snprintf(msg, sizeof(msg), "Saved: %s (%uB)", filename, data_len);
	              length = read_file_number(&dir, &fno, file_list,10);
	          } else {
	              snprintf(msg, sizeof(msg), "SD Err: %d", save_res);
	          }
			  TIM3->CR1 |= TIM_CR1_CEN;      // Resume PAL video

	          LCD_DrawString(10, 130, msg);
	      }
	      // 3. Single live command (e.g., "C5" or "440")
	      else
	      {
	          rx_file_buf[strcspn(rx_file_buf, "\r\n")] = '\0';
	          LCD_DrawString(10, 130, rx_file_buf);
	          parse_input(rx_file_buf);
	      }

	      rx_idx = 0;
	  }

	  if ( HAL_GetTick() - i2c_timer > 1000) {
		  i2c_timer = HAL_GetTick();

//		LCD_DrawMenu(file_list,length,0);
		uint8_t hour = DS1307_GetHour();
		uint8_t minute = DS1307_GetMinute();
		uint8_t seconds = DS1307_GetSecond();
//		int8_t zone_hr = DS1307_GetTimeZoneHour();
//		uint8_t zone_min = DS1307_GetTimeZoneMin();
		char buffer[32] = { 0 };
		sprintf(buffer,"Time:%02d:%02d:%02d",
				hour, minute, seconds);
		/* May show warning below. Ignore and proceed. */
//			HAL_UART_Transmit(&huart1, buffer, strlen(buffer), 1000);
			LCD_DrawString(0,80,buffer);
			drawString(0, 10, buffer);

//			HAL_StatusTypeDef i2c_status = HAL_I2C_IsDeviceReady(&hi2c2, 0x68 << 1, 3, 100);
//			char dbg[32];
//			sprintf(dbg, "I2C Status: %d", i2c_status);
//			LCD_DrawString(0, 50, dbg);
//			const char *sheet[5] = {"C4", "E4", "", "", ""}; // Draws C4 and E4, leaves the last 3 slots blank
//			drawMusicSheet(10, 35, sheet);
			drawMusicSheet(0, 55, sheet);

	  }

//		HAL_Delay(250);


	  if (current_item >= max_visible) {
	      start_idx = current_item - max_visible + 1;
	  }
	  if (current_item < max_visible) {
		  start_idx = 0;
	  }

	  for (int i = 0; i < max_visible; i++) {
	      int j = start_idx + i;
	      char buf[20];

	      if (j < length) {
	          if (current_item == j) {
	              snprintf(buf, sizeof(buf), "> %-12s", file_list[j]);
	          } else {
	              snprintf(buf, sizeof(buf), "  %-12s", file_list[j]);
	          }
	      } else {
	          snprintf(buf, sizeof(buf), "              "); // Clear unused rows
	      }

	      LCD_DrawString(10, 20 + 15 * i, buf);
	  }

	  char buf5[40];
	  char buf6[40];
	  uint16_t adc_value = HAL_ADC_GetValue(&hadc1);
	  adc_value = map(adc_value,10,4096,0,50);
//	  sprintf(buf5,"ADC1 Value: %04d", adc_value);     // Format the string (use %f if value is a float)
//	  LCD_DrawString(10,280,buf5);

//	  char buf10[16];
//////
//	  snprintf(buf10, sizeof(buf10), "BLE: %c,%c", rx_buf[0], rx_buf[1]);
//	  LCD_DrawString(10,240,buf10);


	  uint8_t first = HAL_GPIO_ReadPin(GPIOE,GPIO_PIN_5); // E5
	  uint8_t second = HAL_GPIO_ReadPin(GPIOE,GPIO_PIN_6); // E6
	  uint8_t third = HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_4); // C4

	  uint8_t bn2_first = HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_6); // C6
	  uint8_t bn2_second = HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_8); // B8
	  uint8_t bn2_third = HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_1); // B1

	  uint8_t masterButton1 = HAL_GPIO_ReadPin(GPIOB,GPIO_PIN_14); // C2
	  uint8_t masterButton2 = HAL_GPIO_ReadPin(GPIOD,GPIO_PIN_3); // D3 tick
	  uint8_t masterButton3 = HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_7); // C7 tick
	  uint8_t masterButton4 = HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_3); //  C3 tick
//
//	  char buf1[32];
//	  char buf2[32];
//	  char buf3[32];
//	  char buf19[32];
////
//	  sprintf(buf1,"But01:%d",first);
//	  sprintf(buf2,"sec:%d",second);
//	  sprintf(buf3,"But03:%d",third);
////	  sprintf(buf19,"ButMaster:%d",masterButton2);
////
//	  LCD_DrawString(10,120,buf1);
//	  LCD_DrawString(10,135,buf2);
//	  LCD_DrawString(10,150,buf3);
////	  LCD_DrawString(10,170,buf19);

	  uint8_t select = HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_13); // select

	  if ( select && strcmp(file_list[current_item],"Record")==0 && !prev_state2 && HAL_GetTick() - timer2 > 1000) {
		  timer2 = HAL_GetTick() ;
		  prev_state2 = 1;
//		  if (!recording) {
//			  record_timer = HAL_GetTick();
//		  }
		  recording = (recording)? 0:1;
		  record_timer = HAL_GetTick();
		  if (!recording) {
//				uint8_t date = DS1307_GetDate();
//				uint8_t month = DS1307_GetMonth();
//				uint16_t year = DS1307_GetYear();
//				uint8_t dow = DS1307_GetDayOfWeek();
				uint8_t hour = DS1307_GetHour();
				uint8_t minute = DS1307_GetMinute();
				uint8_t seconds = DS1307_GetSecond();
		//		int8_t zone_hr = DS1307_GetTimeZoneHour();
		//		uint8_t zone_min = DS1307_GetTimeZoneMin();
				char buffer[32] = { 0 };
				snprintf(buffer, sizeof(buffer),"b%02d%02d%02d.txt",
						hour, minute, seconds);
//				buffer[32] = "";
			  recording_append(9999999,HAL_GetTick()-record_timer);
			  TIM3->CR1 &= ~TIM_CR1_CEN;                              // Pause PAL video
			  int success = write_to_file_recording(buffer,&myFILE);
			  if (!success) {
				  LCD_DrawString(10,160,"Write to file Completed");
			  }
			  else {
				  char buffe[32];
				  sprintf(buffe,"Error code: %04d",success);
				  LCD_DrawString(10,160,buffe);
			  }
			length = read_file_number(&dir,&fno,file_list,10);

			  TIM3->CR1 |= TIM_CR1_CEN;      // Resume PAL video
		  } else {
			  datacount = 0 ;
			  record_timer = HAL_GetTick();
		  }
	  } else {
		  prev_state2 = 0;
	  }
	  if (recording) {
		  LCD_DrawString(10,120,"Start Recording");
	  }
//	  else {
//		  LCD_DrawString(10,120,"Not Recording");
//	  }

	  if ( select && strcmp(file_list[current_item],"Record")!=0 && !select_state && HAL_GetTick() - timer1 > 1000) {
		  //playing recording
		  select_state = 1;
		  timer1 = HAL_GetTick() ;
//		recording_t recorded_array[MAX_RECORDING_SIZE]={0};
		  len = read_from_file_recording(file_list[current_item],&myFILE,recorded_array);
		  char buf20[32];
		  sprintf(buf20,"PLaying: %s",file_list[current_item]);
		  LCD_DrawString(10,140,buf20);
		  if (len == 0) {
			  LCD_DrawString(10,160,"File doesn't exist");
		  }
		  else {
			  counter_for_playing_recording = 0;
			  record_playing = 1;
		  }
		  play_record_timer = HAL_GetTick();

	  }
	  else {
		  select_state=0;
		  prev_state1= 0;
	  }


	  if (record_playing) {
//		  LCD_DrawString(10,220,"Back In Time");
		  char buf12[64];
		  char buf13[64];

		  if (record_playing && counter_for_playing_recording <= len) {
		      uint32_t elapsed = HAL_GetTick() - play_record_timer;
		      recording_t current_note = recorded_array[counter_for_playing_recording];

		      if (elapsed >= current_note.timestamp) {

		          if (current_note.freq == 9999999) {
		              record_playing = 0;
		              Tone(0, 10);
		              LCD_DrawString(10, 150, "Ended");
		    		  Set_I2S_Frequency(0);
		          }
		          else {
		              Tone(current_note.freq, 10);

		    		  Set_I2S_Frequency(current_note.freq);

		              char buf12[32];
		              sprintf(buf12, "Now Playing freq:%04d", (int)current_note.freq);
		              LCD_DrawString(10, 250, buf12);
		              sprintf(buf12, "Played note:%04d", (int)counter_for_playing_recording);
		              LCD_DrawString(10, 220, buf12);
		              counter_for_playing_recording++;
			    	  append_note(sheet, &sheet_count,freq_to_label(current_note.freq) );

		          }
		      }
		  }

	  }



	  // Each button only stays "active" for 150ms after its rising-edge press
	  uint8_t active1 = (HAL_GetTick() - timer1 < 150);
	  uint8_t active2 = (HAL_GetTick() - timer4 < 150);
	  uint8_t active3 = (HAL_GetTick() - master_button_timer_3 < 150);
	  uint8_t active4 = (HAL_GetTick() - master_button_timer_4 < 150);
	  uint16_t avg_freq = get_average_freq(
	      active1, freq,
	      active2, freq2,
	      active3, freq3,
	      active4, freq4
	  );


	  if (avg_freq > 0) {
	      Set_I2S_Frequency(avg_freq + adc_value);
	      Tone(avg_freq + adc_value, 10);
	      char buffer2[30];
	      snprintf(buffer2,sizeof(buffer2),"Hz:%04d",avg_freq+adc_value);
	      drawString(80, 10, buffer2);
	      char buffer3[30];
	      snprintf(buffer3,sizeof(buffer3),"%s",freq_to_label(avg_freq+adc_value));
	      drawString(130, 10, buffer3);
	      if (HAL_GetTick() - append_timer>150) {
	    	  append_timer = HAL_GetTick();
	    	  append_note(sheet, &sheet_count,freq_to_label(avg_freq+adc_value) );
	      }
	  }
	  else if (!record_playing) {
	      Set_I2S_Frequency(0);
	      noTone();
	  }

	  if (masterButton1 &&  HAL_GetTick() - timer1 > 100 && !prev_state1 &&!cont ) {
		  timer1 = HAL_GetTick() ;
		  prev_state1 = 1;
		  cont=1;

		  if (!bn2_first && !bn2_second && !bn2_third) {
//			  freq = OctaveFour[2];
			  freq = read_and_write("C5");

//			  Set_I2S_Frequency("C4");
		  }
		  else if (!bn2_first && !bn2_second && bn2_third) {
//			  freq = OctaveFour[3];
			  freq = read_and_write("D5");

//			  Set_I2S_Frequency(read_and_write("D4")+adc_value);
		  }
		  else if (!bn2_first && bn2_second && !bn2_third) {
			  freq = read_and_write("E5");
//			  Set_I2S_Frequency(read_and_write("E4")+adc_value);
		  }
		  else if (!bn2_first && bn2_second && bn2_third) {
//			  freq = OctaveFour[5];
			  freq = read_and_write("F5");

//			  Tone(OctaveFour[5]+adc_value, 10);
		  } else if (bn2_first && !bn2_second && !bn2_third) {
//			  freq = OctaveFour[6];
			  freq = read_and_write("G5");
		  }
		  else if (bn2_first && !bn2_second && bn2_third) {
//			  freq = OctaveFour[7];
			  freq = read_and_write("A5");

		  }
		  else if (bn2_first && bn2_second && !bn2_third) {
//			  freq = OctaveFour[8];
			  freq = read_and_write("B5");

		  }
		  else {
			  freq = read_and_write("B4");

//			  freq =OctaveFour[1];
		  }

		  Tone(freq+adc_value, 10);
//		  Set_I2S_Frequency(freq);

		  if (recording && prev_freq != (freq+adc_value) && HAL_GetTick()-timer3>100) {
			  timer3=HAL_GetTick();
//			  sprintf(buf)
			  LCD_DrawString(10,160," Recording notes");
			  recording_append(freq+adc_value,HAL_GetTick()-record_timer);
		  }
//		  sprintf(buf7,"Prev_freq:%d",prev_freq);
//		  LCD_DrawString(10,140,buf7);
//		  sprintf(buf8,"freq:%d",freq);
//		  LCD_DrawString(10,150,buf7);
		  prev_freq = freq+adc_value;
//		  LCD_DrawString(10,80,"Master Pressed");
		  char buf8[32];
		  sprintf(buf8,"freq:%d",freq+adc_value);
		  LCD_DrawString(10,280,buf8);

//		  char buf10[32];
//		  sprintf(buf10,"count:%04d",datacount);
//		  LCD_DrawString(10,180,buf10);
	  }
	  else if (masterButton1) {
		  prev_state1 = 1;
		  noTone();
	  }
	  else if (!masterButton1) {
		  prev_state1 = 0;
		  noTone();
		  cont = 0;
	  }
	  if (masterButton1 &&  HAL_GetTick() - timer1 < 150&& prev_state1) { // for making it last longer
	  		  Tone(freq+adc_value, 10);
	  	 }

	  if (masterButton2 && !prev_state3 && HAL_GetTick() - timer4 > 100) {

		  timer4 = HAL_GetTick() ;
		  prev_state3 = 1;
		  play_timer = HAL_GetTick() ;

		  if (!first && !second && !third) {
			  freq2 = read_and_write("C6");
		  }
		  else if (!first && !second&&third) {
			  freq2 = read_and_write("D6");
//			  Tone(OctaveFour[3]+adc_value, 10);
//			  LCD_DrawString(10,100,"D4 Pressed");
//			  Set_I2S_Frequency(read_and_write("D4")+adc_value);
		  }
		  else if (!first && second && !third) {
			  freq2 = read_and_write("E6");
//			  Tone(OctaveFour[4]+adc_value, 10);
//			  LCD_DrawString(10,100,"E4 Pressed");
//			  Set_I2S_Frequency(read_and_write("E4")+adc_value);
		  }
		  else if (!first && second && third) {
			  freq2 = read_and_write("F6");
//			  Tone(OctaveFour[5]+adc_value, 10);
//			  LCD_DrawString(10,100,"F4 Pressed");
		  } else if (first && !second && !third) {
			  freq2 = read_and_write("G6");
//			  LCD_DrawString(10,100,"G4 Pressed");

		  }
		  else if (first && !second && third) {
			  freq2 = read_and_write("A6");
//			  Tone(OctaveFour[7]+adc_value, 10);
//			  LCD_DrawString(10,100,"A4 Pressed");
		  }
		  else if (first && second && !third) {
			  freq2 = read_and_write("B6");
//			  Tone(OctaveFour[8]+adc_value, 10);
//			  LCD_DrawString(10,100,"B4 Pressed");
		  }
		  else {
			  freq2 =read_and_write("B5");
//			  LCD_DrawString(10,100,"ONly Master Pressed");
		  }

//		  Tone(freq2, 10);
		  Set_I2S_Frequency(freq2+adc_value);

		  if (recording && prev_freq != (freq2+adc_value) && HAL_GetTick()-timer5>100) {
			  timer5=HAL_GetTick();
//			  sprintf(buf)
//			  LCD_DrawString(10,80," Pressed");
			  recording_append(freq2+adc_value,HAL_GetTick()-record_timer);
		  }
//		  sprintf(buf7,"Prev_freq:%d",prev_freq);
//		  LCD_DrawString(10,140,buf7);
		  char buf8[32];
		  sprintf(buf8,"freq:%d",freq2+adc_value);
		  LCD_DrawString(10,300,buf8);
		  prev_freq = freq2+adc_value;
//		  LCD_DrawString(10,80,"Master Pressed");
//		  char buf10[32];
//		  sprintf(buf10,"count:%04d",datacount);
//		  LCD_DrawString(10,180,buf10);
	  }
	  // need to recover the following part later on
//	  else if (masterButton2) {
//		  prev_state3 = 1;
//		  Set_I2S_Frequency(0);
//	  }
//	  else if (!masterButton2 || HAL_GetTick() - timer4 > 1000) {
//		  prev_state3 = 0;
////		  noTone();
//		  Set_I2S_Frequency(0);
//	  }
//	  if (masterButton2 &&  HAL_GetTick() - timer4 < 150&& prev_state3) { // for making it last longer
//		  Set_I2S_Frequency(freq2+adc_value);
//	  }
	  if (HAL_GetTick() - timer4 >= 150) {
		  Set_I2S_Frequency(0);
	  }
	  prev_state3 = masterButton2;
	  char buf20[40];
	  char buf21[40];

//
	  freq3 = HAL_ADC_GetValue(&hadc3);
	  freq3 = map(freq3,0,4096,131,247);

	  sprintf(buf20,"ADC  Value: %04d", freq3);     // Format the string (use %f if value is a float)
//	  LCD_DrawString(10,260,buf20);

	  freq4 = HAL_ADC_GetValue(&hadc2);
	  freq4 = map(freq4,0,4096,262,494);
//	  sprintf(buf21,"ADC2 Value: %04d", freq4);     // Format the string (use %f if value is a float)
//	  LCD_DrawString(10,280,buf21);
//	  Set_I2S_Frequency(freq3);

	  if (masterButton3 && HAL_GetTick() - master_button_timer_3 > 100&& !master_button_state_3) {
		  master_button_timer_3 = HAL_GetTick();
		  master_button_state_3 = 1;
//		  if (HAL_ADCEx_InjectedPollForConversion(&hadc2, 10) == HAL_OK) {
//			  freq3 = HAL_ADCEx_InjectedGetValue(&hadc2, ADC_INJECTED_RANK_1);
//			  freq4 = HAL_ADCEx_InjectedGetValue(&hadc2, ADC_INJECTED_RANK_2);
//		  freq3 = HAL_ADC_GetValue(&hadc2);
//		  uint16_t freq3 = HAL_ADC_GetValue(&hadc2);
//		  freq3 = map(freq3,10,4096,131,349);
		  uint16_t adc_value = HAL_ADC_GetValue(&hadc1);
		  adc_value = map(adc_value,10,4096,0,50);
//		  sprintf(buf5,"ADC1 injected A5 Value: %04d", freq3);     // Format the string (use %f if value is a float)
//		  LCD_DrawString(10,170,buf5);
		  Set_I2S_Frequency(freq3+adc_value);
  		  Tone(freq3+adc_value, 10);
	  }
	  else if (masterButton3) {
		  master_button_state_3 = 1;
		  noTone();
	  }
	  else if (!masterButton3 || HAL_GetTick() - master_button_timer_3 > 1000) {
		  master_button_state_3 = 0;
	  }
//	  if (masterButton3 &&  HAL_GetTick() - master_button_timer_3 < 150&& master_button_state_3) { // for making it last longer
//		  Tone(freq3+adc_value,10);
//	  }

	  if (masterButton4 && HAL_GetTick() - master_button_timer_4 > 100&& !master_button_state_4) {
		  master_button_timer_4 = HAL_GetTick();
		  master_button_state_4 = 1;
//		  freq3 = HAL_ADCEx_InjectedGetValue(&hadc2, ADC_INJECTED_RANK_1);
//		  freq4 = HAL_ADCEx_InjectedGetValue(&hadc2, ADC_INJECTED_RANK_2);
//		  uint16_t freq4 = HAL_ADC_GetValue(&hadc3);

//		  freq4 = map(freq4,10,4096,131,247);
//		  uint16_t freq4 = HAL_ADC_GetValue(&hadc3);
//		  freq4 = map(freq4,10,4096,131,349);
		  uint16_t adc_value = HAL_ADC_GetValue(&hadc1);
		  adc_value = map(adc_value,10,4096,0,50);
//		  sprintf(buf6,"ADC2 PC2 Value: %04d", freq4);     // Format the string (use %f if value is a float)
//		  LCD_DrawString(10,190,buf6);
		  Set_I2S_Frequency(freq4+adc_value);
  		  Tone(freq4+adc_value, 10);
	  }
	  else if (masterButton4) {
		  master_button_state_4 = 1;
		  noTone();
	  }
	  else if (!masterButton4 || HAL_GetTick() - master_button_timer_4 > 1000) {
		  master_button_state_4 = 0;
//		  noTone();
//		  noTone();
	  }
//	  if (masterButton4 &&  HAL_GetTick() - master_button_timer_4 < 150&& master_button_state_4) { // for making it last longer
//		  Tone(freq4+adc_value,10);
//	  }

	  __WFI();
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
  sConfig.Channel = ADC_CHANNEL_6;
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
  * @brief ADC2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC2_Init(void)
{

  /* USER CODE BEGIN ADC2_Init 0 */

  /* USER CODE END ADC2_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC2_Init 1 */

  /* USER CODE END ADC2_Init 1 */

  /** Common config
  */
  hadc2.Instance = ADC2;
  hadc2.Init.ScanConvMode = ADC_SCAN_ENABLE;
  hadc2.Init.ContinuousConvMode = ENABLE;
  hadc2.Init.DiscontinuousConvMode = DISABLE;
  hadc2.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc2.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc2.Init.NbrOfConversion = 1;
  if (HAL_ADC_Init(&hadc2) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_5;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_1CYCLE_5;
  if (HAL_ADC_ConfigChannel(&hadc2, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC2_Init 2 */

  /* USER CODE END ADC2_Init 2 */

}

/**
  * @brief ADC3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC3_Init(void)
{

  /* USER CODE BEGIN ADC3_Init 0 */

  /* USER CODE END ADC3_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC3_Init 1 */

  /* USER CODE END ADC3_Init 1 */

  /** Common config
  */
  hadc3.Instance = ADC3;
  hadc3.Init.ScanConvMode = ADC_SCAN_DISABLE;
  hadc3.Init.ContinuousConvMode = ENABLE;
  hadc3.Init.DiscontinuousConvMode = DISABLE;
  hadc3.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc3.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc3.Init.NbrOfConversion = 1;
  if (HAL_ADC_Init(&hadc3) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_12;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_1CYCLE_5;
  if (HAL_ADC_ConfigChannel(&hadc3, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC3_Init 2 */

  /* USER CODE END ADC3_Init 2 */

}

/**
  * @brief I2C2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C2_Init(void)
{

  /* USER CODE BEGIN I2C2_Init 0 */

  /* USER CODE END I2C2_Init 0 */

  /* USER CODE BEGIN I2C2_Init 1 */

  /* USER CODE END I2C2_Init 1 */
  hi2c2.Instance = I2C2;
  hi2c2.Init.ClockSpeed = 100000;
  hi2c2.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c2.Init.OwnAddress1 = 0;
  hi2c2.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c2.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c2.Init.OwnAddress2 = 0;
  hi2c2.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c2.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C2_Init 2 */

  /* USER CODE END I2C2_Init 2 */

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
  * @brief SDIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_SDIO_SD_Init(void)
{

  /* USER CODE BEGIN SDIO_Init 0 */

  /* USER CODE END SDIO_Init 0 */

  /* USER CODE BEGIN SDIO_Init 1 */
  hsd.Instance = SDIO;
  hsd.Init.ClockEdge = SDIO_CLOCK_EDGE_RISING;
  hsd.Init.ClockBypass = SDIO_CLOCK_BYPASS_DISABLE;
  hsd.Init.ClockPowerSave = SDIO_CLOCK_POWER_SAVE_DISABLE;

  hsd.Init.BusWide = SDIO_BUS_WIDE_1B;
  /* USER CODE END SDIO_Init 1 */
  hsd.Instance = SDIO;
  hsd.Init.ClockEdge = SDIO_CLOCK_EDGE_RISING;
  hsd.Init.ClockBypass = SDIO_CLOCK_BYPASS_DISABLE;
  hsd.Init.ClockPowerSave = SDIO_CLOCK_POWER_SAVE_DISABLE;
  hsd.Init.BusWide = SDIO_BUS_WIDE_1B;
  hsd.Init.HardwareFlowControl = SDIO_HARDWARE_FLOW_CONTROL_DISABLE;
  hsd.Init.ClockDiv = 32;
  /* USER CODE BEGIN SDIO_Init 2 */

  /* USER CODE END SDIO_Init 2 */

}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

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
  * @brief TIM3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM3_Init(void)
{

  /* USER CODE BEGIN TIM3_Init 0 */

  /* USER CODE END TIM3_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};

  /* USER CODE BEGIN TIM3_Init 1 */

  /* USER CODE END TIM3_Init 1 */
  htim3.Instance = TIM3;
  htim3.Init.Prescaler = 16;
  htim3.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim3.Init.Period = 65535;
  htim3.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim3.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim3, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim3) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim3, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  if (HAL_TIM_PWM_ConfigChannel(&htim3, &sConfigOC, TIM_CHANNEL_2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM3_Init 2 */

  /* USER CODE END TIM3_Init 2 */
  HAL_TIM_MspPostInit(&htim3);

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
  * Enable DMA controller clock
  */
static void MX_DMA_Init(void)
{

  /* DMA controller clock enable */
  __HAL_RCC_DMA1_CLK_ENABLE();

  /* DMA interrupt init */
  /* DMA1_Channel3_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel3_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(DMA1_Channel3_IRQn);
  /* DMA1_Channel5_IRQn interrupt configuration */
  HAL_NVIC_SetPriority(DMA1_Channel5_IRQn, 2, 0);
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
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_1, GPIO_PIN_RESET);

  /*Configure GPIO pins : PE5 PE6 */
  GPIO_InitStruct.Pin = GPIO_PIN_5|GPIO_PIN_6;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pin : PC13 */
  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : PC3 PC7 */
  GPIO_InitStruct.Pin = GPIO_PIN_3|GPIO_PIN_7;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : PA0 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : SD_CS_Pin */
  GPIO_InitStruct.Pin = SD_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(SD_CS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : PC4 PC6 */
  GPIO_InitStruct.Pin = GPIO_PIN_4|GPIO_PIN_6;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pin : PB1 */
  GPIO_InitStruct.Pin = GPIO_PIN_1;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : PB14 */
  GPIO_InitStruct.Pin = GPIO_PIN_14;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : PD12 */
  GPIO_InitStruct.Pin = GPIO_PIN_12;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pin : PD3 */
  GPIO_InitStruct.Pin = GPIO_PIN_3;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pin : PB8 */
  GPIO_InitStruct.Pin = GPIO_PIN_8;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : PE1 */
  GPIO_InitStruct.Pin = GPIO_PIN_1;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /* EXTI interrupt init*/
  HAL_NVIC_SetPriority(EXTI0_IRQn, 0, 0);
  HAL_NVIC_EnableIRQ(EXTI0_IRQn);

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
/* USER CODE BEGIN 4 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        if (rx_idx < RX_BUF_SIZE - 1)
        {
            rx_file_buf[rx_idx++] = received_byte;
        }
        last_rx_time = HAL_GetTick();
        HAL_UART_Receive_IT(&huart2, &received_byte, 1);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        __HAL_UART_CLEAR_OREFLAG(huart);
        HAL_UART_Receive_IT(&huart2, &received_byte, 1);
    }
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
