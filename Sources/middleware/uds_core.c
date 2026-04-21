/* uds_core.c - UDS诊断协议核心实现 */
#include "uds_core.h"
#include "uds_tp.h"
#include "../hal/hw_timer.h"
#include "../derivative.h"

/* ===== UDS服务ID ===== */
#define SID_SESSION_CTRL    0x10U
#define SID_ECU_RESET       0x11U
#define SID_CLEAR_DTC       0x14U
#define SID_READ_DTC        0x19U
#define SID_READ_DID        0x22U
#define SID_SECURITY        0x27U
#define SID_WRITE_DID       0x2EU
#define SID_ROUTINE_CTRL    0x31U
#define SID_REQ_DOWNLOAD    0x34U
#define SID_TRANSFER_DATA   0x36U
#define SID_REQ_TRANSFER_EXIT 0x37U

/* ===== NRC (否定响应码) ===== */
#define NRC_GR              0x10U   /* 一般拒绝 */
#define NRC_SNS             0x11U   /* 服务不支持 */
#define NRC_SFNS            0x12U   /* 子功能不支持 */
#define NRC_IMLOIF          0x13U   /* 报文长度错误 */
#define NRC_RTL             0x22U   /* 条件不满足 */
#define NRC_CNC             0x24U   /* 请求序列错误 */
#define NRC_RSE             0x25U   /* 子网不支持 */
#define NRC_ROOR            0x31U   /* 超出范围 */
#define NRC_SAD             0x33U   /* 安全访问被拒绝 */
#define NRC_IK              0x35U   /* 密钥无效 */
#define NRC_ENOA            0x36U   /* 超过尝试次数 */
#define NRC_GPF             0x72U   /* 一般编程失败 */
#define NRC_WBSC            0x73U   /* 块序列号错误 */
#define NRC_RCRRP           0x78U   /* 请求正确响应待发 */

/* ===== 会话类型 ===== */
#define SESSION_DEFAULT     0x01U
#define SESSION_PROGRAMMING 0x02U
#define SESSION_EXTENDED    0x03U

/* ===== S3超时 (ms) ===== */
#define S3_TIMEOUT          5000U

/* ===== 安全访问 ===== */
#define SEC_LEVEL_LOCKED    0x00U
#define SEC_LEVEL_1         0x01U
#define MAX_SEC_ATTEMPTS    3U
#define SEC_DELAY_MS        10000U

/* ===== DTC ===== */
#define DTC_MAX_COUNT       20U
#define DTC_STATUS_ALL      0xFFU

/* ===== 下载状态 ===== */
#define DL_IDLE             0U
#define DL_ACTIVE           1U

/* ===== DID定义 ===== */
#define DID_VIN             0xF180U
#define DID_HW_VERSION      0xF190U
#define DID_SW_VERSION      0xF191U
#define DID_SERIAL          0xF193U
#define DID_FINGERPRINT     0xF198U

/* ===== 私有变量 ===== */
static uint8  session;
static unsigned long s3_timer;
static uint8  sec_level;
static uint8  sec_seed[2];
static uint8  sec_seed_valid;
static uint8  sec_attempt_cnt;
static unsigned long sec_delay_timer;

static uint8  dtc_count;
static uint8  dtc_list[DTC_MAX_COUNT][3];

static uint8  dl_state;
static uint8  dl_block_seq;
static uint32 dl_address;
static uint32 dl_size;
static uint32 dl_received;
static uint8  dl_buf[255];

/* ===== 私有函数声明 ===== */
static void send_nrc(uint8 sid, uint8 nrc);
static uint8 check_session(uint8 sid);
static uint8 check_security(uint8 sid);
static void reset_session(void);

static void svc_session_ctrl(const uint8 *req, uint16 req_len);
static void svc_ecu_reset(const uint8 *req, uint16 req_len);
static void svc_clear_dtc(const uint8 *req, uint16 req_len);
static void svc_read_dtc(const uint8 *req, uint16 req_len);
static void svc_read_did(const uint8 *req, uint16 req_len);
static void svc_security(const uint8 *req, uint16 req_len);
static void svc_write_did(const uint8 *req, uint16 req_len);
static void svc_routine_ctrl(const uint8 *req, uint16 req_len);
static void svc_req_download(const uint8 *req, uint16 req_len);
static void svc_transfer_data(const uint8 *req, uint16 req_len);
static void svc_req_transfer_exit(const uint8 *req, uint16 req_len);

