/*
 * Pit Crew local browser bridge.
 * The C simulation and HTTP bridge are one executable. No Node.js, npm,
 * Electron, Emscripten, Python, or separately installed web server is needed.
 */
#ifndef _WIN32
    #define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <stdarg.h>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <windows.h>
    typedef SOCKET socket_t;
    #define CLOSE_SOCKET closesocket
    #define SOCKET_ERROR_CODE SOCKET_ERROR
#else
    #include <unistd.h>
    #include <errno.h>
    #include <signal.h>
    #include <sys/time.h>
    #include <sys/types.h>
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    typedef int socket_t;
    #define INVALID_SOCKET (-1)
    #define CLOSE_SOCKET close
    #define SOCKET_ERROR_CODE (-1)
#endif

#include "pitcrew.h"

#define PORT 8765
#define REQUEST_BUFFER_SIZE 16384
#define STATE_BUFFER_SIZE 65536

static char state_buffer[STATE_BUFFER_SIZE];

static const char *skip_ws(const char *p)
{
    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

static const char *find_json_key_value(const char *json, const char *key)
{
    size_t key_len = strlen(key);
    const char *p = json;
    int in_string = 0;

    while (*p != '\0') {
        if (*p == '\\' && in_string && p[1] != '\0') {
            p += 2;
            continue;
        }
        if (*p == '"') {
            if (!in_string) {
                const char *start = p + 1;
                if (strncmp(start, key, key_len) == 0 && start[key_len] == '"') {
                    const char *after = skip_ws(start + key_len + 1);
                    if (*after == ':') {
                        return skip_ws(after + 1);
                    }
                }
            }
            in_string = !in_string;
        }
        p++;
    }
    return NULL;
}

static int json_get_string(const char *json, const char *key, char *out, size_t out_size)
{
    const char *p = find_json_key_value(json, key);
    size_t len = 0;

    if (p == NULL || *p != '"' || out_size == 0) {
        return 0;
    }

    p++;
    while (*p != '\0' && *p != '"' && len + 1 < out_size) {
        if (*p == '\\' && p[1] != '\0') {
            p++;
        }
        out[len++] = *p++;
    }

    if (*p != '"') {
        return 0;
    }

    out[len] = '\0';
    return 1;
}

static int json_get_int(const char *json, const char *key, int *out_value)
{
    const char *p = find_json_key_value(json, key);
    char *end = NULL;
    long value;

    if (p == NULL || (*p != '-' && !isdigit((unsigned char)*p))) {
        return 0;
    }

    value = strtol(p, &end, 10);
    if (end == p) {
        return 0;
    }

    *out_value = (int)value;
    return 1;
}

/* Returns HTTP status: 200 on success, 400 on invalid action/parameters. */
static int process_command(const char *json)
{
    char action[32];

    if (!json_get_string(json, "action", action, sizeof(action))) {
        return 400;
    }

    if (strcmp(action, "start") == 0) {
        sim_start();
        return 200;
    }
    if (strcmp(action, "pause") == 0) {
        sim_pause();
        return 200;
    }
    if (strcmp(action, "tick") == 0) {
        /* Step exactly one tick without changing the running/paused flag. */
        sim_step();
        return 200;
    }
    if (strcmp(action, "add") == 0) {
        sim_add_driver();
        return 200;
    }
    if (strcmp(action, "undo") == 0) {
        sim_undo();
        return 200;
    }
    if (strcmp(action, "reset") == 0) {
        sim_reset();
        return 200;
    }
    if (strcmp(action, "request") == 0) {
        int pickup = -1;
        int drop = -1;

        if (!json_get_int(json, "pickup", &pickup) ||
            !json_get_int(json, "drop", &drop)) {
            return 400;
        }

        /* Execute manual ride immediately without starting the tick simulation. */
        return sim_manual_dispatch(pickup, drop) ? 200 : 400;
    }

    return 400;
}

static int append_fmt(char *buf, size_t size, size_t *used, const char *fmt, ...)
{
    va_list args;
    int written;

    if (*used >= size) {
        return 0;
    }

    va_start(args, fmt);
    written = vsnprintf(buf + *used, size - *used, fmt, args);
    va_end(args);

    if (written < 0 || (size_t)written >= size - *used) {
        return 0;
    }

    *used += (size_t)written;
    return 1;
}

static int append_json_escaped(char *buf, size_t size, size_t *used, const char *src)
{
    for (const unsigned char *p = (const unsigned char *)src; *p != '\0'; p++) {
        if (*p == '"' || *p == '\\') {
            if (!append_fmt(buf, size, used, "\\%c", (char)*p)) return 0;
        } else if (*p == '\n') {
            if (!append_fmt(buf, size, used, "\\n")) return 0;
        } else if (*p == '\r') {
            if (!append_fmt(buf, size, used, "\\r")) return 0;
        } else if (*p == '\t') {
            if (!append_fmt(buf, size, used, "\\t")) return 0;
        } else if (*p < 0x20) {
            if (!append_fmt(buf, size, used, "\\u%04x", (unsigned int)*p)) return 0;
        } else {
            if (*used + 1 >= size) return 0;
            buf[(*used)++] = (char)*p;
            buf[*used] = '\0';
        }
    }
    return 1;
}

static const char *build_state_json(void)
{
    Stats stats;
    Driver drivers[MAX_DRIVERS];
    Ride active[128];
    Ride history[128];
    ActivityLog logs[MAX_ACTIVITY_LOGS];
    int driver_count;
    int active_count;
    int history_count;
    int log_count;
    size_t used = 0;
    size_t cap = sizeof(state_buffer);

    sim_get_stats(&stats);
    driver_count = sim_get_drivers(drivers, MAX_DRIVERS);
    active_count = sim_get_active(active, 128);
    history_count = sim_get_history(history, 128);
    log_count = sim_get_logs(logs, MAX_ACTIVITY_LOGS);

    if (!append_fmt(state_buffer, cap, &used,
        "{\"stats\":{\"tick\":%d,\"arrivals\":%d,\"assigned\":%d,"
        "\"completed\":%d,\"queued\":%d,\"drivers\":%d,\"active\":%d,"
        "\"undo\":%d,\"logs\":%d,\"running\":%s,\"surgePercent\":%d,\"serverTime\":%lld},\"drivers\":[",
        stats.tick, stats.arrivals, stats.assigned, stats.completed,
        stats.queued, stats.driver_count, stats.active_count,
        stats.undo_count, stats.log_count,
        stats.running ? "true" : "false", stats.surge_percent,
        (long long)time(NULL))) {
        return "{}";
    }

    for (int i = 0; i < driver_count; i++) {
        if (!append_fmt(state_buffer, cap, &used,
                "%s{\"id\":%d,\"node\":%d,\"place\":\"",
                i == 0 ? "" : ",", drivers[i].id, drivers[i].node) ||
            !append_json_escaped(state_buffer, cap, &used, sim_place(drivers[i].node)) ||
            !append_fmt(state_buffer, cap, &used,
                "\",\"busy\":%s,\"trips\":%d,\"lastFrom\":%d,\"lastTo\":%d}",
                drivers[i].busy ? "true" : "false",
                drivers[i].trips_completed, drivers[i].last_from, drivers[i].last_to)) {
            return "{}";
        }
    }

    if (!append_fmt(state_buffer, cap, &used, "],\"activeRides\":[")) {
        return "{}";
    }

    for (int i = 0; i < active_count; i++) {
        if (!append_fmt(state_buffer, cap, &used,
            "%s{\"id\":%d,\"driver\":%d,\"from\":%d,\"to\":%d,\"remaining\":%d}",
            i == 0 ? "" : ",", active[i].id, active[i].driver_id,
            active[i].from, active[i].to, active[i].remaining)) {
            return "{}";
        }
    }

    if (!append_fmt(state_buffer, cap, &used, "],\"history\":[")) {
        return "{}";
    }

    for (int i = 0; i < history_count && i < 20; i++) {
        if (!append_fmt(state_buffer, cap, &used,
            "%s{\"id\":%d,\"driver\":%d,\"from\":%d,\"to\":%d,\"manual\":%s}",
            i == 0 ? "" : ",", history[i].id, history[i].driver_id,
            history[i].from, history[i].to, history[i].manual ? "true" : "false")) {
            return "{}";
        }
    }

    if (!append_fmt(state_buffer, cap, &used, "],\"logs\":[")) {
        return "{}";
    }

    for (int i = 0; i < log_count; i++) {
        if (!append_fmt(state_buffer, cap, &used,
                "%s{\"id\":%d,\"tick\":%d,\"timestamp\":%lld,\"category\":\"",
                i == 0 ? "" : ",", logs[i].id, logs[i].tick, logs[i].timestamp) ||
            !append_json_escaped(state_buffer, cap, &used, logs[i].category) ||
            !append_fmt(state_buffer, cap, &used, "\",\"message\":\"") ||
            !append_json_escaped(state_buffer, cap, &used, logs[i].message) ||
            !append_fmt(state_buffer, cap, &used, "\"}")) {
            return "{}";
        }
    }

    if (!append_fmt(state_buffer, cap, &used, "]}")) {
        return "{}";
    }

    return state_buffer;
}

static int send_all(socket_t client, const char *data, size_t length)
{
    size_t sent = 0;

    while (sent < length) {
        int amount = send(client, data + sent, (int)(length - sent), 0);

        if (amount <= 0) {
            return 0;
        }

        sent += (size_t)amount;
    }

    return 1;
}

static void send_response(socket_t client, int status, const char *type,
                          const char *body, size_t body_length)
{
    char header[512];
    const char *status_text = status == 200 ? "OK" :
                              status == 404 ? "Not Found" :
                              status == 405 ? "Method Not Allowed" : "Bad Request";
    int header_length = snprintf(
        header,
        sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %lu\r\n"
        "Connection: close\r\n"
        "Cache-Control: no-store\r\n"
        "Access-Control-Allow-Origin: *\r\n\r\n",
        status,
        status_text,
        type,
        (unsigned long)body_length
    );

    send_all(client, header, (size_t)header_length);
    send_all(client, body, body_length);
}

static int eq_ignore_case(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static const char *content_type(const char *path)
{
    const char *extension = strrchr(path, '.');

    if (extension == NULL) return "application/octet-stream";
    if (eq_ignore_case(extension, ".html")) return "text/html; charset=utf-8";
    if (eq_ignore_case(extension, ".css")) return "text/css; charset=utf-8";
    if (eq_ignore_case(extension, ".js")) return "application/javascript; charset=utf-8";
    if (eq_ignore_case(extension, ".json")) return "application/json; charset=utf-8";
    if (eq_ignore_case(extension, ".csv")) return "text/csv; charset=utf-8";
    if (eq_ignore_case(extension, ".txt")) return "text/plain; charset=utf-8";
    if (eq_ignore_case(extension, ".png")) return "image/png";
    if (eq_ignore_case(extension, ".svg")) return "image/svg+xml";
    if (eq_ignore_case(extension, ".ico")) return "image/x-icon";
    return "application/octet-stream";
}

static int has_unsafe_path(const char *path)
{
    if (strstr(path, "..") != NULL || strchr(path, '\\') != NULL) {
        return 1;
    }
    for (const char *p = path; *p != '\0'; p++) {
        if (p[0] == '%' && p[1] == '2' && (p[2] == 'e' || p[2] == 'E')) {
            return 1;
        }
    }
    return 0;
}

static int parse_content_length(const char *headers, const char *header_end)
{
    static const char key[] = "content-length:";
    size_t key_len = sizeof(key) - 1;
    const char *line = headers;

    while (line < header_end) {
        int match = 1;
        for (size_t i = 0; i < key_len; i++) {
            if (line + i >= header_end ||
                tolower((unsigned char)line[i]) != (unsigned char)key[i]) {
                match = 0;
                break;
            }
        }
        if (match) {
            const char *val = skip_ws(line + key_len);
            long parsed = strtol(val, NULL, 10);
            if (parsed < 0 || parsed > REQUEST_BUFFER_SIZE) {
                return -1;
            }
            return (int)parsed;
        }
        const char *next = strstr(line, "\r\n");
        if (next == NULL || next >= header_end) {
            break;
        }
        line = next + 2;
    }

    return 0;
}

static void serve_file(socket_t client, const char *url_path)
{
    char file_path[512];
    FILE *file;
    long file_size;
    char *contents;
    const char *relative = url_path;

    if (has_unsafe_path(relative)) {
        send_response(client, 400, "text/plain", "Invalid path", 12);
        return;
    }

    if (strcmp(relative, "/") == 0) {
        relative = "/frontend/index.html";
    } else if (strncmp(relative, "/frontend/", 10) != 0) {
        snprintf(file_path, sizeof(file_path), "./frontend%.490s", relative);
        goto open_file;
    }

    snprintf(file_path, sizeof(file_path), ".%.500s", relative);

open_file:
    file = fopen(file_path, "rb");
    if (file == NULL) {
        send_response(client, 404, "text/plain", "File not found", 14);
        return;
    }

    fseek(file, 0, SEEK_END);
    file_size = ftell(file);
    rewind(file);
    if (file_size < 0 || file_size > 8 * 1024 * 1024) {
        fclose(file);
        send_response(client, 400, "text/plain", "File too large", 14);
        return;
    }

    contents = (char *)malloc((size_t)file_size + 1);
    if (contents == NULL) {
        fclose(file);
        send_response(client, 400, "text/plain", "Out of memory", 13);
        return;
    }

    if (fread(contents, 1, (size_t)file_size, file) != (size_t)file_size) {
        free(contents);
        fclose(file);
        send_response(client, 400, "text/plain", "Read failed", 11);
        return;
    }

    fclose(file);
    send_response(client, 200, content_type(file_path), contents, (size_t)file_size);
    free(contents);
}

static void handle_client(socket_t client)
{
    char request[REQUEST_BUFFER_SIZE];
    int received;
    char method[8] = {0};
    char url[512] = {0};
    char *body;

    received = 0;
    request[0] = '\0';

    for (;;) {
        int amount;
        char *header_end;
        int expected_body = 0;
        int actual_body = 0;

        if ((size_t)received >= sizeof(request) - 1) {
            return;
        }

        amount = recv(client, request + received,
                      (int)(sizeof(request) - 1 - (size_t)received), 0);
        if (amount <= 0) {
            return;
        }

        received += amount;
        request[received] = '\0';
        header_end = strstr(request, "\r\n\r\n");

        if (header_end == NULL) {
            continue;
        }

        expected_body = parse_content_length(request, header_end);
        if (expected_body < 0) {
            send_response(client, 400, "application/json", "{\"error\":\"invalid content-length\"}", 34);
            return;
        }

        actual_body = received - (int)(header_end + 4 - request);
        if (actual_body >= expected_body) {
            break;
        }
    }

    if (sscanf(request, "%7s %511s", method, url) != 2) {
        send_response(client, 400, "text/plain", "Bad request", 11);
        return;
    }

    /* Strip URL query string so /api/state?t=... or /style.css?v=... routes cleanly. */
    {
        char *query = strchr(url, '?');
        if (query != NULL) {
            *query = '\0';
        }
    }

    if (strcmp(method, "GET") == 0 && strcmp(url, "/healthz") == 0) {
        const char *ok = "{\"status\":\"ok\"}";
        send_response(client, 200, "application/json; charset=utf-8", ok, strlen(ok));
        return;
    }

    if (strcmp(method, "GET") == 0 && strcmp(url, "/api/state") == 0) {
        const char *state = build_state_json();
        send_response(client, 200, "application/json; charset=utf-8", state, strlen(state));
        return;
    }

    if (strcmp(method, "POST") == 0 && strcmp(url, "/api/command") == 0) {
        int status;
        body = strstr(request, "\r\n\r\n");
        if (body == NULL) {
            send_response(client, 400, "application/json", "{\"error\":\"missing body\"}", 24);
            return;
        }

        body += 4;
        status = process_command(body);
        if (status != 200) {
            send_response(client, status, "application/json", "{\"error\":\"invalid command\"}", 27);
            return;
        }
        {
            const char *state = build_state_json();
            send_response(client, 200, "application/json; charset=utf-8", state, strlen(state));
        }
        return;
    }

    if (strcmp(method, "GET") == 0) {
        serve_file(client, url);
        return;
    }

    send_response(client, 404, "text/plain", "Not found", 9);
}

int main(void)
{
    socket_t server;
    struct sockaddr_in address;
    int reuse = 1;
    int port = PORT;
    int bind_all = 0;

    {
        const char *port_env = getenv("PORT");
        if (port_env != NULL && port_env[0] != '\0') {
            int parsed = atoi(port_env);
            if (parsed > 0 && parsed <= 65535) {
                port = parsed;
                bind_all = 1;
            }
        }
    }

#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        fprintf(stderr, "Winsock initialization failed.\n");
        return 1;
    }
#else
    /* Ignore SIGPIPE so a client closing its tab mid-response never kills the server. */
    signal(SIGPIPE, SIG_IGN);
    bind_all = 1;
#endif

    srand((unsigned int)time(NULL));
    sim_init();

    server = socket(AF_INET, SOCK_STREAM, 0);
    if (server == INVALID_SOCKET) {
        fprintf(stderr, "Could not create browser bridge socket.\n");
        return 1;
    }

    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse));
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = bind_all ? htonl(INADDR_ANY) : htonl(INADDR_LOOPBACK);
    address.sin_port = htons((unsigned short)port);

    if (bind(server, (struct sockaddr *)&address, sizeof(address)) == SOCKET_ERROR_CODE) {
        fprintf(stderr, "Port %d is already in use. Close the other Pit Crew window.\n", port);
        CLOSE_SOCKET(server);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    if (listen(server, 64) == SOCKET_ERROR_CODE) {
        fprintf(stderr, "Could not start the browser bridge.\n");
        CLOSE_SOCKET(server);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    printf("Pit Crew is ready at http://%s:%d\n", bind_all ? "0.0.0.0" : "127.0.0.1", port);
    fflush(stdout);

    for (;;) {
        socket_t client = accept(server, NULL, NULL);
        if (client == INVALID_SOCKET) {
            continue;
        }
#ifdef _WIN32
        {
            DWORD rcv_timeout = 2000;
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char *)&rcv_timeout, sizeof(rcv_timeout));
        }
#else
        {
            struct timeval rcv_timeout = { 2, 0 };
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &rcv_timeout, sizeof(rcv_timeout));
        }
#endif
        handle_client(client);
        CLOSE_SOCKET(client);
    }

    CLOSE_SOCKET(server);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
