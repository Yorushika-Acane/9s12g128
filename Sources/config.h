#ifndef CONFIG_H
#define CONFIG_H

/************************************************
 * 时钟配置
 ************************************************/
#define F_OSC       8000000U     /* 外部晶振 8MHz */
#define F_BUS       24000000U    /* 目标总线时钟 24MHz */

//#define CFG_CPMUSYNR      0x03
#define CFG_CPMUSYNR      0x05
#define CFG_CPMUREFDIV    0x01
#define CFG_CPMUPOSTDIV   0x00

/************************************************
 * CAN 配置
 ************************************************/
#define CAN_BAUDRATE_500K

#ifdef CAN_BAUDRATE_500K
//#define CFG_CANBTR0       0x00
#define CFG_CANBTR0       0x02
#define CFG_CANBTR1       0x1C
#endif

/************************************************
 * 引脚配置
 ************************************************/
/* CAN 收发器 STB 引脚: PP0 */
#define CAN_STB_DDR       DDRP
#define CAN_STB_PORT      PTP
#define CAN_STB_PIN       0x01

/* CAN 引脚 PM0(RX), PM1(TX) */
#define CAN_RX_DDR        DDRM
#define CAN_RX_PIN        0x01
#define CAN_TX_DDR        DDRM
#define CAN_TX_PIN        0x02

/************************************************
 * UDS 配置 (定义在 uds_tp.h 中)
 ************************************************/

#endif
