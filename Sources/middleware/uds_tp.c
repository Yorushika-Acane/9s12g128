/* uds_tp.c - ISO 15765-2 传输协议实现 */
#include "uds_tp.h"
#include "uds_core.h"
#include "../hal/hw_can.h"
#include "../hal/hw_timer.h"

/* ===== N_PCI 类型 ===== */
#define N_PCI_SF    0x00U
#define N_PCI_FF    0x10U
#define N_PCI_CF    0x20U
#define N_PCI_FC    0x30U

/* ===== FC 流状态 ===== */
#define FC_CTS      0x00U
#define FC_WAIT     0x01U
#define FC_OVFLW    0x02U

/* ===== 接收状态 ===== */
#define RX_IDLE     0U
#define RX_WAIT_CF  1U

/* ===== 发送状态 ===== */
#define TX_IDLE     0U
#define TX_WAIT_FC  1U
#define TX_SEND_CF  2U

/* ===== 超时定义 (ms) ===== */
#define N_BR_TIMEOUT    1000U   /* FC等待超时 */
#define N_CR_TIMEOUT    1000U   /* CF接收超时 */
#define N_BS_TIMEOUT    150U    /* STmin等待上限 */

static uint8  rx_state;
static uint8  rx_sn;
static uint16 rx_total;
static uint16 rx_received;
static uint8  rx_buf[UDS_TP_MAX_MSG_LEN];

static uint8  tx_state;
static uint8  tx_sn;
static uint16 tx_total;
static uint16 tx_sent;
static uint8  tx_bs;         /* FC Block Size */
static uint8  tx_stmin;      /* FC STmin */
static uint8  tx_bc;         /* 块内已发计数 */
static unsigned long tx_timer;
static const uint8 *tx_buf;

static unsigned long rx_timer;

/* ===== 内部函数声明 ===== */
static void tp_send_fc(uint8 fs);
static void tp_send_sf(const uint8 *data, uint16 len);
static void tp_send_ff(const uint8 *data, uint16 len);
static void tp_send_cf(void);

/* ===== 初始化 ===== */
void uds_tp_init(void)
{
    rx_state = RX_IDLE;
    rx_sn = 0;
    rx_total = 0;
    rx_received = 0;

    tx_state = TX_IDLE;
    tx_sn = 0;
    tx_total = 0;
    tx_sent = 0;
    tx_buf = (const uint8 *)0;
}

/* ===== CAN接收处理 ===== */
void uds_tp_on_can_rx(const unsigned char *data, unsigned char len)
{
    uint8 pci;
    uint16 ff_len;
    uint8 sf_len;

    if (len < 1 || len > 8)
    {
        return;
    }

    pci = data[0] & 0xF0U;

    switch (pci)
    {
    case N_PCI_SF:
        sf_len = data[0] & 0x0FU;
        if (sf_len < 1 || sf_len > 7 || (uint16)sf_len > (uint16)(len - 1))
        {
            return;
        }
        uds_on_request(&data[1], (uint16)sf_len);
        break;

    case N_PCI_FF:
        if (len < 8)
        {
            return;
        }
        ff_len = ((uint16)(data[0] & 0x0FU) << 8) | (uint16)data[1];
        if (ff_len < 8 || ff_len > UDS_TP_MAX_MSG_LEN)
        {
            tp_send_fc(FC_OVFLW);
            return;
        }
        rx_state = RX_WAIT_CF;
        rx_total = ff_len;
        rx_received = 6;
        rx_sn = 1;
        rx_timer = timer_get_ms();
        {
            uint16 i;
            for (i = 0; i < 6; i++)
            {
                rx_buf[i] = data[i + 2];
            }
        }
        tp_send_fc(FC_CTS);
        break;

    case N_PCI_CF:
        if (rx_state != RX_WAIT_CF)
        {
            return;
        }
        rx_timer = timer_get_ms();
        {
            uint8 sn = data[0] & 0x0FU;
            uint16 copy_len;
            uint16 i;
            if (sn != rx_sn)
            {
                rx_state = RX_IDLE;
                return;
            }
            rx_sn = (rx_sn + 1) & 0x0FU;
            copy_len = (uint16)(len - 1);
            if (rx_received + copy_len > rx_total)
            {
                copy_len = rx_total - rx_received;
            }
            for (i = 0; i < copy_len; i++)
            {
                rx_buf[rx_received + i] = data[i + 1];
            }
            rx_received += copy_len;
        }
        if (rx_received >= rx_total)
        {
            rx_state = RX_IDLE;
            uds_on_request(rx_buf, rx_total);
        }
        break;

    case N_PCI_FC:
        if (tx_state != TX_WAIT_FC)
        {
            return;
        }
        {
            uint8 fs = data[0] & 0x0FU;
            if (fs == FC_WAIT)
            {
                tx_timer = timer_get_ms();
                return;
            }
            if (fs == FC_OVFLW)
            {
                tx_state = TX_IDLE;
                return;
            }
            /* FC_CTS */
            tx_bs = (len > 1) ? data[1] : 0;
            tx_stmin = (len > 2) ? data[2] : 0;
            if (tx_stmin > 0x7FU)
            {
                tx_stmin = 0;
            }
            tx_bc = 0;
            tx_state = TX_SEND_CF;
            tx_timer = timer_get_ms();
        }
        break;

    default:
        break;
    }
}

