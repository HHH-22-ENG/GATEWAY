#include "http_handler.h"
#include "utils.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#define MAX_BODY (16 * 1024)

static char g_resp_buf[MAX_BODY];

static const char *resp_ok(const char *body) {
    int n = snprintf(g_resp_buf, sizeof(g_resp_buf),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/json\r\n"
        "Connection: close\r\n"
        "Content-Length: %zu\r\n"
        "\r\n"
        "%s",
        strlen(body), body);
    return (n >= (int)sizeof(g_resp_buf)) ? NULL : g_resp_buf;
}

static const char *resp_not_found(void) {
    return resp_ok("{\"code\":404,\"message\":\"not found\"}");
}

static void route_latest(int fd, HttpContext_t *ctx) {
    char body[1024];
    if (ctx->ring) {
        uint8_t data[256];
        int n = RingBuffer_Get(ctx->ring, data, sizeof(data));
        snprintf(body, sizeof(body),
            "{\"code\":0,\"message\":\"ok\",\"data\":{\"timestamp\":%llu,\"raw_len\":%d}}",
            (unsigned long long)Utils_GetTimeMs(), n > 0 ? n : 0);
    } else {
        snprintf(body, sizeof(body),
            "{\"code\":0,\"message\":\"ok\",\"data\":{\"timestamp\":%llu,\"info\":\"no ringbuf\"}}",
            (unsigned long long)Utils_GetTimeMs());
    }
    const char *resp = resp_ok(body);
    if (resp) write(fd, resp, strlen(resp));
}

static void route_status(int fd, HttpContext_t *ctx) {
    char body[1024];
    int db_ok = (ctx && ctx->db && ctx->db->db) ? 1 : 0;
    snprintf(body, sizeof(body),
        "{\"code\":0,\"message\":\"ok\",\"data\":{"
        "\"device\":\"RK3566 Edge Gateway\","
        "\"version\":\"0.3\","
        "\"uptime\":%llu,"
        "\"db_ready\":%d"
        "}}",
        (unsigned long long)(Utils_GetTimeMs() / 1000), db_ok);
    const char *resp = resp_ok(body);
    if (resp) write(fd, resp, strlen(resp));
}

static void route_history(int fd, HttpContext_t *ctx) {
    if (!ctx || !ctx->db || !ctx->db->db) {
        const char *resp = resp_ok("{\"code\":500,\"message\":\"db not ready\"}");
        if (resp) write(fd, resp, strlen(resp));
        return;
    }

    /* 默认查最近 100 条 */
    int64_t t_end = Utils_GetTimeMs();
    int64_t t_start = 0;
    int limit = 100;

    DataResult_t result = SqliteStorage_Query(ctx->db, -1, t_start, t_end, limit, 0);

    char body[MAX_BODY];
    int pos = snprintf(body, sizeof(body),
        "{\"code\":0,\"message\":\"ok\",\"data\":{\"count\":%d,\"rows\":[",
        result.count);

    for (int i = 0; i < result.count && pos < (int)sizeof(body) - 128; i++) {
        DataRow_t *r = &result.rows[i];
        pos += snprintf(body + pos, sizeof(body) - pos,
            "%s{\"id\":%lld,\"ts\":%lld,\"type\":%d,\"addr\":%d,\"len\":%d}",
            i > 0 ? "," : "",
            (long long)r->id, (long long)r->timestamp,
            r->type, r->addr, r->payload_len);
    }

    pos += snprintf(body + pos, sizeof(body) - pos, "]}}");

    SqliteStorage_FreeResult(&result);

    const char *resp = resp_ok(body);
    if (resp) write(fd, resp, strlen(resp));
}

static void serve_html(int fd, HttpContext_t *ctx) {
    (void)ctx;
    const char *html =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Connection: close\r\n"
        "\r\n"
        "<!DOCTYPE html>"
        "<html><head>"
        "<title>RK3566 网关</title>"
        "<meta charset=\"utf-8\">"
        "<style>"
        "body{font-family:sans-serif;margin:40px;background:#f5f5f5}"
        "h1{color:#333}"
        "a{display:inline-block;margin:10px 0;padding:10px 20px;"
        "background:#007bff;color:#fff;text-decoration:none;border-radius:4px}"
        "a:hover{background:#0056b3}"
        "</style>"
        "</head><body>"
        "<h1>RK3566 边缘计算网关</h1>"
        "<p>v0.3</p>"
        "<p><a href=\"/api/v1/status\">系统状态</a></p>"
        "<p><a href=\"/api/v1/data/latest\">最新数据</a></p>"
        "<p><a href=\"/api/v1/data/history\">历史数据</a></p>"
        "<p><a href=\"/dashboard\">仪表盘</a></p>"
        "</body></html>";
    write(fd, html, strlen(html));
}