static uint16 did_read(uint16 did, uint8 *buf);
static uint8  did_write(uint16 did, const uint8 *data, uint16 len);
static void   sec_generate_seed(uint8 *seed);
static uint8  sec_verify_key(const uint8 *seed, const uint8 *key);
static uint8  dtc_add(uint8 high, uint8 low, uint8 status);
static void   dtc_clear(uint8 group_high, uint8 group_mid, uint8 group_low);

/* ===== 初始化 ===== */
void uds_init(void)
{
    session = SESSION_DEFAULT;
    s3_timer = timer_get_ms();
    sec_level = SEC_LEVEL_LOCKED;
    sec_seed_valid = 0;
    sec_attempt_cnt = 0;
    sec_delay_timer = 0;
    dtc_count = 0;
    dl_state = DL_IDLE;
}

/* ===== 主循环处理 ===== */
void uds_process(void)
{
    unsigned long now = timer_get_ms();

    /* S3会话超时: 非默认会话超时后回到默认会话 */
    if (session != SESSION_DEFAULT)
    {
        if ((now - s3_timer) > S3_TIMEOUT)
        {
            reset_session();
        }
    }

    /* 安全访问延迟惩罚 */
    if (sec_delay_timer > 0 && (now - sec_delay_timer) > SEC_DELAY_MS)
    {
        sec_delay_timer = 0;
        sec_attempt_cnt = 0;
    }
}

/* ===== 请求入口 ===== */
void uds_on_request(const uint8 *data, uint16 len)
{
    uint8 sid;

    if (len < 1)
    {
        return;
    }

    sid = data[0];

    /* 刷新S3定时器 */
    if (session != SESSION_DEFAULT)
    {
        s3_timer = timer_get_ms();
    }

    /* 检查会话是否允许该服务 */
    if (check_session(sid) == 0)
    {
        send_nrc(sid, NRC_SNS);
        return;
    }

    /* 检查安全级别是否允许该服务 */
    if (check_security(sid) == 0)
    {
        send_nrc(sid, NRC_SAD);
        return;
    }

    switch (sid)
    {
    case SID_SESSION_CTRL:
        svc_session_ctrl(data, len);
        break;
    case SID_ECU_RESET:
        svc_ecu_reset(data, len);
        break;
    case SID_CLEAR_DTC:
        svc_clear_dtc(data, len);
        break;
    case SID_READ_DTC:
        svc_read_dtc(data, len);
        break;
    case SID_READ_DID:
        svc_read_did(data, len);
        break;
    case SID_SECURITY:
        svc_security(data, len);
        break;
    case SID_WRITE_DID:
        svc_write_did(data, len);
        break;
    case SID_ROUTINE_CTRL:
        svc_routine_ctrl(data, len);
        break;
    case SID_REQ_DOWNLOAD:
        svc_req_download(data, len);
        break;
    case SID_TRANSFER_DATA:
        svc_transfer_data(data, len);
        break;
    case SID_REQ_TRANSFER_EXIT:
        svc_req_transfer_exit(data, len);
        break;
    default:
        send_nrc(sid, NRC_SNS);
        break;
    }
}

/* ===== 发送否定响应 =====
 * 格式: 7F [NRC拒绝原因] FF FF FF FF FF
 * 共7字节UDS载荷, SF帧: 07 7F [NRC] FF FF FF FF FF
 */
static void send_nrc(uint8 sid, uint8 nrc)
{
    uint8 resp[7];
    (void)sid;     /* 不再携带SID, 仅保留参数避免改动调用点 */
    resp[0] = 0x7FU;
    resp[1] = nrc;
    resp[2] = 0xFFU;
    resp[3] = 0xFFU;
    resp[4] = 0xFFU;
    resp[5] = 0xFFU;
    resp[6] = 0xFFU;
    uds_tp_send(resp, 7);
}

