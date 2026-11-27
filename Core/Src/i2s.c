/*
 * i2s.c
 *
 *  Created on: Nov 12, 2026
 *      Author: yiuki
 */
#include "i2s.h"


int16_t  sine_lut[LUT_SIZE];
int16_t  audio_buffer[AUDIO_BUFFER_SIZE];
uint8_t  current_note_idx = 0;
uint32_t frame_counter    = 0;
uint32_t phase_acc        = 0; // 16.16 fixed-point phase accumulator
volatile uint32_t active_phase_inc = 0; // 0 = Silence; >0 = Playing Note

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

typedef struct{
	char* key;
	int freq;
} KeyMap_t ;

//262, 294, 330, 349, 392, 440, 493,
const KeyMap_t piano_keys[] = {
    {"REST", 0},
	{"C2",65},
	{"D2",73},
	{"E2",82},
	{"F2",87},
	{"G2",98},
	{"A2",110},
	{"B2",123},
    {"C3",  131},
    {"C3S", 139},
    {"D3",  147},
    {"D3S", 156},
    {"E3",  165},
    {"F3",  175},
    {"F3S", 185},
    {"G3",  196},
    {"G3S", 208},
    {"A3",  220},
    {"A3S", 233},
    {"B3",  247},

    // Octave 4 (Middle C = C4)
    {"C4",  262},
    {"C4S", 277},
    {"D4",  294},
    {"D4S", 311},
    {"E4",  330},
    {"F4",  349},
    {"F4S", 370},
    {"G4",  392},
    {"G4S", 415},
    {"A4",  440},
    {"A4S", 466},
    {"B4",  494},

    {"C5",  523},
    {"C5S", 554},
    {"D5",  587},
    {"D5S", 622},
    {"E5",  659},
    {"F5",  698},
    {"F5S", 740},
    {"G5",  784},
    {"G5S", 831},
    {"A5",  880},
    {"A5S", 932},
    {"B5",  988},

    {"C6",  1047},
	{"C6S", 1109},
	{"D6",  1175},
	{"D6S", 1245},
	{"E6",  1319},
	{"F6",  1397},
	{"F6S", 1480},
	{"G6",  1568},
	{"G6S", 1661},
	{"A6",  1760},
	{"A6S", 1865},
	{"B6",  1976},

	{"C7",  2093},
	{"C7S", 2217},
	{"D7",  2349},
	{"D7S", 2489},
	{"E7",  2637},
	{"F7",  2794},
	{"F7S", 2960},
	{"G7",  3136},
	{"G7S", 3322},
	{"A7",  3520},
	{"A7S", 3729},
	{"B7",  3951},
};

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

// Runs inside DMA ISR using pure integer operations (takes < 30 microseconds!)
void Fill_Audio_Buffer(int16_t *buf, uint16_t num_elements) {
    uint32_t current_inc = active_phase_inc; // Snapshot volatile value

    for (uint16_t i = 0; i < num_elements; i += 2) {
        int16_t sample = 0;

        if (current_inc > 0) {
            uint8_t lut_idx = (uint8_t)((phase_acc >> 16) & (LUT_SIZE - 1));
            sample = sine_lut[lut_idx];
            phase_acc += current_inc;
        } else {
            sample    = 0; // Button released -> output silence
            phase_acc = 0; // Reset phase to avoid clicks on next press
        }

        buf[i]     = sample; // Left Channel
        buf[i + 1] = sample; // Right Channel
    }
}

void Init_Sine_LUT(void) {
    for (uint16_t i = 0; i < LUT_SIZE; i++) {
        sine_lut[i] = (int16_t)(AMPLITUDE * sinf((2.0f * 3.14159265f * (float)i) / (float)LUT_SIZE));
    }
}

void Set_I2S_Frequency(uint32_t freq_hz) {
    if (freq_hz == 0) {
        active_phase_inc = 0;
    } else {
        // Convert Hz to 16.16 fixed-point phase increment: (freq * 256 * 65536) / 48000
        active_phase_inc = (uint32_t)(((uint64_t)freq_hz * LUT_SIZE * 65536ULL) / SAMPLE_RATE);
    }
}

uint16_t read_and_write(char* label) {
	uint16_t target_freq =0;
	for (int i=0; i< sizeof(piano_keys)/sizeof(piano_keys[0]); i++) {
		if (strcmp(piano_keys[i].key,label) == 0) {
			target_freq = piano_keys[i].freq;
			break;
		}
	}
	return target_freq;
}

const char* freq_to_label(uint16_t target_freq) {
    for (int i = 0; i < sizeof(piano_keys) / sizeof(piano_keys[0]); i++) {
        if (piano_keys[i].freq >= target_freq) {
            return piano_keys[i].key;
        }
    }
    return "NONE"; // or return NULL;
}

