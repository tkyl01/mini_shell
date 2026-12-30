/******************************************************************************
@copyright 2019-2025
@file      shell.c
@version   V1.0
@brief     Shell 命令行交互模块 - 核心引擎 + 内置命令
@warning   无
@remarks
  内置命令:
  - help     : 显示可用命令列表
  - version  : 显示固件版本信息
  - reboot   : 软件复位
  - status   : 显示系统状态
  - runtime  : 显示系统运行时间

  1.version V1.0    author nkj   date 2025.08.16
    modification    建立文件
******************************************************************************/

#include "shell.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

/******************************************************************************
内部全局变量
******************************************************************************/
/* 命令行缓存 */
static uint8_t  g_line_len = 0;
static char     g_line_buff[SHELL_MAX_LINE_LEN] = {0};
/* 发送缓存,主要供printf使用 */
static char     g_tx_buff[SHELL_TX_BUFF_SIZE] = {0};
/* 接收缓存: 中断入队, 主循环消费 */
static volatile uint8_t g_rx_buff[SHELL_RX_BUFF_SIZE] = {0};    /* 接收环形缓存             */
static volatile uint8_t g_rx_head   = 0;                        /* 写指针 (中断维护)        */
static volatile uint8_t g_rx_tail   = 0;                        /* 读指针 (主循环维护)      */
static uint8_t          g_last_char = 0;                        /* 上一字符 (用于吞掉 \r\n 序列的 '\n') */
/* 命令列表 */
static ShellCmdDef      g_cmd_tab[SHELL_MAX_CMD_NUM] = {0};
static uint8_t          g_cmd_count = 0;

#if SHELL_CMD_HISTORY_EN
static char g_history_buff[SHELL_MAX_HISTORY][SHELL_MAX_LINE_LEN] = {0};
static uint8_t g_history_count = 0;     /* 当前存储的历史命令总数              */
static uint8_t g_curr_hist_pos = 0;     /* 当前正在查看的历史位置指针          */
#endif

/******************************************************************************
弱定义函数,需要外部实现
******************************************************************************/

/******************************************************************************
@brief   获取硬件版本信息 (弱定义占位，可被其它定义替换)
@param   void
@return  void
******************************************************************************/
__weak char* get_hw_version(void)
{
    shell_printf("User's get_hw_version() function is not implemented!\r\n");
    return "V1.00";
}

/******************************************************************************
@brief   获取软件件版本信息 (弱定义占位，可被其它定义替换)
@param   void
@return  void
******************************************************************************/
__weak char* get_sf_version(void)
{
    shell_printf("User's get_sf_version() function is not implemented!\r\n");
    return "V1.00";
}

/******************************************************************************
@brief   系统软复位 (弱定义占位，可被其它定义替换)
@param   void
@return  void
******************************************************************************/
__weak void sys_reboot(void)
{
    shell_printf("Reboot function sys_reboot() is not implemented!\r\n \
    For Cortex-M, refer to NVIC_SystemReset().\r\n");
}

/******************************************************************************
@brief   获取系统运行毫秒值 (弱定义占位，可被其它定义替换)
@param   void
@return  void
******************************************************************************/
__weak uint32_t sys_get_tick_ms(void)
{
    shell_printf("User's sys_get_tick_ms() function is not implemented!\r\n");
    return 0;
}

/******************************************************************************
@brief   shell所用接口初始化 (弱定义占位，可被其它定义替换)
@param   void
@return  void
******************************************************************************/
__weak void shell_port_init(void)
{
    shell_printf("User's shell_port_init() function is not implemented!\r\n");
}

/******************************************************************************
@brief   shell所用接口发送 (弱定义占位，可被其它定义替换)
@param   data 发送的数据地址
@param   len  发送的数据长度
@return  void
******************************************************************************/
__weak void shell_port_send(const char* data, uint16_t len)
{
    shell_printf("User's shell_port_send() function is not implemented!\r\n");
}

/******************************************************************************
辅助函数
******************************************************************************/

#if SHELL_CMD_EXTD_EN
/******************************************************************************
@brief   简单字符串转浮点 (支持 "12.5" 格式)
@param   str 要转换的字符串
@return  返回转换结果
******************************************************************************/
float shell_atof(const char *str)
{
    float result = 0.0f;
    float decimal = 0.1f;
    bool bldecimal = false;

    /* 跳过前导空格 */
    while (*str == ' ') str++;

    while (*str != '\0')
    {
        if (*str >= '0' && *str <= '9')
        {
            if (bldecimal)
            {
                result += (*str - '0') * decimal;
                decimal *= 0.1f;
            }
            else
            {
                result = result * 10.0f + (float)(*str - '0');
            }
        }
        else if (*str == '.')
        {
            bldecimal = true;
        }
        str++;
    }
    return result;
}