/* ===== 会话检查 ===== */
static uint8 check_session(uint8 sid)
{
    switch (sid)
    {
    case SID_SESSION_CTRL:
    case SID_ECU_RESET:
    case SID_READ_DTC:
    case SID_READ_DID:
    case SID_SECURITY:
        return 1;
    case SID_CLEAR_DTC:
    case SID_WRITE_DID:
    case SID_ROUTINE_CTRL:
        return (session != SESSION_DEFAULT) ? 1 : 0;
    case SID_REQ_DOWNLOAD:
    case SID_TRANSFER_DATA:
    case SID_REQ_TRANSFER_EXIT:
        return (session == SESSION_PROGRAMMING) ? 1 : 0;
    default:
        return 0;
    }
}

/* ===== 安全检查 ===== */
static uint8 check_security(uint8 sid)
{
    switch (sid)
    {
    case SID_WRITE_DID:
    case SID_REQ_DOWNLOAD:
        return (sec_level >= SEC_LEVEL_1) ? 1 : 0;
    case SID_ROUTINE_CTRL:
        return (sec_level >= SEC_LEVEL_1) ? 1 : 0;
    default:
        return 1;
    }
}

/* ===== 重置会话 ===== */
static void reset_session(void)
{
    session = SESSION_DEFAULT;
    sec_level = SEC_LEVEL_LOCKED;
    sec_seed_valid = 0;
    dl_state = DL_IDLE;
}

/* ===================================================================
 * 服务0x10 - 诊断会话控制
 * =================================================================== */
static void svc_session_ctrl(const uint8 *req, uint16 req_len)
{
    uint8 sub;
    uint8 resp[6];
    uint16 p2;
    uint16 p2_star;

    if (req_len < 2)
    {
        send_nrc(SID_SESSION_CTRL, NRC_IMLOIF);
        return;
    }

    sub = req[1] & 0x7FU;

    switch (sub)
    {
    case SESSION_DEFAULT:
    case SESSION_PROGRAMMING:
    case SESSION_EXTENDED:
        break;
    default:
        send_nrc(SID_SESSION_CTRL, NRC_SFNS);
        return;
    }

    session = sub;

    if (session == SESSION_DEFAULT)
    {
        sec_level = SEC_LEVEL_LOCKED;
        sec_seed_valid = 0;
        dl_state = DL_IDLE;
    }
    s3_timer = timer_get_ms();

    p2 = 50;      /* P2 = 50ms */
    p2_star = 5000; /* P2* = 5000ms */

    resp[0] = SID_SESSION_CTRL + 0x40U;
    resp[1] = sub;
    resp[2] = (uint8)(p2 >> 8);
    resp[3] = (uint8)(p2 & 0xFFU);
    resp[4] = (uint8)(p2_star >> 8);
    resp[5] = (uint8)(p2_star & 0xFFU);

    if ((req[1] & 0x80U) == 0)
    {
        uds_tp_send(resp, 6);
    }
}

/* ===================================================================
 * 服务0x11 - ECU复位
 * =================================================================== */
static void svc_ecu_reset(const uint8 *req, uint16 req_len)
{
    uint8 sub;
    uint8 resp[2];

    if (req_len < 2)
    {
        send_nrc(SID_ECU_RESET, NRC_IMLOIF);
        return;
    }

    sub = req[1] & 0x7FU;

    switch (sub)
    {
    case 0x01:  /* 硬复位 */
    case 0x02:  /* KeyOffOn复位 */
    case 0x03:  /* 软复位 */
        break;
    default:
        send_nrc(SID_ECU_RESET, NRC_SFNS);
        return;
    }

    resp[0] = SID_ECU_RESET + 0x40U;
    resp[1] = sub;

    if ((req[1] & 0x80U) == 0)
    {
        uds_tp_send(resp, 2);
    }

    /* 复位执行: 在响应发送后进行 */
    if (sub == 0x01 || sub == 0x02)
    {
        /* 硬复位/KeyOffOn: 通过COP看门狗触发复位 */
        CPMUCOP = 0x00;
        for (;;) {}
    }
}

