/* uds_core.h - UDS诊断核心头文件 */
#ifndef UDS_CORE_H
#define UDS_CORE_H

#include "../common/types.h"

void uds_init(void);
void uds_process(void);
void uds_on_request(const uint8 *data, uint16 len);

#endif
