/******************************************************************************
@copyright 2019-2025
@file      shell.h
@version   V1.0
@brief     Shell 命令行交互模块 - 接口定义
@warning   无
@remarks
  1.version V1.0    author nkj   date 2025.08.16
    modification    建立文件
*******************************************************************************/

#ifndef SHELL__H_
#define SHELL__H_

#include <stdint.h>
#include <stdbool.h>

/*
*******************************************************************************
配置宏
*******************************************************************************
*/

#define SHELL_PROMPT            "root> " /* 提示符             */
#define SHELL_MAX_LINE_LEN      (64U)    /* 命令行输入最大长度 */
#define SHELL_MAX_CMD_NUM       (24U)    /* 最多命令数         */
#define SHELL_MAX_ARGS          (8U)     /* 最多参数个数       */
#define SHELL_MAX_HISTORY       (4U)     /* 历史记录条数       */

#define SHELL_TX_BUFF_SIZE      (128U)   /* 发送缓冲区大小     */
#define SHELL_RX_BUFF_SIZE      (128U)   /* 接收环形队列长度 (中断入队/主循环消费) */

#define SHELL_CMD_BASE_EN       (1U)     /* 内置基础命令开关   */
#define SHELL_CMD_EXTD_EN       (1U)     /* 用户扩展命令开关   */
#define SHELL_CMD_TABCOMP_EN    (1U)     /* 1: 启用Tab补全, 0: 禁用    */
#define SHELL_CMD_HISTORY_EN    (1U)     /* 1: 启用上下翻历史, 0: 禁用 */

/*
*******************************************************************************
类型定义
*******************************************************************************
*/

typedef void (*shellCmdHandler)(uint8_t argc, char* argv[]);

typedef struct
{
    const char*     name;
    const char*     help;
    shellCmdHandler handler;
} ShellCmdDef;

/*
*******************************************************************************
外部函数
*******************************************************************************
*/

void shell_init(void);
void shell_run(void);

void shell_printf(const char* fmt, ...);
bool shell_register_cmd(const char* name, const char* help, shellCmdHandler handler);
bool shell_get_cmd_info(uint8_t index, const char** name, const char** help);

#if SHELL_CMD_EXTD_EN
float shell_atof(const char *str);
uint8_t shell_hex_char(uint8_t c);
uint16_t shell_hex_str2bytes(const char *str, uint8_t *out, uint16_t maxlen);
#endif /* end SHELL_CMD_EXD_EN */

/******************************************************************************
@brief   shell 接收一个字符函数(把该函数放到对应的接口uart/tcp...接收中)
@param   data 接收的数据
@return  返回转换结果
******************************************************************************/
void shell_recv_byte(uint8_t data);

#endif /* SHELL__H_ */