/******************************************************************************
@brief   单字符转十六进制值 
@param   c 要转换的字符
@return  失败返回 0xFF
******************************************************************************/
uint8_t shell_hex_char(uint8_t c)
{
    if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
    if (c >= 'A' && c <= 'F') return (uint8_t)(c - 'A' + 10U);
    if (c >= 'a' && c <= 'f') return (uint8_t)(c - 'a' + 10U);
    return 0xFFU;
}

/******************************************************************************
@brief   十六进制字符串转字节数组 
@param   str 要转换的十六进制字符串
@param   out 转换结果存储
@param   maxlen out长度
@return  返回字节数 (0=失败)
******************************************************************************/
uint16_t shell_hex_str2bytes(const char *str, uint8_t *out, uint16_t maxlen)
{
    uint16_t len = 0U;
    uint8_t hi, lo;

    while (str[0] != '\0' && str[1] != '\0' && len < maxlen)
    {
        hi = shell_hex_char((uint8_t)str[0]);
        lo = shell_hex_char((uint8_t)str[1]);
        if (hi > 0x0FU || lo > 0x0FU)
        {
            return 0U;
        }
        out[len] = (uint8_t)((hi << 4) | lo);
        len++;
        str += 2;
    }
    return len;
}
#endif /* end SHELL_CMD_EXD_EN */

/******************************************************************************
内部函数
******************************************************************************/

/******************************************************************************
@brief   阻塞发送一段数据
@param   data 发送的数据地址
@param   len  发送的数据长度
@return  void
******************************************************************************/
static void shell_send_data(const char* data, uint16_t len)
{
    shell_port_send(data, len);
}

/******************************************************************************
@brief   阻塞发送字符串
@param   str 发送的字符串地址
@return  void
******************************************************************************/
static void shell_send_str(const char* str)
{
    shell_send_data(str, (uint16_t)strlen(str));
}

/******************************************************************************
@brief   发送单个字符
@param   ch 发送的字符
@return  void
******************************************************************************/
static void shell_send_char(char ch)
{
    shell_send_data(&ch, 1U);
}

/******************************************************************************
@brief   打印命令提示符
@param   void
@return  void
******************************************************************************/
static void shell_print_prompt(void)
{
    shell_send_str(SHELL_PROMPT);
}

#if SHELL_CMD_HISTORY_EN
/******************************************************************************
@brief   清除当前行显示内容，光标回到行首提示符后
@param   void
@return  void
******************************************************************************/
static void shell_clear_line(void)
{
    for (uint8_t i = 0; i < g_line_len; i++) 
    {
        shell_send_str("\b \b");
    }
}
#endif

#if SHELL_CMD_HISTORY_EN || SHELL_CMD_TABCOMP_EN
/******************************************************************************
@brief   重新打印当前行缓冲的内容
@param   void
@return  void
******************************************************************************/
static void shell_redraw_line(void)
{
    shell_send_data(g_line_buff, g_line_len);
}
#endif

#if SHELL_CMD_HISTORY_EN
/******************************************************************************
@brief   将当前命令加入历史记录
@param   void
@return  void
******************************************************************************/
static void shell_history_add(void)
{
    if (g_line_len == 0) return;
    if (g_history_count > 0)
    {
        uint8_t last_idx = (uint8_t)((g_history_count + SHELL_MAX_HISTORY - 1u) % SHELL_MAX_HISTORY);
        if (strcmp(g_history_buff[last_idx], g_line_buff) == 0) 
        {
            return;
        }
    }
    if (g_history_count < SHELL_MAX_HISTORY) 
    {
        strncpy(g_history_buff[g_history_count], g_line_buff, SHELL_MAX_LINE_LEN - 1);
        g_history_buff[g_history_count][SHELL_MAX_LINE_LEN - 1] = '\0';
        g_history_count++;
    }
    else
    {
        for (uint8_t i = 0; i < SHELL_MAX_HISTORY - 1; i++) 
        {
            strcpy(g_history_buff[i], g_history_buff[i+1]);
        }
        strncpy(g_history_buff[SHELL_MAX_HISTORY - 1], g_line_buff, SHELL_MAX_LINE_LEN - 1);
        g_history_buff[SHELL_MAX_HISTORY - 1][SHELL_MAX_LINE_LEN - 1] = '\0';
    }
    /* 重置历史浏览指针指向最新的一条 */
    g_curr_hist_pos = g_history_count > 0 ? (g_history_count - 1) : 0;
}