/* ===================================================================
 * 服务0x14 - 清除诊断信息
 * =================================================================== */
static void svc_clear_dtc(const uint8 *req, uint16 req_len)
{
    uint8 resp[1];

    if (req_len < 4)
    {
        send_nrc(SID_CLEAR_DTC, NRC_IMLOIF);
        return;
    }

    dtc_clear(req[1], req[2], req[3]);

    resp[0] = SID_CLEAR_DTC + 0x40U;
    uds_tp_send(resp, 1);
}

/* ===================================================================
 * 服务0x19 - 读取故障码信息
 * =================================================================== */
static void svc_read_dtc(const uint8 *req, uint16 req_len)
{
    uint8 sub;
    static uint8 resp[UDS_TP_MAX_MSG_LEN];
    uint16 resp_len;
    uint8 i;
    uint8 status_mask;
    uint16 dtc_match;

    if (req_len < 2)
    {
        send_nrc(SID_READ_DTC, NRC_IMLOIF);
        return;
    }

    sub = req[1] & 0x7FU;

    switch (sub)
    {
    case 0x01:  /* 报告DTC数量 */
        if (req_len < 3)
        {
            send_nrc(SID_READ_DTC, NRC_IMLOIF);
            return;
        }
        status_mask = req[2];
        dtc_match = 0;
        for (i = 0; i < dtc_count; i++)
        {
            if ((dtc_list[i][2] & status_mask) != 0)
            {
                dtc_match++;
            }
        }
        resp[0] = SID_READ_DTC + 0x40U;
        resp[1] = sub;
        resp[2] = DTC_STATUS_ALL;
        resp[3] = 0x01;
        resp[4] = (uint8)(dtc_match >> 8);
        resp[5] = (uint8)(dtc_match & 0xFFU);
        resp_len = 6;
        break;

    case 0x02:  /* 报告DTC按状态掩码 */
        if (req_len < 3)
        {
            send_nrc(SID_READ_DTC, NRC_IMLOIF);
            return;
        }
        status_mask = req[2];
        resp[0] = SID_READ_DTC + 0x40U;
        resp[1] = sub;
        resp[2] = DTC_STATUS_ALL;
        resp_len = 3;
        for (i = 0; i < dtc_count; i++)
        {
            if ((dtc_list[i][2] & status_mask) != 0)
            {
                if (resp_len + 3 > UDS_TP_MAX_MSG_LEN)
                {
                    break;
                }
                resp[resp_len++] = dtc_list[i][0];
                resp[resp_len++] = dtc_list[i][1];
                resp[resp_len++] = dtc_list[i][2];
            }
        }
        break;

    case 0x04:
    case 0x06:
    default:
        send_nrc(SID_READ_DTC, NRC_SFNS);
        return;
    }

    if ((req[1] & 0x80U) == 0)
    {
        uds_tp_send(resp, resp_len);
    }
}

/* ===================================================================
 * 服务0x22 - 读取数据标识符
 * =================================================================== */
static void svc_read_did(const uint8 *req, uint16 req_len)
{
    uint16 did;
    static uint8 resp[UDS_TP_MAX_MSG_LEN];
    uint16 resp_len;
    uint16 data_len;

    if (req_len < 3)
    {
        send_nrc(SID_READ_DID, NRC_IMLOIF);
        return;
    }

    did = ((uint16)req[1] << 8) | (uint16)req[2];

    data_len = did_read(did, &resp[3]);
    if (data_len == 0)
    {
        send_nrc(SID_READ_DID, NRC_ROOR);
        return;
    }

    resp[0] = SID_READ_DID + 0x40U;
    resp[1] = (uint8)(did >> 8);
    resp[2] = (uint8)(did & 0xFFU);
    resp_len = 3 + data_len;

    uds_tp_send(resp, resp_len);
}

/* ===================================================================
 * 服务0x27 - 安全访问
 * =================================================================== */
