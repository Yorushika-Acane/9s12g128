#ifndef HW_CAN_H
#define HW_CAN_H

#define CAN_DATA_LEN_MAX 8

void can_init(void);
unsigned char can_send_frame(unsigned int id, const unsigned char *data, unsigned char len);
unsigned char can_receive_frame(unsigned int *id, unsigned char *data, unsigned char *len);

#endif