/******************************************************************************
@brief   回忆历史命令
@param   direction 1为上/旧, -1为下/新
@return  void
******************************************************************************/
static void shell_history_recall(int8_t direction)
{
    if (g_history_count == 0) return;

    int8_t new_pos = (int8_t)g_curr_hist_pos + direction;
    if (new_pos < 0) new_pos = (int8_t)(g_history_count - 1);
    if (new_pos >= g_history_count) new_pos = 0;
    if (new_pos == g_curr_hist_pos) return;
    g_curr_hist_pos = (uint8_t)new_pos;

    shell_clear_line();

    strncpy(g_line_buff, g_history_buff[g_curr_hist_pos], SHELL_MAX_LINE_LEN - 1);
    g_line_buff[SHELL_MAX_LINE_LEN - 1] = '\0';
    g_line_len = (uint8_t)strlen(g_line_buff);

    shell_redraw_line();
}
#endif

#if SHELL_CMD_TABCOMP_EN
/******************************************************************************
@brief   自动补全
         逻辑：遍历命令表，匹配前缀。
         1. 如果只有一个匹配，直接补全。
         2. 如果有多个匹配，打印所有匹配项，并保留当前输入。
@param   void
@return  void
******************************************************************************/
static void shell_tab_complete(void)
{
    if (g_line_len == 0) 
    {
        shell_send_str("\r\n");
        const char* name;
        const char* help;
        uint8_t index = 0;
        while (shell_get_cmd_info(index, &name, &help)) 
        {
            shell_printf("  %-10s - %s\r\n", name, help);
            index++;
        }
        shell_send_str("\r\n");
        shell_print_prompt();
        shell_redraw_line();
        return;
    }

    uint8_t match_count = 0;
    const char* matched_name = NULL;

    // 查找匹配的命令
    for (uint8_t i = 0; i < g_cmd_count; i++) 
    {
        if (strncmp(g_line_buff, g_cmd_tab[i].name, g_line_len) == 0) 
        {
            match_count++;
            matched_name = g_cmd_tab[i].name;
        }
    }

    if (match_count == 1) 
    {
        // 唯一匹配，补全剩余字符
        uint8_t name_len = (uint8_t)strlen(matched_name);
        if (name_len > g_line_len) 
        {
            const char* suffix = matched_name + g_line_len;
            shell_send_str(suffix);
            strcat(g_line_buff, suffix);
            g_line_len = name_len;
            g_line_buff[g_line_len] = '\0';
        }
    }
    else if (match_count > 1) 
    {
        // 多个匹配，显示列表
        shell_send_str("\r\n");
        for (uint8_t i = 0; i < g_cmd_count; i++)
        {
            if (strncmp(g_line_buff, g_cmd_tab[i].name, g_line_len) == 0) 
            {
                shell_printf("  %s\r\n", g_cmd_tab[i].name);
            }
        }
        shell_print_prompt();
        shell_redraw_line();
    }
}
#endif

/******************************************************************************
@brief   解析命令行并执行
@param   void
@return  void
******************************************************************************/
static void shell_execute_line(void)
{
    char* argv[SHELL_MAX_ARGS];
    uint8_t argc = 0;
    char* token;

    if (g_line_len == 0U) { return; }

    /* 分词 */
    token = strtok(g_line_buff, " ");
    while (token != NULL && argc < SHELL_MAX_ARGS)
    {
        argv[argc++] = token;
        token = strtok(NULL, " ");
    }

    if (argc == 0U) { return; }

    /* 查找命令 */
    for (uint8_t i = 0U; i < g_cmd_count; i++)
    {
        if (strcmp(argv[0], g_cmd_tab[i].name) == 0)
        {
            g_cmd_tab[i].handler(argc, argv);
            return;
        }
    }

    /* 未找到命令 */
    shell_printf("Unknown command: %s\r\n", argv[0]);
    shell_printf("Type 'help' for available commands.\r\n");
}

