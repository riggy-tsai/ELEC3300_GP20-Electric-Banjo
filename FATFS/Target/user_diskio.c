/* USER CODE BEGIN Header */
#include <string.h>
#include "ff_gen_drv.h"
#include "main.h"
/* USER CODE END Header */

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/
/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
extern SPI_HandleTypeDef hspi1; // <-- Change if using hspi2 / hspi3
#define SD_SPI &hspi1

static volatile DSTATUS Stat = STA_NOINIT;
static uint8_t CardType;

#define CS_LOW()  HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_RESET)
#define CS_HIGH() HAL_GPIO_WritePin(SD_CS_GPIO_Port, SD_CS_Pin, GPIO_PIN_SET)

static uint8_t SPI_TxRx(uint8_t data) {
    uint8_t rx = 0xFF;
    HAL_SPI_TransmitReceive(SD_SPI, &data, &rx, 1, 100);
    return rx;
}

static uint8_t SD_WaitReady(void) {
    uint32_t t0 = HAL_GetTick();
    uint8_t res;
    do {
        res = SPI_TxRx(0xFF);
    } while ((res != 0xFF) && ((HAL_GetTick() - t0) < 500));
    return res;
}

static uint8_t SD_SendCmd(uint8_t cmd, uint32_t arg) {
    uint8_t res, n;
    if (cmd & 0x80) { // ACMD<n> is CMD55 + CMD<n>
        cmd &= 0x7F;
        res = SD_SendCmd(55, 0);
        if (res > 1) return res;
    }
    CS_HIGH(); SPI_TxRx(0xFF);
    CS_LOW();  SPI_TxRx(0xFF);
    if (SD_WaitReady() != 0xFF) return 0xFF;

    SPI_TxRx(0x40 | cmd);
    SPI_TxRx((uint8_t)(arg >> 24));
    SPI_TxRx((uint8_t)(arg >> 16));
    SPI_TxRx((uint8_t)(arg >> 8));
    SPI_TxRx((uint8_t)arg);

    uint8_t crc = 0x01;
    if (cmd == 0) crc = 0x95; // Valid CRC for CMD0
    if (cmd == 8) crc = 0x87; // Valid CRC for CMD8(0x1AA)
    SPI_TxRx(crc);

    if (cmd == 12) SPI_TxRx(0xFF); // Skip stuff byte on stop read
    n = 10;
    do {
        res = SPI_TxRx(0xFF);
    } while ((res & 0x80) && --n);
    return res;
}
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
DSTATUS USER_initialize (BYTE pdrv);
DSTATUS USER_status (BYTE pdrv);
DRESULT USER_read (BYTE pdrv, BYTE *buff, DWORD sector, UINT count);
#if _USE_WRITE == 1
  DRESULT USER_write (BYTE pdrv, const BYTE *buff, DWORD sector, UINT count);
#endif /* _USE_WRITE == 1 */
#if _USE_IOCTL == 1
  DRESULT USER_ioctl (BYTE pdrv, BYTE cmd, void *buff);
#endif /* _USE_IOCTL == 1 */

Diskio_drvTypeDef  USER_Driver =
{
  USER_initialize,
  USER_status,
  USER_read,
#if  _USE_WRITE
  USER_write,
#endif  /* _USE_WRITE == 1 */
#if  _USE_IOCTL == 1
  USER_ioctl,
#endif /* _USE_IOCTL == 1 */
};

volatile uint8_t debug_cmd0 = 0xAA;
volatile uint8_t debug_miso_idle = 0xAA;

