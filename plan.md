# MC9S12G128 裸机开发 - 项目计划

## 项目需求
- 基于 MC9S12G128 单片机，实现 UDS 诊断协议 over CAN
- 已完成：系统时钟配置、UART 回显
- 待完成：CAN 通信、UDS 协议栈、应用层业务逻辑

## 分层架构

```
Sources/
├── hal/          # 硬件抽象层 - MCU 寄存器驱动
├── middleware/   # 中间件层   - UDS 协议栈
├── app/          # 应用层     - 业务逻辑
└── common/       # 公共层     - 类型定义、宏、工具函数
```

**依赖方向**：app → middleware → hal → common（单向，不反向依赖）

## 模块设计

### HAL 层（hal/）
| 模块 | 职责 |
|------|------|
| uart | 已有时钟/回显基础，补充完整收发接口 |
| can  | MSCAN 驱动：初始化、帧收发、过滤器配置 |
| adc  | ADC 转换驱动 |
| pwm  | PWM 输出驱动 |
| gpio | 已有基础，补充输入/中断 |

### Middleware 层（middleware/）
| 模块 | 职责 |
|------|------|
| uds  | UDS 诊断协议：10/22/2E/27/31 等服务，ISO-TP 传输层 |

### APP 层（app/）
| 模块 | 职责 |
|------|------|
| main | 系统初始化、主循环调度 |
| diag | 诊断请求分发与响应 |

### Common 层（common/）
| 模块 | 内容 |
|------|------|
| types.h | uint8/16/32  typedef、BOOL、status 枚举 |
| config.h | 系统级宏配置（已有，后续迁移） |
