/*
 * i2s.h
 *
 *  Created on: Nov 12, 2026
 *      Author: yiuki
 */

#ifndef INC_I2S_H_
#define INC_I2S_H_

#include "stm32f1xx_hal.h"
#include <math.h>
#include <string.h>


#define AUDIO_BUFFER_SIZE   512      // 256 stereo frames (Left + Right)
#define SAMPLE_RATE         48000U   // 48 kHz
#define AMPLITUDE           8000     // Max 32767 for 16-bit signed
#define LUT_SIZE            256U     // Must be a power of 2

/* Timing Configuration (in stereo audio frames) */
#define NOTE_DURATION_FRAMES  23040U // 480 ms at 48 kHz
#define GAP_DURATION_FRAMES   960U   // 20 ms silence gap at 48 kHz
#define TOTAL_STEP_FRAMES     (NOTE_DURATION_FRAMES + GAP_DURATION_FRAMES) // 24000 frames (500 ms)

#define NUM_NOTES (sizeof(scale_phase_inc) / sizeof(scale_phase_inc[0]))

extern int16_t sine_lut[LUT_SIZE];
extern int16_t audio_buffer[AUDIO_BUFFER_SIZE];
extern uint8_t current_note_idx;
extern uint32_t frame_counter;
extern uint32_t phase_acc;
extern volatile uint32_t active_phase_inc;

#endif /* INC_I2S_H_ */