/******************************************************************************
@brief   shell 运行主任务
@param   void
@return  void
******************************************************************************/
static void shell_task(void)
{
    /* 消费接收队列: 行编辑/回显/命令执行均在主循环上下文完成 */
    uint8_t tail = g_rx_tail;
    while (tail != g_rx_head)
    {
        uint8_t ch = g_rx_buff[tail];
        tail = (uint8_t)((tail + 1U) % SHELL_RX_BUFF_SIZE);
        g_rx_tail = tail;

        /* 吞掉 \r\n 连续序列中的 '\n', 避免多出一个空提示符 */
        if ((ch == '\n') && (g_last_char == '\r'))
        {
            g_last_char = ch;
            continue;
        }
        g_last_char = ch;
#if SHELL_CMD_HISTORY_EN
        /*处理 ANSI 转义序列的前导符 ESC [ (0x1B 0x5B) */
        static uint8_t ansi_state = 0; 
        if (ch == 0x1B) 
        { // ESC
            ansi_state = 1;
            continue;
        }
        if (ansi_state == 1) 
        {
            if (ch == '[') 
            {
                ansi_state = 2;
                continue;
            } else 
            {
                ansi_state = 0;
                continue; 
            }
        }
        if (ansi_state == 2) 
        {
            ansi_state = 0;
            if (ch == 'A') // Up Arrow
            { 
                if (g_history_count > 0) 
                {
                     shell_history_recall(-1); 
                }
                continue;
            }
            else if (ch == 'B') // Down Arrow
            { 
                if (g_history_count > 0) 
                {
                    shell_history_recall(1);
                }
                continue;
            }
            continue;
        }
#endif

        if (ch == '\r' || ch == '\n')
        {
            /* 回车/换行: 执行命令行并重新打印提示符 */
            g_line_buff[g_line_len] = '\0';
            shell_send_str("\r\n");
            if (g_line_len > 0U)
            {
#if SHELL_CMD_HISTORY_EN
                shell_history_add();
#endif
                shell_execute_line();
            }
            g_line_len = 0;
            memset(g_line_buff, 0, sizeof(g_line_buff));
#if SHELL_CMD_HISTORY_EN
            g_curr_hist_pos = g_history_count;
#endif
            shell_print_prompt();
        }
        else if (ch == '\b' || ch == 0x7F)
        {
            /* 退格 */
            if (g_line_len > 0U)
            {
                g_line_len--;
                shell_send_str("\b \b");
                g_line_buff[g_line_len] = '\0';
            }
        }
        else if (ch == '\t')
        {
#if SHELL_CMD_TABCOMP_EN
            shell_tab_complete();
#else
            /* Tab: 打印命令列表 */
            const char* name;
            const char* help;
            uint8_t index = 0;
            shell_send_str("\r\n");
            shell_send_str("Available commands:\r\n");
            while (shell_get_cmd_info(index, &name, &help))
            {
                shell_printf("  %-10s - %s\r\n", name, help);
                index++;
            }
            shell_print_prompt();
            shell_send_data(g_line_buff, g_line_len);
#endif
        }
        else if ((ch >= 0x20 && ch <= 0x7E) && (g_line_len < (SHELL_MAX_LINE_LEN - 1U)))
        {
            /* 普通字符: 存入行缓冲并回显 */
            g_line_buff[g_line_len++] = (char)ch;
            shell_send_char((char)ch);
        }
    }
}

/******************************************************************************
内置命令
******************************************************************************/

#if SHELL_CMD_BASE_EN
/******************************************************************************
@brief   显示help
@param   argc 参数个数
@param   argv 参数表
@return  void
******************************************************************************/
static void cmd_help(uint8_t argc, char* argv[])
{
    const char* name;
    const char* help;
    uint8_t index = 0;

    (void)argc;
    (void)argv;

    shell_printf("Available commands:\r\n");
    while (shell_get_cmd_info(index, &name, &help))
    {
        shell_printf("  %-10s - %s\r\n", name, help);
        index ++;
    }
}

/******************************************************************************
@brief   显示设备版本信息
@param   argc 参数个数
@param   argv 参数表
@return  void
******************************************************************************/
static void cmd_version(uint8_t argc, char* argv[])
{
    (void)argc;
    (void)argv;

    shell_printf("Version\r\n");
    shell_printf("  HW Version : %s\r\n", get_hw_version());
    shell_printf("  SW Version : %s\r\n", get_sf_version());
    shell_printf("  Build Date : %s %s\r\n", __DATE__, __TIME__);
}

/******************************************************************************
@brief   系统复位
@param   argc 参数个数
@param   argv 参数表
@return  void
******************************************************************************/
static void cmd_reboot(uint8_t argc, char* argv[])
{
    (void)argc;
    (void)argv;

    shell_printf("Rebooting...\r\n");
    sys_reboot();
}

/******************************************************************************
@brief   系统状态
@param   argc 参数个数
@param   argv 参数表
@return  void
******************************************************************************/
static void cmd_status(uint8_t argc, char* argv[])
{
    (void)argc;
    (void)argv;

    shell_printf("System Status:\r\n");
    shell_printf("  SysTick    : running\r\n");
    shell_printf("  Shell      : enabled\r\n");
}