static void svc_security(const uint8 *req, uint16 req_len)
{
    uint8 sub;
    uint8 resp[4];
    uint16 resp_len;

    if (req_len < 2)
    {
        send_nrc(SID_SECURITY, NRC_IMLOIF);
        return;
    }

    sub = req[1] & 0x7FU;

    /* 延迟惩罚期间拒绝 */
    if (sec_delay_timer > 0)
    {
        send_nrc(SID_SECURITY, NRC_ENOA);
        return;
    }

    if ((sub & 0x01U) == 0x01U)
    {
        /* 请求种子 (奇数子功能) */
        if (req_len < 2)
        {
            send_nrc(SID_SECURITY, NRC_IMLOIF);
            return;
        }
        /* 已解锁则返回0x00,0x00 */
        if (sec_level >= SEC_LEVEL_1)
        {
            resp[0] = SID_SECURITY + 0x40U;
            resp[1] = sub;
            resp[2] = 0x00;
            resp[3] = 0x00;
            resp_len = 4;
        }
        else
        {
            sec_generate_seed(sec_seed);
            sec_seed_valid = 1;
            resp[0] = SID_SECURITY + 0x40U;
            resp[1] = sub;
            resp[2] = sec_seed[0];
            resp[3] = sec_seed[1];
            resp_len = 4;
        }
    }
    else if ((sub & 0x01U) == 0x00U && sub > 0)
    {
        /* 发送密钥 (偶数子功能) */
        if (req_len < 4)
        {
            send_nrc(SID_SECURITY, NRC_IMLOIF);
            return;
        }
        if (!sec_seed_valid)
        {
            send_nrc(SID_SECURITY, NRC_RSE);
            return;
        }
        sec_seed_valid = 0;

        if (sec_verify_key(sec_seed, &req[2]))
        {
            sec_level = SEC_LEVEL_1;
            sec_attempt_cnt = 0;
            resp[0] = SID_SECURITY + 0x40U;
            resp[1] = sub;
            resp_len = 2;
        }
        else
        {
            sec_attempt_cnt++;
            if (sec_attempt_cnt >= MAX_SEC_ATTEMPTS)
            {
                sec_delay_timer = timer_get_ms();
            }
            send_nrc(SID_SECURITY, NRC_IK);
            return;
        }
    }
    else
    {
        send_nrc(SID_SECURITY, NRC_SFNS);
        return;
    }

    if ((req[1] & 0x80U) == 0)
    {
        uds_tp_send(resp, resp_len);
    }
}

/* ===================================================================
 * 服务0x2E - 写入数据标识符
 * =================================================================== */
static void svc_write_did(const uint8 *req, uint16 req_len)
{
    uint16 did;
    uint8 resp[3];

    if (req_len < 4)
    {
        send_nrc(SID_WRITE_DID, NRC_IMLOIF);
        return;
    }

    did = ((uint16)req[1] << 8) | (uint16)req[2];

    if (did_write(did, &req[3], req_len - 3) == 0)
    {
        send_nrc(SID_WRITE_DID, NRC_ROOR);
        return;
    }

    resp[0] = SID_WRITE_DID + 0x40U;
    resp[1] = (uint8)(did >> 8);
    resp[2] = (uint8)(did & 0xFFU);
    uds_tp_send(resp, 3);
}

/* ===================================================================
 * 服务0x31 - 例程控制
 * =================================================================== */
static void svc_routine_ctrl(const uint8 *req, uint16 req_len)
{
    uint8 sub;
    uint16 routine_id;
    uint8 resp[4];

    if (req_len < 4)
    {
        send_nrc(SID_ROUTINE_CTRL, NRC_IMLOIF);
        return;
    }

    sub = req[1] & 0x7FU;
    routine_id = ((uint16)req[2] << 8) | (uint16)req[3];

    switch (routine_id)
    {
    case 0x0200:  /* 擦除存储器 */
        if (sub != 0x01)
        {
            send_nrc(SID_ROUTINE_CTRL, NRC_SFNS);
            return;
        }
        break;
    case 0x0201:  /* 检查编程依赖 */
        if (sub != 0x01)
        {
            send_nrc(SID_ROUTINE_CTRL, NRC_SFNS);
            return;
        }
        break;
    default:
        send_nrc(SID_ROUTINE_CTRL, NRC_ROOR);
        return;
    }

    resp[0] = SID_ROUTINE_CTRL + 0x40U;
    resp[1] = sub;
    resp[2] = (uint8)(routine_id >> 8);
    resp[3] = (uint8)(routine_id & 0xFFU);

    if ((req[1] & 0x80U) == 0)
    {
        uds_tp_send(resp, 4);
    }
}

