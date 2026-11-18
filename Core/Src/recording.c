/*
 * recording.c
 *
 *  Created on: Nov 13, 2026
 *      Author: yiuki
 */

#include "recording.h"

volatile uint32_t datacount=0;
volatile uint32_t targetSize=50;
recording_t recording[MAX_RECORDING_SIZE] = {0};


void recording_append(int freq,int timestamp ) {
	if (datacount < MAX_RECORDING_SIZE)  {
		recording[datacount].timestamp = timestamp;
		recording[datacount].freq = freq;
		datacount += 1;
	}
//	if (datacount+1 >= targetSize) {
//		recording_t temp_array[targetSize*2];
//		for (int i =0; i<datacount;i++) {
//			temp_array[i].timestamp = piano_keys[i].timestamp;
//			temp_array[i].freq = piano_keys[i].freq;
//		}
//		piano_keys[datacount].timestamp = timestamp;
//		piano_keys[datacount].freq = freq;
//	}
//	else {
//		piano_keys[datacount].timestamp = timestamp;
//		piano_keys[datacount].freq = freq;
//	}
//	datacount += 1;
}


void write_to_file_recording(char* name,FIL* myFILE) {
	UINT numberofbytes;
	if (f_open(myFILE, name, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
		for (int i = 0; i < datacount; i++) {
			char buf[32];
			int len = snprintf(buf,sizeof(buf),"%d,%d\n",recording[i].timestamp,recording[i].freq);
			f_write(myFILE, buf, len, &numberofbytes);
		}
	}
	else {
		return;
	}
	f_close(myFILE);
}

int read_file_number(DIR* dir,FILINFO filinfo,char name_list[][32]) {
//	char name_list[16][32];
//	int i = 0;
	FRESULT res = f_opendir(dir, "/");
	int file_number=0;
	if(res==FR_OK) {
		for(;;) {
			res = f_readdir(dir, &filinfo);
			if ((filinfo.fattrib & AM_DIR) || (filinfo.fattrib & AM_HID)) {
				continue;
			}
			if((res==FR_OK)&&(filinfo.fname[0]!= 0)) {
				strncpy(name_list[file_number], filinfo.fname,16-1);
				name_list[file_number][sizeof(filinfo.fname)/sizeof(filinfo.fname[0])] = '\0'; // Guarantee null-termination
				file_number++;				//				file_number++;
			}
			if (res != FR_OK || filinfo.fname[0] == 0) break;
			if (file_number == 4) break;
		}
	}
	f_closedir(dir);
//	sprintf(file_name, "file%d.csv", file_number);
	return file_number;
}

int read_from_file_recording(const char* name, FIL* myFILE, recording_t* out_array) {
    uint32_t count = 0;
    char line[32];

    if (f_open(myFILE, name, FA_READ) == FR_OK) {
        // Read the file one line at a time until EOF or array is full
        while (count < MAX_RECORDING_SIZE && f_gets(line, sizeof(line), myFILE) != NULL) {
            unsigned long ts = 0;
            unsigned long fq = 0;

            if (sscanf(line, "%d,%d", &ts, &fq) == 2) {
                out_array[count].timestamp = (int)ts;
                out_array[count].freq = (int)fq;
                count++;
            }
        }
        f_close(myFILE);
    }

    return count;
}


