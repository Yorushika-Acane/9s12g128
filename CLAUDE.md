# MC9S12G128 项目编码规范

## C 语言规范
- 遵循 C89 标准：变量在块开头声明，不使用 `//` 注释，不用 `/* */` 嵌套
- 无 `long long`、无 `bool`（用自定义 `BOOL` 或 `unsigned char`）
- 指针 `*` 紧贴类型名：`uint8 *buf`，不紧贴变量名

## 命名
- 文件名：小写 + 下划线，如 `hw_uart.c`、`uds_session.c`
- 函数：`模块_动作`，如 `can_send_frame()`、`uds_read_did()`
- 宏：全大写 + 下划线，如 `CAN_BAUD_RATE`
- 类型：`typedef` + `_t` 后缀，如 `uint8_t`（已在 common/types.h 定义）

## 架构约束
- 严格单向依赖：app → middleware → hal → common
- HAL 层直接操作寄存器，不含业务逻辑
- Middleware 不直接访问寄存器，通过 HAL 接口
- 跨层通信通过返回值/状态码，不共享全局变量

## 嵌入式特定
- 中断服务函数用 `#pragma TRAP_PROC` 或 `interrupt` 关键字
- 共享变量在 ISR 和普通代码间访问时加 `volatile`
- 魔法数字必须用宏替代
- 所有硬件地址/位定义使用寄存器头文件中的宏，不硬编码

## 文件模板
```c
/* hw_xxx.c - 模块简短说明 */
#include "hw_xxx.h"

/* 私有宏 / 私有函数 / 公开实现 */
```
