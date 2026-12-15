#ifdef _WIN32
  #define _WIN32_WINNT 0x0601
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET socket_t;
  #define CLOSE_SOCKET(s) closesocket(s)
  #define INVALID_SOCK INVALID_SOCKET
#else
  #include <arpa/inet.h>
  #include <netinet/in.h>
  #include <signal.h>
  #include <sys/socket.h>
  #include <unistd.h>
  typedef int socket_t;
  #define CLOSE_SOCKET(s) close(s)
  #define INVALID_SOCK (-1)
#endif

#include "dsa.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_PORT 8080
#define REQ_BUF_SIZE 16384
#define RESP_BUF_SIZE 131072

static RailSystem g_sys;

/* ---------------- Minimal JSON Body Field Extractors ---------------- */

static bool json_get_string(const char *json, const char *key, char *out, size_t cap) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(json, pattern);
    if (!p) return false;
    p += strlen(pattern);
    while (*p && (*p == ' ' || *p == '\t' || *p == ':')) p++;
    if (*p != '"') return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < cap) {
        if (*p == '\\' && *(p + 1)) {
            p++;
        }
        out[i++] = *p++;
    }
    out[i] = '\0';
    return true;
}

static bool json_get_int(const char *json, const char *key, int *out) {
    char pattern[64];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *p = strstr(json, pattern);
    if (!p) return false;
    p += strlen(pattern);
    while (*p && (*p == ' ' || *p == '\t' || *p == ':' || *p == '"')) p++;
    if (!*p || (!isdigit((unsigned char)*p) && *p != '-')) return false;
    *out = atoi(p);
    return true;
}

/* ---------------- HTTP Response Helpers ---------------- */

static void send_all(socket_t client, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = send(client, data + sent, (int)(len - sent), 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
}

static void send_response(socket_t client, int status_code, const char *status_text,
                          const char *content_type, const char *body, size_t body_len) {
    char header[512];
    int hlen = snprintf(header, sizeof(header),
                        "HTTP/1.1 %d %s\r\n"
                        "Content-Type: %s\r\n"
                        "Content-Length: %zu\r\n"
                        "Access-Control-Allow-Origin: *\r\n"
                        "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
                        "Access-Control-Allow-Headers: Content-Type\r\n"
                        "Cache-Control: no-store\r\n"
                        "Connection: close\r\n\r\n",
                        status_code, status_text, content_type, body_len);
    if (hlen > 0) send_all(client, header, (size_t)hlen);
    if (body && body_len > 0) send_all(client, body, body_len);
}

static void send_json(socket_t client, int status_code, const char *status_text, const char *json) {
    send_response(client, status_code, status_text, "application/json; charset=utf-8",
                  json, strlen(json));
}

static void serve_static_file(socket_t client, const char *filepath, const char *content_type) {
    FILE *fp = fopen(filepath, "rb");
    if (!fp) {
        const char *msg = "{\"error\":\"Static file not found. Run server from project root.\"}";
        send_json(client, 404, "Not Found", msg);
        return;
    }
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize < 0 || fsize > 2 * 1024 * 1024) {
        fclose(fp);
        send_json(client, 500, "Internal Server Error", "{\"error\":\"File too large\"}");
        return;
    }
    char *buf = (char *)malloc((size_t)fsize + 1);
    if (!buf) {
        fclose(fp);
        send_json(client, 500, "Internal Server Error", "{\"error\":\"Memory allocation failed\"}");
        return;
    }
    size_t read_n = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);
    send_response(client, 200, "OK", content_type, buf, read_n);
    free(buf);
}

/* ---------------- HTTP Request Router ---------------- */

