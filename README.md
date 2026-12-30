# mini_shell

一个轻量级、可移植的嵌入式 Shell 命令行交互模块。使用标准 C 编写,不依赖操作系统,通过 UART / TCP 等任意字节流接口即可在设备上实现"控制台"交互与调试。

## 特性

- 纯 C 实现,仅 `shell.h` + `shell.c` 两个文件,无任何外部依赖
- 接收环形队列设计:中断入队、主循环消费,不阻塞中断
- 命令注册机制,支持用户随意扩展自定义命令
- Tab 自动补全(可配置开关)
- 上下方向键切换历史命令记录(可配置开关)
- 内置基础命令:`help` / `version` / `reboot` / `status` / `runtime`
- 关键平台接口使用 `__weak` 弱定义占位,只需实现少量接口即可完成移植
- 附带实用工具函数:字符串转浮点、十六进制字符串转字节数组等

## 目录结构

| 文件       | 说明                                   |
| ---------- | -------------------------------------- |
| `main.c`   | 示例程序入口(Shell 初始化 + 主循环调用) |
| `shell.h`  | 模块接口声明与配置宏定义               |
| `shell.c`  | 模块实现源码                           |
| `LICENSE`  | MIT 许可证                             |

## 快速上手(移植步骤)

1. 将 `shell.h`、`shell.c` 加入你的嵌入式工程(可删除示例 `main.c`)。

2. 实现平台接口(所有接口均有弱定义占位,未实现时会有警告输出):

   - `void shell_port_init(void)` —— 串口等底层初始化
   - `void shell_port_send(const char* data, uint16_t len)` —— 数据发送
   - `void shell_recv_byte(uint8_t data)` —— 数据接收,**需放入串口接收中断/回调中调用**
   - `uint32_t sys_get_tick_ms(void)` —— 系统毫秒计数(供 `runtime` 命令使用)
   - `void sys_reboot(void)` —— 软件复位(如 Cortex-M 可调用 `NVIC_SystemReset()`)
   - `char* get_hw_version(void)` / `char* get_sf_version(void)` —— 硬件/软件版本号

3. 在主程序中初始化并周期性执行:

   ```c
   #include "shell.h"

   void main(void)
   {
       shell_init();

       while (1)
       {
           shell_run();
       }
   }
   ```

4. 在底层串口接收中断(或回调)中逐字节调用 `shell_recv_byte()` 把数据喂给 Shell,即可开始交互。

## 配置宏(`shell.h` 中修改)

| 宏名称                | 默认值 | 说明                     |
| --------------------- | ------ | ------------------------ |
| `SHELL_PROMPT`        | `"root> "` | 命令行提示符         |
| `SHELL_MAX_LINE_LEN`  | `64`   | 命令行输入最大长度       |
| `SHELL_MAX_CMD_NUM`   | `24`   | 最大可注册命令数         |
| `SHELL_MAX_ARGS`      | `8`    | 单条命令最多参数个数     |
| `SHELL_MAX_HISTORY`   | `4`    | 历史命令记录条数         |
| `SHELL_TX_BUFF_SIZE`  | `128`  | 发送缓冲区大小           |
| `SHELL_RX_BUFF_SIZE`  | `128`  | 接收环形队列长度         |
| `SHELL_CMD_BASE_EN`   | `1`    | 内置基础命令开关(1/0)   |
| `SHELL_CMD_EXTD_EN`   | `1`    | 用户扩展工具函数开关(1/0)   |
| `SHELL_CMD_TABCOMP_EN`| `1`    | Tab 自动补全开关          |
| `SHELL_CMD_HISTORY_EN`| `1`    | 历史记录开关              |

## 内置命令

| 命令      | 说明                             |
| --------- | -------------------------------- |
| `help`    | 显示所有可用命令列表             |
| `version` | 显示软硬件版本号及编译日期       |
| `reboot`  | 软件复位                         |
| `status`  | 显示系统状态                     |
| `runtime` | 显示系统运行时长(需实现 SysTick) |

## API 一览

```c
void shell_init(void);                                    // 初始化 Shell
void shell_run(void);                                     // 主循环调度,处理接收数据与命令
void shell_printf(const char* fmt, ...);                  // Shell 格式化输出
void shell_recv_byte(uint8_t data);                       // 接收一字节(中断中调用)
bool shell_register_cmd(const char* name,
                        const char* help,
                        shellCmdHandler handler);         // 注册自定义命令
bool shell_get_cmd_info(uint8_t index,
                        const char** name,
                        const char** help);               // 按索引查询命令信息

/* 扩展工具函数(受 SHELL_CMD_EXTD_EN 控制) */
float   shell_atof(const char* str);          // 简单字符串转浮点
uint8_t shell_hex_char(uint8_t c);            // 单个字符转十六进制值
uint16_t shell_hex_str2bytes(const char* str,
                             uint8_t* out,
                             uint16_t maxlen); // 十六进制字符串转字节数组
```

注册自定义命令示例:

```c
static void my_cmd(uint8_t argc, char* argv[])
{
    shell_printf("my command, argc = %u\n", argc);
}

void app_init(void)
{
    shell_init();
    shell_register_cmd("mycmd", "My custom command", my_cmd);
}
```

## 编译要求

- 支持 C99 及以上标准的编译器(GCC / ARMCC / ICCARM 等)
- 无特殊链接要求,`__weak` 关键字也可通过编译器宏替换为普通函数

## 许可证

本项目基于 [MIT License](LICENSE) 开源。