static void route_dashboard(int fd, HttpContext_t *ctx) {
    (void)ctx;
    const char *html =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Connection: close\r\n"
        "\r\n"
        "<!DOCTYPE html>"
        "<html><head>"
        "<title>RK3566 仪表盘</title>"
        "<meta charset=\"utf-8\">"
        "<meta http-equiv=\"refresh\" content=\"5\">"
        "<script src=\"https://cdn.jsdelivr.net/npm/chart.js\"></script>"
        "<style>"
        "body{font-family:sans-serif;margin:20px;background:#f5f5f5}"
        ".card{background:#fff;padding:20px;margin:10px 0;border-radius:8px;box-shadow:0 2px 4px rgba(0,0,0,0.1)}"
        "h1{color:#333;font-size:24px}"
        "h2{color:#555;font-size:18px}"
        ".stat{display:inline-block;margin:10px 20px 10px 0;padding:15px;background:#e9f5ff;border-radius:6px;min-width:150px}"
        ".stat-label{font-size:12px;color:#888}"
        ".stat-value{font-size:24px;font-weight:bold;color:#333}"
        "canvas{max-height:300px}"
        "</style>"
        "</head><body>"
        "<h1>RK3566 边缘计算网关 — 仪表盘</h1>"
        "<div class=\"card\">"
        "<div class=\"stat\"><div class=\"stat-label\">状态</div><div class=\"stat-value\" id=\"status\">加载中...</div></div>"
        "<div class=\"stat\"><div class=\"stat-label\">运行时间</div><div class=\"stat-value\" id=\"uptime\">...</div></div>"
        "<div class=\"stat\"><div class=\"stat-label\">数据总数</div><div class=\"stat-value\" id=\"count\">0</div></div>"
        "</div>"
        "<div class=\"card\">"
        "<h2>实时数据</h2>"
        "<canvas id=\"chart\"></canvas>"
        "</div>"
        "<div class=\"card\">"
        "<h2>最近数据</h2>"
        "<pre id=\"raw\" style=\"font-size:12px;max-height:200px;overflow-y:auto\">等待数据...</pre>"
        "</div>"
        "<script>"
        "async function refresh(){"
        "try{"
        "let r=await fetch('/api/v1/status');"
        "let d=await r.json();"
        "if(d.code==0){"
        "document.getElementById('status').textContent=d.data.db_ready?'DB OK':'No DB';"
        "let up=parseInt(d.data.uptime);"
        "let h=Math.floor(up/3600),m=Math.floor((up%3600)/60),s=up%60;"
        "document.getElementById('uptime').textContent=h+'h '+m+'m '+s+'s';"
        "}"
        "}catch(e){}"
        "try{"
        "let r2=await fetch('/api/v1/data/history');"
        "let d2=await r2.json();"
        "if(d2.code==0){"
        "document.getElementById('count').textContent=d2.data.count;"
        "let pre=document.getElementById('raw');"
        "pre.textContent=JSON.stringify(d2.data.rows.slice(0,20),null,2);"
        "}"
        "}catch(e){}"
        "}"
        "setInterval(refresh,5000);refresh();"
        "</script>"
        "</body></html>";
    write(fd, html, strlen(html));
}

void Http_HandleRequest(int client_fd, const char *request, void *ctx) {
    HttpContext_t *hctx = (HttpContext_t *)ctx;

    char method[16], path[512];
    if (sscanf(request, "%15s %511s", method, path) < 2) {
        const char *resp = resp_not_found();
        if (resp) write(client_fd, resp, strlen(resp));
        return;
    }

    if (strcmp(method, "GET") != 0) {
        const char *resp = resp_not_found();
        if (resp) write(client_fd, resp, strlen(resp));
        return;
    }

    if (strcmp(path, "/api/v1/data/latest") == 0)
        route_latest(client_fd, hctx);
    else if (strcmp(path, "/api/v1/status") == 0)
        route_status(client_fd, hctx);
    else if (strcmp(path, "/api/v1/data/history") == 0)
        route_history(client_fd, hctx);
    else if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)
        serve_html(client_fd, hctx);
    else if (strcmp(path, "/dashboard") == 0)
        route_dashboard(client_fd, hctx);
    else {
        const char *resp = resp_not_found();
        if (resp) write(client_fd, resp, strlen(resp));
    }
}