static void handle_client(socket_t client) {
    char *req = (char *)calloc(1, REQ_BUF_SIZE);
    char *resp = (char *)malloc(RESP_BUF_SIZE);
    if (!req || !resp) {
        free(req);
        free(resp);
        return;
    }

    int total = 0;
    int header_end = -1;
    int content_length = 0;

    while (total < REQ_BUF_SIZE - 1) {
        int n = recv(client, req + total, REQ_BUF_SIZE - 1 - total, 0);
        if (n <= 0) break;
        total += n;
        req[total] = '\0';

        if (header_end < 0) {
            char *sep = strstr(req, "\r\n\r\n");
            if (sep) {
                header_end = (int)(sep - req) + 4;
                char *cl = strstr(req, "Content-Length:");
                if (!cl) cl = strstr(req, "content-length:");
                if (cl && cl < sep) {
                    content_length = atoi(cl + 15);
                }
            }
        }
        if (header_end >= 0 && total >= header_end + content_length) {
            break;
        }
    }

    if (total <= 0) {
        free(req);
        free(resp);
        return;
    }

    char method[16] = {0};
    char path[256] = {0};
    if (sscanf(req, "%15s %255s", method, path) != 2) {
        send_json(client, 400, "Bad Request", "{\"error\":\"Malformed HTTP request\"}");
        free(req);
        free(resp);
        return;
    }

    const char *body = (header_end >= 0) ? (req + header_end) : "";

    /* CORS Preflight */
    if (strcmp(method, "OPTIONS") == 0) {
        send_response(client, 204, "No Content", "text/plain", "", 0);
    }
    /* Static Frontend Routes */
    else if (strcmp(method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
        serve_static_file(client, "frontend/index.html", "text/html; charset=utf-8");
    }
    else if (strcmp(method, "GET") == 0 && strcmp(path, "/styles.css") == 0) {
        serve_static_file(client, "frontend/styles.css", "text/css; charset=utf-8");
    }
    else if (strcmp(method, "GET") == 0 && strcmp(path, "/app.js") == 0) {
        serve_static_file(client, "frontend/app.js", "application/javascript; charset=utf-8");
    }
    /* API: Full System State */
    else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/state") == 0) {
        rail_state_to_json(&g_sys, resp, RESP_BUF_SIZE);
        send_json(client, 200, "OK", resp);
    }
    /* API: Book Ticket */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/book") == 0) {
        int train_id = 1;
        int age = 25;
        char name[MAX_NAME_LEN] = {0};
        char gender[16] = "M";
        char berth_str[24] = "ANY";

        json_get_int(body, "train_id", &train_id);
        json_get_string(body, "passenger_name", name, sizeof(name));
        json_get_int(body, "age", &age);
        json_get_string(body, "gender", gender, sizeof(gender));
        json_get_string(body, "berth_pref", berth_str, sizeof(berth_str));

        BookResult r = rail_book_ticket(&g_sys, train_id, name, age, gender, berth_from_string(berth_str));
        if (!r.success) {
            snprintf(resp, RESP_BUF_SIZE, "{\"success\":false,\"error\":\"%s\"}", r.error);
            send_json(client, 400, "Bad Request", resp);
        } else {
            char tjson[1024];
            rail_ticket_to_json(&g_sys, r.ticket, tjson, sizeof(tjson));
            snprintf(resp, RESP_BUF_SIZE, "{\"success\":true,\"ticket\":%s}", tjson);
            send_json(client, 200, "OK", resp);
        }
    }
    /* API: Cancel Ticket & Auto-Promote Waitlist */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/cancel") == 0) {
        int pnr = 0;
        json_get_int(body, "pnr", &pnr);

        CancelResult r = rail_cancel_ticket(&g_sys, pnr);
        if (!r.success) {
            snprintf(resp, RESP_BUF_SIZE, "{\"success\":false,\"error\":\"%s\"}", r.error);
            send_json(client, 400, "Bad Request", resp);
        } else {
            char cjson[1024];
            char pjson[1024];
            rail_ticket_to_json(&g_sys, r.cancelled_ticket, cjson, sizeof(cjson));
            rail_ticket_to_json(&g_sys, r.promoted_ticket, pjson, sizeof(pjson));
            snprintf(resp, RESP_BUF_SIZE,
                     "{\"success\":true,\"cancelled\":%s,\"promoted\":%s}",
                     cjson, pjson);
            send_json(client, 200, "OK", resp);
        }
    }
    /* API: O(1) PNR Hash Lookup */
    else if (strcmp(method, "GET") == 0 && strncmp(path, "/api/pnr", 8) == 0) {
        int pnr = 0;
        const char *q = strstr(path, "pnr=");
        if (q) pnr = atoi(q + 4);

        Ticket *t = rail_lookup_pnr(&g_sys, pnr);
        if (!t) {
            send_json(client, 404, "Not Found", "{\"found\":false,\"error\":\"PNR not found\"}");
        } else {
            char tjson[1024];
            rail_ticket_to_json(&g_sys, t, tjson, sizeof(tjson));
            snprintf(resp, RESP_BUF_SIZE, "{\"found\":true,\"ticket\":%s}", tjson);
            send_json(client, 200, "OK", resp);
        }
    }
    /* API: Reset Simulation */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/reset") == 0) {
        rail_reset(&g_sys);
        send_json(client, 200, "OK", "{\"success\":true}");
    }
    else {
        send_json(client, 404, "Not Found", "{\"error\":\"Endpoint not found\"}");
    }

    free(req);
    free(resp);
}

int main(int argc, char *argv[]) {
    int port = DEFAULT_PORT;
    const char *env_port = getenv("PORT");
    if (env_port && atoi(env_port) > 0) {
        port = atoi(env_port);
    } else if (argc > 1 && atoi(argv[1]) > 0) {
        port = atoi(argv[1]);
    }

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed.\n");
        return 1;
    }
#else
    signal(SIGPIPE, SIG_IGN);
#endif

    rail_init(&g_sys);

    socket_t server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCK) {
        fprintf(stderr, "Failed to create socket.\n");
        return 1;
    }

    int opt = 1;
#ifdef _WIN32
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));
#else
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((unsigned short)port);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "Bind failed on port %d. Is another instance running?\n", port);
        CLOSE_SOCKET(server_fd);
        return 1;
    }

    if (listen(server_fd, 16) < 0) {
        fprintf(stderr, "Listen failed.\n");
        CLOSE_SOCKET(server_fd);
        return 1;
    }

    printf("==================================================\n");
    printf("  RailReserve C11 DSA Backend Server Running\n");
    printf("  Open in browser: http://localhost:%d\n", port);
    printf("  Press Ctrl+C to stop.\n");
    printf("==================================================\n");
    fflush(stdout);

    while (1) {
        struct sockaddr_in client_addr;
#ifdef _WIN32
        int client_len = sizeof(client_addr);
#else
        socklen_t client_len = sizeof(client_addr);
#endif
        socket_t client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd == INVALID_SOCK) continue;
        handle_client(client_fd);
        CLOSE_SOCKET(client_fd);
    }

    CLOSE_SOCKET(server_fd);
    rail_free(&g_sys);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
