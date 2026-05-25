#ifndef WATCHDOG_H
#define WATCHDOG_H

/* 在 main() 早期调用。返回：
 *   0 = 继续以子进程（网关）运行
 *  >0 = 父进程（看门狗），此进程应退出 */
int Watchdog_Fork(void);

/* 子进程周期调用此函数发送心跳 */
void Watchdog_Heartbeat(void);

#endif
