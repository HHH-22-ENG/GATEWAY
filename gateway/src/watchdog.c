#include "watchdog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/select.h>
#include <time.h>
#include <pthread.h>

#define WD_HEARTBEAT_INTERVAL 3
#define WD_TIMEOUT            15

static int g_wd_pipe_w = -1;
static int g_wd_pipe_r = -1;
static pid_t g_child_pid = 0;
static volatile int g_wd_running = 1;

/* ─── 子进程：心跳线程 ─── */

static void *heartbeat_thread(void *arg) {
    (void)arg;
    while (g_wd_running) {
        sleep(WD_HEARTBEAT_INTERVAL);
        if (g_wd_pipe_w >= 0) {
            char c = 'B';
            write(g_wd_pipe_w, &c, 1);
        }
    }
    return NULL;
}

void Watchdog_Heartbeat(void) {
}

/* ─── 父进程信号处理 ─── */

static void sig_wd_handler(int sig) {
    if (sig == SIGINT || sig == SIGTERM)
        g_wd_running = 0;
}

/* ─── 主接口 ─── */

int Watchdog_Fork(void) {
    int pipefd[2];
    if (pipe(pipefd) < 0) {
        perror("watchdog pipe");
        return -1;
    }

    g_child_pid = fork();
    if (g_child_pid < 0) {
        perror("watchdog fork");
        close(pipefd[0]);
        close(pipefd[1]);
        return -1;
    }

    if (g_child_pid == 0) {
        /* ═══ 子进程 ═══ */
        g_wd_pipe_w = pipefd[1];
        close(pipefd[0]);

        g_wd_running = 1;
        pthread_t tid;
        pthread_create(&tid, NULL, heartbeat_thread, NULL);
        pthread_detach(tid);

        return 0;  /* 子进程继续运行网关 */
    }

    /* ═══ 父进程（看门狗） ═══ */
    g_wd_pipe_r = pipefd[0];
    close(pipefd[1]);

    signal(SIGINT, sig_wd_handler);
    signal(SIGTERM, sig_wd_handler);

    printf("[Watchdog] 看门狗守护进程启动 (PID=%d, 子进程=%d)\n", getpid(), g_child_pid);
    printf("[Watchdog] 心跳=%ds, 超时=%ds\n", WD_HEARTBEAT_INTERVAL, WD_TIMEOUT);
    printf("[Watchdog] 子进程异常退出将自动重启\n");
    fflush(stdout);

    int restart_count = 0;

    while (g_wd_running) {
        time_t last_heartbeat = time(NULL);

        while (g_wd_running) {
            struct timeval tv;
            tv.tv_sec = WD_HEARTBEAT_INTERVAL * 2;
            tv.tv_usec = 0;

            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(g_wd_pipe_r, &fds);

            int ret = select(g_wd_pipe_r + 1, &fds, NULL, NULL, &tv);
            if (!g_wd_running) break;

            if (ret > 0 && FD_ISSET(g_wd_pipe_r, &fds)) {
                char buf[64];
                int n = read(g_wd_pipe_r, buf, sizeof(buf));
                if (n > 0) {
                    last_heartbeat = time(NULL);
                } else {
                    break;  /* 管道关闭 = 子进程退出 */
                }
            } else if (ret == 0) {
                time_t now = time(NULL);
                if (now - last_heartbeat >= WD_TIMEOUT) {
                    printf("[Watchdog] 心跳超时 (%lds)，杀死子进程 %d\n",
                           (long)(now - last_heartbeat), g_child_pid);
                    kill(g_child_pid, SIGKILL);
                    break;
                }
            }
        }

        int status;
        waitpid(g_child_pid, &status, 0);

        int normal_exit = 0;
        if (WIFEXITED(status)) {
            int code = WEXITSTATUS(status);
            printf("[Watchdog] 子进程正常退出 (code=%d)\n", code);
            if (code == 0) normal_exit = 1;
        } else if (WIFSIGNALED(status)) {
            printf("[Watchdog] 子进程被信号 %d 终止\n", WTERMSIG(status));
        }

        if (normal_exit || !g_wd_running) break;

        restart_count++;
        printf("[Watchdog] 3 秒后重启 (已重启 %d 次)\n", restart_count);
        sleep(3);

        g_child_pid = fork();
        if (g_child_pid < 0) break;

        if (g_child_pid == 0) {
            g_wd_pipe_w = pipefd[1];
            close(g_wd_pipe_r);

            pthread_t tid;
            pthread_create(&tid, NULL, heartbeat_thread, NULL);
            pthread_detach(tid);

            printf("[Watchdog] 子进程已重启 (PID=%d, 第 %d 次)\n", getpid(), restart_count);
            return 0;
        }

        printf("[Watchdog] 新子进程 PID=%d\n", g_child_pid);
    }

    close(g_wd_pipe_r);
    printf("[Watchdog] 看门狗退出 (总重启=%d)\n", restart_count);
    return 1;  /* 父进程返回 >0，main() 将 exit */
}