/* ===================================================================
 * 服务0x34 - 请求下载
 * =================================================================== */
static void svc_req_download(const uint8 *req, uint16 req_len)
{
    uint8 resp[4];
    uint8 alf;
    uint8 addr_len;
    uint8 size_len;
    uint32 addr_val;
    uint32 size_val;
    uint16 idx;

    if (req_len < 4)
    {
        send_nrc(SID_REQ_DOWNLOAD, NRC_IMLOIF);
        return;
    }

    if (dl_state != DL_IDLE)
    {
        send_nrc(SID_REQ_DOWNLOAD, NRC_RSE);
        return;
    }

    alf = req[2];
    addr_len = (alf >> 4) & 0x0FU;
    size_len = alf & 0x0FU;

    if (addr_len < 1 || addr_len > 4 || size_len < 1 || size_len > 4)
    {
        send_nrc(SID_REQ_DOWNLOAD, NRC_ROOR);
        return;
    }

    if (req_len < (uint16)(3 + addr_len + size_len))
    {
        send_nrc(SID_REQ_DOWNLOAD, NRC_IMLOIF);
        return;
    }

    addr_val = 0;
    for (idx = 0; idx < addr_len; idx++)
    {
        addr_val = (addr_val << 8) | (uint32)req[3 + idx];
    }

    size_val = 0;
    for (idx = 0; idx < size_len; idx++)
    {
        size_val = (size_val << 8) | (uint32)req[3 + addr_len + idx];
    }

    if (size_val > sizeof(dl_buf))
    {
        send_nrc(SID_REQ_DOWNLOAD, NRC_CNC);
        return;
    }

    dl_address = addr_val;
    dl_size = size_val;
    dl_received = 0;
    dl_block_seq = 0;
    dl_state = DL_ACTIVE;

    resp[0] = SID_REQ_DOWNLOAD + 0x40U;
    resp[1] = 0x20;
    resp[2] = 0x00;
    resp[3] = (uint8)sizeof(dl_buf);

    uds_tp_send(resp, 4);
}

/* ===================================================================
 * 服务0x36 - 传输数据
 * =================================================================== */
static void svc_transfer_data(const uint8 *req, uint16 req_len)
{
    uint8 resp[2];
    uint8 bsc;
    uint16 data_len;

    if (req_len < 2)
    {
        send_nrc(SID_TRANSFER_DATA, NRC_IMLOIF);
        return;
    }

    if (dl_state != DL_ACTIVE)
    {
        send_nrc(SID_TRANSFER_DATA, NRC_RSE);
        return;
    }

    bsc = req[1];
    if (bsc != (dl_block_seq & 0xFFU))
    {
        send_nrc(SID_TRANSFER_DATA, NRC_WBSC);
        return;
    }

    dl_block_seq++;
    data_len = req_len - 2;

    if (dl_received + data_len > dl_size)
    {
        data_len = (uint16)(dl_size - dl_received);
    }

    {
        uint16 i;
        for (i = 0; i < data_len; i++)
        {
            dl_buf[dl_received + i] = req[2 + i];
        }
    }
    dl_received += data_len;

    resp[0] = SID_TRANSFER_DATA + 0x40U;
    resp[1] = bsc;
    uds_tp_send(resp, 2);
}

/* ===================================================================
 * 服务0x37 - 请求传输退出
 * =================================================================== */