DSTATUS USER_initialize (BYTE pdrv)
{
  /* USER CODE BEGIN INIT */
	if (pdrv) return STA_NOINIT;
	    CS_HIGH();
	    for (int i = 0; i < 10; i++) SPI_TxRx(0xFF); // 80 dummy clocks

	    debug_miso_idle = SPI_TxRx(0xFF); // Check idle state of MISO
	    debug_cmd0 = SD_SendCmd(0, 0);    // Capture CMD0 reply

	    uint8_t ty = 0, ocr[4];
	    if (debug_cmd0 == 1) { // Enter Idle state
        uint32_t t0 = HAL_GetTick();
        if (SD_SendCmd(8, 0x1AA) == 1) { // SDv2
            for (int i = 0; i < 4; i++) ocr[i] = SPI_TxRx(0xFF);
            if (ocr[2] == 0x01 && ocr[3] == 0xAA) {
                while ((HAL_GetTick() - t0) < 1000 && SD_SendCmd(0x80 | 41, 1UL << 30));
                if ((HAL_GetTick() - t0) < 1000 && SD_SendCmd(58, 0) == 0) {
                    for (int i = 0; i < 4; i++) ocr[i] = SPI_TxRx(0xFF);
                    ty = (ocr[0] & 0x40) ? 0x0C : 0x04; // 0x08 = Block addressed
                }
            }
        } else { // SDv1 or MMC
            while ((HAL_GetTick() - t0) < 1000 && SD_SendCmd(0x80 | 41, 0));
            if ((HAL_GetTick() - t0) < 1000 && SD_SendCmd(16, 512) == 0) ty = 0x02;
        }
    }
    CardType = ty;
    CS_HIGH(); SPI_TxRx(0xFF);
    Stat = ty ? 0 : STA_NOINIT;
    return Stat;
  /* USER CODE END INIT */
}

uint8_t return_debug_miso_idle() {
	return debug_miso_idle;
}

uint8_t return_debug_cmd0() {
	return debug_cmd0;
}

DSTATUS USER_status (BYTE pdrv)
{
  /* USER CODE BEGIN STATUS */
    return pdrv ? STA_NOINIT : Stat;
  /* USER CODE END STATUS */
}

DRESULT USER_read (BYTE pdrv, BYTE *buff, DWORD sector, UINT count)
{
  /* USER CODE BEGIN READ */
    if (pdrv || !count) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;
    if (!(CardType & 0x08)) sector *= 512;

    if (count == 1 && SD_SendCmd(17, sector) == 0) {
        uint32_t t0 = HAL_GetTick();
        uint8_t token;
        do { token = SPI_TxRx(0xFF); } while (token == 0xFF && (HAL_GetTick() - t0) < 200);
        if (token == 0xFE) {
            for (UINT i = 0; i < 512; i++) *buff++ = SPI_TxRx(0xFF);
            SPI_TxRx(0xFF); SPI_TxRx(0xFF); // Discard CRC
            count = 0;
        }
    }
    CS_HIGH(); SPI_TxRx(0xFF);
    return count ? RES_ERROR : RES_OK;
  /* USER CODE END READ */
}

#if _USE_WRITE == 1
DRESULT USER_write (BYTE pdrv, const BYTE *buff, DWORD sector, UINT count)
{
  /* USER CODE BEGIN WRITE */
    if (pdrv || !count) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;
    if (!(CardType & 0x08)) sector *= 512;

    if (count == 1 && SD_SendCmd(24, sector) == 0) {
        if (SD_WaitReady() == 0xFF) {
            SPI_TxRx(0xFE); // Data token
            HAL_SPI_Transmit(SD_SPI, (uint8_t*)buff, 512, 500);
            SPI_TxRx(0xFF); SPI_TxRx(0xFF); // Dummy CRC
            if ((SPI_TxRx(0xFF) & 0x1F) == 0x05 && SD_WaitReady() == 0xFF) {
                count = 0;
            }
        }
    }
    CS_HIGH(); SPI_TxRx(0xFF);
    return count ? RES_ERROR : RES_OK;
  /* USER CODE END WRITE */
}
#endif /* _USE_WRITE == 1 */

#if _USE_IOCTL == 1
DRESULT USER_ioctl (BYTE pdrv, BYTE cmd, void *buff)
{
  /* USER CODE BEGIN IOCTL */
    if (pdrv) return RES_PARERR;
    if (Stat & STA_NOINIT) return RES_NOTRDY;
    DRESULT res = RES_ERROR;
    if (cmd == CTRL_SYNC) {
        CS_LOW();
        if (SD_WaitReady() == 0xFF) res = RES_OK;
        CS_HIGH(); SPI_TxRx(0xFF);
    } else if (cmd == GET_SECTOR_SIZE) {
        *(WORD*)buff = 512;
        res = RES_OK;
    } else if (cmd == GET_BLOCK_SIZE) {
        *(DWORD*)buff = 1;
        res = RES_OK;
    }
    return res;
  /* USER CODE END IOCTL */
}
#endif /* _USE_IOCTL == 1 */