/******************************************************************************
@brief   显示系统运行时间(基于SysTick 1ms计数)
@param   argc 参数个数
@param   argv 参数表
@return  void
******************************************************************************/
static void cmd_run_time(uint8_t argc, char* argv[])
{
    uint32_t ms = 0;
    uint32_t days, hours, mins, secs;

    (void)argc;
    (void)argv;

    ms    = sys_get_tick_ms();
    secs  = ms / 1000U;
    days  = secs / 86400U;
    hours = (secs % 86400U) / 3600U;
    mins  = (secs % 3600U) / 60U;
    secs  = secs % 60U;

    shell_printf("Run time: %lud %luh %lum %lus (%lu ms)\r\n", days, hours, mins, secs, ms);
}
#endif

/******************************************************************************
@brief   内置命令注册
@param   void
@return  void
******************************************************************************/
static void shell_register_builtin_cmds(void)
{
#if SHELL_CMD_BASE_EN
    /* 内置命令 */
    shell_register_cmd("help",    "Show available commands",    cmd_help);
    shell_register_cmd("version", "Show Version",               cmd_version);
    shell_register_cmd("reboot",  "Reboot the device",          cmd_reboot);
    shell_register_cmd("status",  "Show system status",         cmd_status);
    shell_register_cmd("runtime", "Show system run time",       cmd_run_time);
#endif
}

/******************************************************************************
外部接口
******************************************************************************/

/******************************************************************************
@brief   shell 接收一个字符函数(把该函数放到对应的接口uart/tcp...接收中)
@param   data 接收的数据
@return  返回转换结果
******************************************************************************/
void shell_recv_byte(uint8_t data)
{
    uint8_t next = (uint8_t)((g_rx_head + 1U) % SHELL_RX_BUFF_SIZE);
    if (next != g_rx_tail)
    {
        g_rx_buff[g_rx_head] = data;
        g_rx_head = next;
    }
    /* 队列满则丢弃该字节 */
}

/******************************************************************************
@brief   shell 打印函数
@param   fmt   格式化字符串，输出长度受SHELL_TX_BUFF_SIZE限制
@return  void
******************************************************************************/
void shell_printf(const char* fmt, ...)
{
    va_list arg_list;
    uint16_t len;

    va_start(arg_list, fmt);
    len = (uint16_t)vsnprintf(g_tx_buff, SHELL_TX_BUFF_SIZE, fmt, arg_list);
    va_end(arg_list);

    if (len > 0U)
    {
        shell_send_data(g_tx_buff, len);
    }
}

/******************************************************************************
@brief   shell 注册一个命令
@param   name      命令的名字
@param   help      帮助信息
@param   handler   执行接口
@return  成功返回true
******************************************************************************/
bool shell_register_cmd(const char* name, const char* help, shellCmdHandler handler)
{
    if (g_cmd_count >= SHELL_MAX_CMD_NUM)
    {
        return false;
    }
    g_cmd_tab[g_cmd_count].name    = name;
    g_cmd_tab[g_cmd_count].help    = help;
    g_cmd_tab[g_cmd_count].handler = handler;
    g_cmd_count++;
    return true;
}

/******************************************************************************
@brief   获取命令表信息 (供 help 命令使用)
@param   index  命令索引
@param   name   输出: 命令名称
@param   help   输出: 命令说明
@return  true=有效, false=索引越界
******************************************************************************/
bool shell_get_cmd_info(uint8_t index, const char** name, const char** help)
{
    if (index >= g_cmd_count)
    {
        return false;
    }
    if (name != NULL) { *name = g_cmd_tab[index].name; }
    if (help != NULL) { *help = g_cmd_tab[index].help; }
    return true;
}

/******************************************************************************
@brief   shell 初始化
@param   void
@return  void
******************************************************************************/
void shell_init(void)
{
    /* 初始化shell硬件接口 */
    shell_port_init();

    /* 清空行缓冲 */
    g_line_len = 0;
    memset(g_line_buff, 0, sizeof(g_line_buff));

    /* 注册内置命令 */
    shell_register_builtin_cmds();

    /* 打印欢迎信息 */
    shell_send_str("\r\n\r\n");
    shell_send_str("================================\r\n");
    shell_send_str("  Mini Shell (v1.0)\r\n");
    shell_send_str("  Type 'help' for commands\r\n");
    shell_send_str("  Init OK\r\n");
    shell_send_str("================================\r\n");
    shell_print_prompt();
}

/******************************************************************************
@brief   shell 循环运行，放在 while(1) 中
@param   void
@return  void
******************************************************************************/
void shell_run(void)
{
    shell_task();
}
