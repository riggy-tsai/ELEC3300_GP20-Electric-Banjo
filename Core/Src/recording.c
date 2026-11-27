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


int write_to_file_recording(const char *name, FIL *myFILE) {
    if (!name || !myFILE) return 1;

    UINT numberofbytes = 0;

//    FRESULT res = f_open(myFILE, name, FA_WRITE | FA_CREATE_ALWAYS);
    if (f_open(myFILE, name, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        return 12;
    }

    char buf[32];
    int err = 0;

    for (int i = 0; i < datacount; i++) {
        int len = snprintf(buf, sizeof(buf), "%d,%d\n",
                           recording[i].timestamp, recording[i].freq);

        if (len < 0 || len >= (int)sizeof(buf)) {
            err = 2;
            break;
        }

        if (f_write(myFILE, buf, (UINT)len, &numberofbytes) != FR_OK ||
            numberofbytes != (UINT)len) {
            err = 3;
            break;
        }
    }
    FRESULT res = f_close(myFILE);
    if (res != FR_OK) {
        err = res;
    }

    return err;
}

int read_file_number(DIR *dir, FILINFO *filinfo, char name_list[][16], int max_files)
{
	memset(dir, 0, sizeof(DIR));
	memset(filinfo, 0, sizeof(FILINFO));
    FRESULT res = f_opendir(dir, "/");
    int file_number = 1;

    if (res == FR_OK)
    {
        for (;;)
        {
            res = f_readdir(dir, filinfo);

            /* 1. ALWAYS check for error or end-of-directory first */
            if (res != FR_OK || filinfo->fname[0] == 0)
            {
                break;
            }
            if (filinfo->fname[0] == 0) break;
            if (filinfo->fattrib & (AM_DIR | AM_HID | AM_SYS)) continue; // Skip folders & Windows system files
            /* 2. Skip directories and hidden/system files */
            if ((filinfo->fattrib & AM_DIR) || (filinfo->fattrib & AM_HID) || (filinfo->fattrib & AM_SYS))
            {
                continue;
            }

            /* 3. Safely copy filename into the 32-byte slot */
            int character_len = strlen(filinfo->fname);
            if (filinfo->fname[character_len-1]=='t' && filinfo->fname[character_len-2]=='x') {
            	strncpy(name_list[file_number], filinfo->fname, 31);
                name_list[file_number][31] = '\0';
                file_number++;
            }

            if (file_number >= max_files)
            {
                break;
            }
        }
        f_closedir(dir);
    }
    else {
    	return res;
    }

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
    else {
    	count = 0;
    }

    return count;
}


