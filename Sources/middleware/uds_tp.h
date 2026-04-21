/* uds_tp.h - ISO 15765-2 传输协议头文件 */
#ifndef UDS_TP_H
#define UDS_TP_H

#include "../common/types.h"

#define UDS_REQ_ID   0x7E0U
#define UDS_RES_ID   0x7E8U

#define UDS_TP_MAX_MSG_LEN  256U

void uds_tp_init(void);
void uds_tp_on_can_rx(const unsigned char *data, unsigned char len);
void uds_tp_process(void);
void uds_tp_send(const uint8 *data, uint16 len);

#endif
