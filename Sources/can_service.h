#ifndef CAN_SERVICE_H
#define CAN_SERVICE_H

void CAN_Init(void);
unsigned char CAN_Send(unsigned int id, unsigned char *data, unsigned char len);
unsigned char CAN_Receive(unsigned int *id, unsigned char *data, unsigned char *len);

#endif