static void svc_req_transfer_exit(const uint8 *req, uint16 req_len)
{
    uint8 resp[1];

    if (dl_state != DL_ACTIVE)
    {
        send_nrc(SID_REQ_TRANSFER_EXIT, NRC_RSE);
        return;
    }

    dl_state = DL_IDLE;

    /* TODO: 在此处将dl_buf中的数据写入Flash */

    resp[0] = SID_REQ_TRANSFER_EXIT + 0x40U;
    uds_tp_send(resp, 1);
}

/* ===================================================================
 * DID读取
 * =================================================================== */
static uint16 did_read(uint16 did, uint8 *buf)
{
    switch (did)
    {
    case DID_VIN:
    {
        const uint8 vin[] = "MC9S12G128_00001";
        uint16 i;
        for (i = 0; i < 17; i++)
        {
            buf[i] = vin[i];
        }
        return 17;
    }
    case DID_HW_VERSION:
    {
        const uint8 hw[] = "HW_V1.0";
        uint16 i;
        for (i = 0; i < 6; i++)
        {
            buf[i] = hw[i];
        }
        return 6;
    }
    case DID_SW_VERSION:
    {
        const uint8 sw[] = "SW_V1.0";
        uint16 i;
        for (i = 0; i < 6; i++)
        {
            buf[i] = sw[i];
        }
        return 6;
    }
    case DID_SERIAL:
    {
        const uint8 sn[] = "SN00001";
        uint16 i;
        for (i = 0; i < 7; i++)
        {
            buf[i] = sn[i];
        }
        return 7;
    }
    case DID_FINGERPRINT:
        buf[0] = 0x00;
        buf[1] = 0x00;
        buf[2] = 0x00;
        buf[3] = 0x00;
        return 4;
    default:
        return 0;
    }
}

/* ===================================================================
 * DID写入
 * =================================================================== */
static uint8 did_write(uint16 did, const uint8 *data, uint16 len)
{
    switch (did)
    {
    case DID_FINGERPRINT:
        if (len < 4)
        {
            return 0;
        }
        return 1;
    default:
        return 0;
    }
}

/* ===================================================================
 * 安全访问: 生成种子
 * =================================================================== */
static void sec_generate_seed(uint8 *seed)
{
    unsigned long t = timer_get_ms();
    seed[0] = (uint8)(t >> 8) ^ 0xA5U;
    seed[1] = (uint8)(t) ^ 0x5AU;
}

/* ===================================================================
 * 安全访问: 验证密钥
 * 简易算法: key = seed XOR 0x5A3C
 * =================================================================== */
static uint8 sec_verify_key(const uint8 *seed, const uint8 *key)
{
    uint8 k0 = seed[0] ^ 0x5AU;
    uint8 k1 = seed[1] ^ 0x3CU;

    if (key[0] == k0 && key[1] == k1)
    {
        return 1;
    }
    return 0;
}

/* ===================================================================
 * DTC添加
 * =================================================================== */
static uint8 dtc_add(uint8 high, uint8 low, uint8 status)
{
    if (dtc_count >= DTC_MAX_COUNT)
    {
        return 0;
    }
    dtc_list[dtc_count][0] = high;
    dtc_list[dtc_count][1] = low;
    dtc_list[dtc_count][2] = status;
    dtc_count++;
    return 1;
}

/* ===================================================================
 * DTC清除
 * =================================================================== */
static void dtc_clear(uint8 group_high, uint8 group_mid, uint8 group_low)
{
    if (group_high == 0xFFU && group_mid == 0xFFU && group_low == 0xFFU)
    {
        dtc_count = 0;
    }
    else
    {
        uint8 i;
        uint8 j;
        j = 0;
        for (i = 0; i < dtc_count; i++)
        {
            if (dtc_list[i][0] == group_high &&
                dtc_list[i][1] == group_mid)
            {
                /* 匹配, 跳过(删除) */
            }
            else
            {
                if (j != i)
                {
                    dtc_list[j][0] = dtc_list[i][0];
                    dtc_list[j][1] = dtc_list[i][1];
                    dtc_list[j][2] = dtc_list[i][2];
                }
                j++;
            }
        }
        dtc_count = j;
    }
}
