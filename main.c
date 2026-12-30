/******************************************************************************************
@copyright 2019-2026
@file      main.c
@version   V1.0
@brief     Shell 命令测试
@warning   无
@remarks
  内置命令:
  - help     : 显示可用命令列表
  - version  : 显示固件版本信息
  - reboot   : 软件复位
  - status   : 显示系统状态
  - uptime   : 显示系统运行时间

  1.version V1.0    author nkj   date 2026.08.16
    modification    建立文件
*******************************************************************************************/

#include "shell.h"


void main(void)
{
    shell_init();
    
    while(1)
    {
        shell_run();
    }
}


