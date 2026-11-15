/*
 * recording.h
 *
 *  Created on: Nov 12, 2026
 *      Author: yiuki
 */

#ifndef INC_RECORDING_H_
#define INC_RECORDING_H_

#include "fatfs.h"
#define MAX_RECORDING_SIZE 3000

typedef struct{
	int timestamp;
	int freq;
} recording_t ;


extern volatile uint32_t datacount;
extern volatile uint32_t targetSize;
extern recording_t recording[MAX_RECORDING_SIZE];


#endif /* INC_RECORDING_H_ */