/* ===== 主循环处理 ===== */
void uds_tp_process(void)
{
    unsigned long now = timer_get_ms();

    /* 接收超时检测 */
    if (rx_state == RX_WAIT_CF)
    {
        if ((now - rx_timer) > N_CR_TIMEOUT)
        {
            rx_state = RX_IDLE;
        }
    }

    /* 发送FC等待超时 */
    if (tx_state == TX_WAIT_FC)
    {
        if ((now - tx_timer) > N_BR_TIMEOUT)
        {
            tx_state = TX_IDLE;
        }
    }

    /* 发送连续帧 */
    if (tx_state == TX_SEND_CF)
    {
        if (tx_stmin > 0 && (now - tx_timer) < (unsigned long)tx_stmin)
        {
            return;
        }
        tp_send_cf();
        tx_timer = now;
        tx_bc++;
        if (tx_sent >= tx_total)
        {
            tx_state = TX_IDLE;
        }
        else if (tx_bs > 0 && tx_bc >= tx_bs)
        {
            tx_state = TX_WAIT_FC;
            tx_timer = now;
        }
    }
}

/* ===== 发送UDS响应 ===== */
void uds_tp_send(const uint8 *data, uint16 len)
{
    if (len == 0)
    {
        return;
    }
    tx_buf = data;
    tx_total = len;
    tx_sent = 0;

    if (len <= 7)
    {
        tp_send_sf(data, len);
    }
    else
    {
        tp_send_ff(data, len);
        tx_state = TX_WAIT_FC;
        tx_timer = timer_get_ms();
    }
}

/* ===== 发送流控帧 ===== */
static void tp_send_fc(uint8 fs)
{
    unsigned char buf[8];
    buf[0] = N_PCI_FC | fs;
    buf[1] = 0;        /* BS = 0, 连续发送 */
    buf[2] = 0;        /* STmin = 0 */
    buf[3] = 0xCC;     /* 填充 */
    buf[4] = 0xCC;
    buf[5] = 0xCC;
    buf[6] = 0xCC;
    buf[7] = 0xCC;
    can_send_frame(UDS_RES_ID, buf, 8);
}

/* ===== 发送单帧 ===== */
static void tp_send_sf(const uint8 *data, uint16 len)
{
    unsigned char buf[8];
    uint16 i;
    buf[0] = (unsigned char)(N_PCI_SF | (len & 0x0FU));
    for (i = 0; i < len; i++)
    {
        buf[i + 1] = data[i];
    }
    for (; i < 7; i++)
    {
        buf[i + 1] = 0xCC;
    }
    can_send_frame(UDS_RES_ID, buf, 8);
}

/* ===== 发送首帧 ===== */
static void tp_send_ff(const uint8 *data, uint16 len)
{
    unsigned char buf[8];
    uint16 i;
    buf[0] = (unsigned char)(N_PCI_FF | ((len >> 8) & 0x0FU));
    buf[1] = (unsigned char)(len & 0xFFU);
    for (i = 0; i < 6; i++)
    {
        buf[i + 2] = data[i];
    }
    tx_sent = 6;
    can_send_frame(UDS_RES_ID, buf, 8);
}

/* ===== 发送连续帧 ===== */
static void tp_send_cf(void)
{
    unsigned char buf[8];
    uint16 remain;
    uint16 copy_len;
    uint16 i;

    buf[0] = (unsigned char)(N_PCI_CF | (tx_sn & 0x0FU));
    tx_sn = (tx_sn + 1) & 0x0FU;

    remain = tx_total - tx_sent;
    copy_len = (remain > 7) ? 7 : remain;
    for (i = 0; i < copy_len; i++)
    {
        buf[i + 1] = tx_buf[tx_sent + i];
    }
    for (; i < 7; i++)
    {
        buf[i + 1] = 0xCC;
    }
    tx_sent += copy_len;
    can_send_frame(UDS_RES_ID, buf, 8);
}
