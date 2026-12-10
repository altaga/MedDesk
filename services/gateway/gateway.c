/*
 * meddesk-gateway: serves the dashboard and a small JSON API from the same origin.
 *
 * Security model (see README.md in this directory):
 *  - listens on the loopback interface only; remote access is through an SSH tunnel;
 *  - two access keys (viewer, operator) exchanged for a server-side session in a __Host- cookie;
 *  - every request is authenticated, then authorized, then validated;
 *  - state-changing requests also need the session's CSRF value and a same-origin request;
 *  - drops root before accepting connections.
 */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include "meddesk/bus.h"
#include "feed.h"
#include "json.h"

#define HEAD_MAX 4096
#define BODY_MAX 512
#define MAX_CONNECTIONS 16
#define MAX_STREAMS 4
#define MAX_SESSIONS 8
#define MAX_FILES 32
#define MAX_FILE_BYTES (2 * 1024 * 1024)
#define READ_DEADLINE_NS 5000000000ull
#define IDLE_NS (30ull * 60 * 1000000000ull)
#define LIFETIME_S (8 * 60 * 60)
#define COOKIE "__Host-md_session"
#define KEY_CHARS 64

typedef enum role { ROLE_NONE = 0, ROLE_VIEWER = 1, ROLE_OPERATOR = 2 } role_t;

typedef struct session {
    char id[KEY_CHARS + 1];
    char csrf[KEY_CHARS + 1];
    role_t role;
    uint64_t created_ns, used_ns;
    double tokens;
    uint64_t refill_ns;
} session_t;

typedef struct asset {
    char path[160];
    const char *type;
    char *data;
    size_t len;
} asset_t;

typedef struct request {
    char method[8];
    char path[160];
    char host[80], origin[96], fetch_site[24], cookie[512], csrf[KEY_CHARS + 1], content_type[48];
    long content_length;
    char body[BODY_MAX + 1];
} request_t;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static session_t sessions[MAX_SESSIONS];
static int connections, streams;
static double login_budget = 5.0;
static uint64_t login_refill_ns;
static char viewer_key[KEY_CHARS + 1], operator_key[KEY_CHARS + 1];
static asset_t assets[MAX_FILES];
static int nassets;

/* ---------------------------------------------------------------- secrets */

static int random_hex(char *out)
{
    unsigned char raw[KEY_CHARS / 2];
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return -1;
    size_t got = 0;
    while (got < sizeof raw) {
        ssize_t n = read(fd, raw + got, sizeof raw - got);
        if (n <= 0 && errno != EINTR) break;
        if (n > 0) got += (size_t)n;
    }
    close(fd);
    if (got != sizeof raw) return -1;
    for (size_t i = 0; i < sizeof raw; i++) snprintf(out + 2 * i, 3, "%02x", raw[i]);
    return 0;
}

/* Reads a key file, creating it with a fresh random key (readable by its owner only) if missing. */
static int load_key(const char *dir, const char *name, char *out)
{
    char path[400];
    snprintf(path, sizeof path, "%s/%s.key", dir, name);
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd >= 0) {
        char key[KEY_CHARS + 2];
        if (random_hex(key) != 0) goto fail;
        key[KEY_CHARS] = '\n';
        if (write(fd, key, KEY_CHARS + 1) != KEY_CHARS + 1 || fsync(fd) != 0) goto fail;
        close(fd);
        fprintf(stderr, "gateway: created %s access key in %s\n", name, path);
    } else if (errno != EEXIST) {
        return -1;
    }
    fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    struct stat st;
    char buf[KEY_CHARS + 4] = { 0 };
    ssize_t n = read(fd, buf, sizeof buf - 1);
    int bad = fstat(fd, &st) != 0 || (st.st_mode & 077) != 0;
    close(fd);
    if (bad || n < KEY_CHARS) {
        fprintf(stderr, "gateway: %s must hold a %d character key and be accessible to its owner only\n",
                path, KEY_CHARS);
        return -1;
    }
    buf[strcspn(buf, "\r\n")] = '\0';
    if (strlen(buf) != KEY_CHARS) return -1;
    memcpy(out, buf, KEY_CHARS + 1);
    return 0;
fail:
    close(fd);
    unlink(path);
    return -1;
}

/* Compares in time that does not depend on where the strings differ. */
static int same_secret(const char *given, const char *real)
{
    size_t n = strlen(given);
    unsigned diff = (unsigned)(n ^ KEY_CHARS);
    for (size_t i = 0; i < KEY_CHARS; i++) diff |= (unsigned char)(i < n ? given[i] : 0) ^ (unsigned char)real[i];
    return diff == 0;
}

/* ---------------------------------------------------------------- sessions and limits */

static void refill(double *tokens, uint64_t *at, double per_second, double burst)
{
    uint64_t now = md_now_ns();
    *tokens += (double)(now - *at) / 1e9 * per_second;
    if (*tokens > burst) *tokens = burst;
    *at = now;
}

/* Returns the live session for an id, or NULL. Call with the lock held. */
static session_t *find_session(const char *id)
{
    uint64_t now = md_now_ns();
    for (int i = 0; i < MAX_SESSIONS; i++) {
        session_t *s = &sessions[i];
        if (s->role == ROLE_NONE || !same_secret(id, s->id)) continue;
        if (now - s->used_ns > IDLE_NS || now - s->created_ns > (uint64_t)LIFETIME_S * 1000000000ull) {
            memset(s, 0, sizeof *s);
            return NULL;
        }
        return s;
    }
    return NULL;
}

static session_t *new_session(role_t role)
{
    session_t *slot = &sessions[0];
    for (int i = 0; i < MAX_SESSIONS; i++) {
        if (sessions[i].role == ROLE_NONE) {
            slot = &sessions[i];
            break;
        }
        if (sessions[i].used_ns < slot->used_ns) slot = &sessions[i];
    }
    memset(slot, 0, sizeof *slot);
    if (random_hex(slot->id) != 0 || random_hex(slot->csrf) != 0) return NULL;
    slot->role = role;
    slot->created_ns = slot->used_ns = slot->refill_ns = md_now_ns();
    slot->tokens = 20;
    return slot;
}

static void cookie_value(const char *header, char *out, size_t size)
{
    out[0] = '\0';
    size_t name = strlen(COOKIE);
    for (const char *p = header; p && *p;) {
        while (*p == ' ') p++;
        const char *end = strchr(p, ';');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len > name && !strncmp(p, COOKIE, name) && p[name] == '=') {
            size_t v = len - name - 1;
            if (v < size) {
                memcpy(out, p + name + 1, v);
                out[v] = '\0';
            }
            return;
        }
        p = end ? end + 1 : NULL;
    }
}

/* ---------------------------------------------------------------- HTTP */

static int send_all(int fd, const char *p, size_t n)
{
    while (n) {
        ssize_t w = send(fd, p, n, 0);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            return -1;
        }
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

#define SECURITY_HEADERS \
    "X-Content-Type-Options: nosniff\r\n" \
    "Referrer-Policy: no-referrer\r\n" \
    "Cross-Origin-Opener-Policy: same-origin\r\n" \
    "Cross-Origin-Resource-Policy: same-origin\r\n" \
    "Content-Security-Policy: default-src 'self'; object-src 'none'; base-uri 'none'; " \
    "frame-ancestors 'none'; form-action 'self'\r\n"

static void respond(int fd, const char *status, const char *type, const char *extra, const char *body, size_t len)
{
    char head[1024];
    int n = snprintf(head, sizeof head,
                     "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n"
                     "Cache-Control: no-store\r\n" SECURITY_HEADERS "%s\r\n",
                     status, type, len, extra ? extra : "");
    if (n > 0 && (size_t)n < sizeof head && send_all(fd, head, (size_t)n) == 0 && len) send_all(fd, body, len);
}

static void reply_json(int fd, const char *status, const char *extra, const char *json)
{
    respond(fd, status, "application/json", extra, json, strlen(json));
}

static void error(int fd, const char *status, const char *code)
{
    char body[80];
    snprintf(body, sizeof body, "{\"error\":\"%s\"}", code);
    reply_json(fd, status, NULL, body);
}

/* Request metadata only: never headers, cookies, keys or bodies. */
static void audit(const char *route, const char *outcome, role_t role)
{
    static const char *const names[] = { "anonymous", "viewer", "operator" };
    fprintf(stderr, "gateway: %.3f %s %s role=%s\n", (double)md_now_ns() / 1e9, route, outcome, names[role]);
}

static void header(char *dst, size_t size, const char *value, int *bad)
{
    if (dst[0] || strlen(value) >= size) *bad = 1;      /* repeated or oversized */
    else snprintf(dst, size, "%s", value);
}

/* Returns 0 for a request, -1 for a bad one, 1 when the peer never sent a byte. */
static int read_request(int fd, request_t *r)
{
    char buf[HEAD_MAX + BODY_MAX + 1];
    size_t used = 0;
    char *end = NULL;
    uint64_t deadline = md_now_ns() + READ_DEADLINE_NS;
    while (!end) {
        if (used >= HEAD_MAX || md_now_ns() > deadline) return -1;
        ssize_t n = recv(fd, buf + used, HEAD_MAX - used, 0);
        if (n <= 0) return used ? -1 : 1;
        used += (size_t)n;
        buf[used] = '\0';
        if (strlen(buf) != used) return -1;
        end = strstr(buf, "\r\n\r\n");
    }
    size_t head_len = (size_t)(end - buf) + 4;
    end[2] = '\0';

    memset(r, 0, sizeof *r);
    r->content_length = -1;
    char *save = NULL;
    char *line = strtok_r(buf, "\r\n", &save);
    if (!line) return -1;
    char version[16];
    if (sscanf(line, "%7s %159s %15s", r->method, r->path, version) != 3 || strncmp(version, "HTTP/1.", 7)) return -1;

    int bad = 0;
    while ((line = strtok_r(NULL, "\r\n", &save)) != NULL) {
        char *colon = strchr(line, ':');
        if (!colon) return -1;
        *colon = '\0';
        char *v = colon + 1;
        while (*v == ' ' || *v == '\t') v++;
        if (!strcasecmp(line, "Host")) header(r->host, sizeof r->host, v, &bad);
        else if (!strcasecmp(line, "Origin")) header(r->origin, sizeof r->origin, v, &bad);
        else if (!strcasecmp(line, "Sec-Fetch-Site")) header(r->fetch_site, sizeof r->fetch_site, v, &bad);
        else if (!strcasecmp(line, "Content-Type")) header(r->content_type, sizeof r->content_type, v, &bad);
        else if (!strcasecmp(line, "X-MedDesk-CSRF")) header(r->csrf, sizeof r->csrf, v, &bad);
        else if (!strcasecmp(line, "Cookie")) {
            if (strlen(v) < sizeof r->cookie && !r->cookie[0]) snprintf(r->cookie, sizeof r->cookie, "%s", v);
        } else if (!strcasecmp(line, "Transfer-Encoding")) {
            return -1;
        } else if (!strcasecmp(line, "Content-Length")) {
            char *e;
            long n = strtol(v, &e, 10);
            if (r->content_length >= 0 || e == v || *e || n < 0 || n > BODY_MAX) return -1;
            r->content_length = n;
        }
    }
    if (bad) return -1;
    if (r->content_length < 0) r->content_length = 0;

    size_t have = used - head_len;
    if (have > (size_t)r->content_length) return -1;
    memcpy(r->body, end + 4, have);
    while (have < (size_t)r->content_length) {
        if (md_now_ns() > deadline) return -1;
        ssize_t n = recv(fd, r->body + have, (size_t)r->content_length - have, 0);
        if (n <= 0) return -1;
        have += (size_t)n;
    }
    r->body[have] = '\0';
    return 0;
}

/* Only loopback names are accepted, which also defeats DNS rebinding. */
static int local_host(const char *host)
{
    static const char *const names[] = { "localhost", "127.0.0.1" };
    for (int i = 0; i < 2; i++) {
        size_t n = strlen(names[i]);
        if (strncasecmp(host, names[i], n)) continue;
        const char *p = host + n;
        if (!*p) return 1;
        if (*p++ != ':' || !*p) continue;
        while (isdigit((unsigned char)*p)) p++;
        if (!*p) return 1;
    }
    return 0;
}

static int same_origin(const request_t *r)
{
    if (r->fetch_site[0] && strcmp(r->fetch_site, "same-origin")) return 0;
    if (!r->origin[0]) return 0;                        /* browsers always send it on these methods */
    char expected[96];
    snprintf(expected, sizeof expected, "http://%s", r->host);
    return !strcasecmp(r->origin, expected);
}

/* ---------------------------------------------------------------- routes */

static void session_reply(int fd, const char *status, const session_t *s, const char *extra)
{
    char body[200];
    snprintf(body, sizeof body, "{\"role\":\"%s\",\"csrf\":\"%s\"}",
             s->role == ROLE_OPERATOR ? "operator" : "viewer", s->csrf);
    reply_json(fd, status, extra, body);
}

static void login(int fd, const request_t *r)
{
    if (!same_origin(r)) {
        audit("POST /api/session", "403 cross-origin", ROLE_NONE);
        error(fd, "403 Forbidden", "forbidden");
        return;
    }
    pthread_mutex_lock(&lock);
    refill(&login_budget, &login_refill_ns, 1.0 / 12.0, 5.0);
    int limited = login_budget < 1.0;
    pthread_mutex_unlock(&lock);
    if (limited) {
        audit("POST /api/session", "429", ROLE_NONE);
        reply_json(fd, "429 Too Many Requests", "Retry-After: 12\r\n", "{\"error\":\"too_many_attempts\"}");
        return;
    }
    char key[KEY_CHARS + 1];
    json_field_t f[] = { { .name = "key", .text = key, .text_size = sizeof key } };
    if (strcmp(r->content_type, "application/json") ||
        json_read_object(r->body, (size_t)r->content_length, f, 1) != 0 || !f[0].seen) {
        error(fd, "400 Bad Request", "invalid_request");
        return;
    }
    int op = same_secret(key, operator_key), view = same_secret(key, viewer_key);
    role_t role = op ? ROLE_OPERATOR : view ? ROLE_VIEWER : ROLE_NONE;
    pthread_mutex_lock(&lock);
    session_t copy;
    session_t *s = role == ROLE_NONE ? NULL : new_session(role);
    if (s) copy = *s;
    else if (role == ROLE_NONE) login_budget -= 1.0;    /* only failures consume the budget */
    pthread_mutex_unlock(&lock);
    if (role == ROLE_NONE) {
        audit("POST /api/session", "401", ROLE_NONE);
        error(fd, "401 Unauthorized", "unauthorized");
    } else if (!s) {
        error(fd, "500 Internal Server Error", "unavailable");
    } else {
        char extra[220];
        snprintf(extra, sizeof extra, "Set-Cookie: " COOKIE "=%s; Path=/; Max-Age=%d; Secure; HttpOnly; SameSite=Strict\r\n",
                 copy.id, LIFETIME_S);
        audit("POST /api/session", "200", role);
        session_reply(fd, "200 OK", &copy, extra);
    }
}

static void fault(int fd, const request_t *r, role_t role)
{
    char action[12] = "", service[16] = "";
    long seconds = 0;
    json_field_t f[] = {
        { .name = "action", .text = action, .text_size = sizeof action },
        { .name = "service", .text = service, .text_size = sizeof service },
        { .name = "seconds", .is_number = 1, .number = &seconds },
    };
    md_fault_t cmd;
    memset(&cmd, 0, sizeof cmd);
    int ok = !strcmp(r->content_type, "application/json") &&
             json_read_object(r->body, (size_t)r->content_length, f, 3) == 0 && f[0].seen;
    if (ok && !strcmp(action, "load")) {
        ok = !f[1].seen && f[2].seen && seconds >= 1 && seconds <= 60;
        cmd.kind = MD_FAULT_LOAD;
        cmd.seconds = (uint32_t)seconds;
    } else if (ok && !strcmp(action, "network")) {
        ok = !f[1].seen && !f[2].seen;
        cmd.kind = MD_FAULT_NETWORK;
    } else if (ok && (!strcmp(action, "kill") || !strcmp(action, "freeze"))) {
        ok = f[1].seen && !f[2].seen && service[0];
        cmd.kind = !strcmp(action, "kill") ? MD_FAULT_KILL : MD_FAULT_FREEZE;
        snprintf(cmd.service, sizeof cmd.service, "%s", service);
    } else {
        ok = 0;
    }
    if (!ok) {
        error(fd, "400 Bad Request", "invalid_request");
        return;
    }
    switch (feed_fault(&cmd)) {
    case 0:      audit("POST /api/fault", "202", role); reply_json(fd, "202 Accepted", NULL, "{\"accepted\":true}"); break;
    case EPERM:  audit("POST /api/fault", "403 disabled", role); error(fd, "403 Forbidden", "fault_injection_disabled"); break;
    case ENOENT: error(fd, "404 Not Found", "unknown_service"); break;
    case EBUSY:  error(fd, "409 Conflict", "busy"); break;
    case EINVAL: error(fd, "400 Bad Request", "invalid_request"); break;
    default:     error(fd, "503 Service Unavailable", "supervisor_unavailable"); break;
    }
}

/* Operator only: start or stop recording, or delete one recording. */
static void recording(int fd, const request_t *r, role_t role)
{
    char action[8] = "", id[MD_RECORDING_ID] = "";
    json_field_t f[] = {
        { .name = "action", .text = action, .text_size = sizeof action },
        { .name = "id", .text = id, .text_size = sizeof id },
    };
    md_record_cmd_t cmd;
    memset(&cmd, 0, sizeof cmd);
    int ok = !strcmp(r->content_type, "application/json") &&
             json_read_object(r->body, (size_t)r->content_length, f, 2) == 0 && f[0].seen;
    if (ok && !strcmp(action, "start")) cmd.kind = MD_RECORD_START;
    else if (ok && !strcmp(action, "stop")) cmd.kind = MD_RECORD_STOP;
    else if (ok && !strcmp(action, "delete")) cmd.kind = MD_RECORD_DELETE;
    else ok = 0;
    /* An id belongs to delete and to nothing else; the recorder deletes only ids that it listed. */
    if (ok && (cmd.kind == MD_RECORD_DELETE) != (f[1].seen && id[0])) ok = 0;
    if (ok && id[strspn(id, "md-0123456789")]) ok = 0;
    if (!ok) {
        error(fd, "400 Bad Request", "invalid_request");
        return;
    }
    memcpy(cmd.id, id, sizeof cmd.id);
    const char *route = cmd.kind == MD_RECORD_START ? "POST /api/recording start"
                      : cmd.kind == MD_RECORD_STOP ? "POST /api/recording stop" : "POST /api/recording delete";
    switch (feed_record(&cmd)) {
    case 0:        audit(route, "202", role); reply_json(fd, "202 Accepted", NULL, "{\"accepted\":true}"); break;
    case ENOENT:   error(fd, "404 Not Found", "unknown_recording"); break;
    case EBUSY:
    case EALREADY: error(fd, "409 Conflict", "busy"); break;
    case EINVAL:   error(fd, "400 Bad Request", "invalid_request"); break;
    default:       audit(route, "503", role); error(fd, "503 Service Unavailable", "recorder_unavailable"); break;
    }
}

static void stream(int fd, const char *id)
{
    pthread_mutex_lock(&lock);
    int room = streams < MAX_STREAMS;
    if (room) streams++;
    pthread_mutex_unlock(&lock);
    if (!room) {
        error(fd, "503 Service Unavailable", "too_many_streams");
        return;
    }
    static const char head[] = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
                               "Connection: close\r\n" SECURITY_HEADERS "\r\n";
    char *json = malloc(FEED_JSON_MAX);
    if (json && send_all(fd, head, sizeof head - 1) == 0) {
        uint64_t seen = 0, cursor = UINT64_MAX, listed = 0;
        for (;;) {
            feed_wait(&seen, 1000);
            pthread_mutex_lock(&lock);
            session_t *s = find_session(id);
            if (s) s->used_ns = md_now_ns();    /* an open monitor is in use; the lifetime still applies */
            pthread_mutex_unlock(&lock);
            if (!s) break;
            size_t n = feed_json(json, FEED_JSON_MAX, &cursor, 2048, &listed);
            if (!n || send_all(fd, "data: ", 6) || send_all(fd, json, n) || send_all(fd, "\n\n", 2)) break;
        }
    }
    free(json);
    pthread_mutex_lock(&lock);
    streams--;
    pthread_mutex_unlock(&lock);
}

static void api(int fd, const request_t *r)
{
    int is_session = !strcmp(r->path, "/api/session");
    int is_live = !strcmp(r->path, "/api/live");
    int is_snapshot = !strcmp(r->path, "/api/snapshot");
    int is_fault = !strcmp(r->path, "/api/fault");
    int is_recording = !strcmp(r->path, "/api/recording");
    if (is_session && !strcmp(r->method, "POST")) {
        login(fd, r);                                   /* the only route without a session */
        return;
    }

    /* 1. Authenticate. */
    char id[KEY_CHARS + 2];
    cookie_value(r->cookie, id, sizeof id);
    pthread_mutex_lock(&lock);
    session_t copy;
    session_t *s = id[0] ? find_session(id) : NULL;
    int limited = 0;
    if (s) {
        s->used_ns = md_now_ns();
        refill(&s->tokens, &s->refill_ns, 10.0, 20.0);
        if (s->tokens < 1.0) limited = 1;
        else s->tokens -= 1.0;
        copy = *s;
    }
    pthread_mutex_unlock(&lock);
    if (!s) {
        error(fd, "401 Unauthorized", "unauthorized");
        return;
    }
    if (limited) {
        reply_json(fd, "429 Too Many Requests", "Retry-After: 1\r\n", "{\"error\":\"slow_down\"}");
        return;
    }

    /* 2. Authorize: route, method and role. */
    const char *allowed = is_session ? "GET DELETE" : is_live || is_snapshot ? "GET"
                          : is_fault || is_recording ? "POST" : NULL;
    if (!allowed) {
        error(fd, "404 Not Found", "not_found");
        return;
    }
    if (strcmp(r->method, "GET") && strcmp(r->method, "POST") && strcmp(r->method, "DELETE")) {
        error(fd, "405 Method Not Allowed", "method_not_allowed");
        return;
    }
    if (!strstr(allowed, r->method)) {
        error(fd, "405 Method Not Allowed", "method_not_allowed");
        return;
    }
    if (strcmp(r->method, "GET") && (!same_origin(r) || !same_secret(r->csrf, copy.csrf))) {
        audit(is_fault ? "POST /api/fault" : is_recording ? "POST /api/recording" : "DELETE /api/session",
              "403 csrf", copy.role);
        error(fd, "403 Forbidden", "forbidden");
        return;
    }
    if ((is_fault || is_recording) && copy.role != ROLE_OPERATOR) {
        audit(is_fault ? "POST /api/fault" : "POST /api/recording", "403 role", copy.role);
        error(fd, "403 Forbidden", "forbidden");
        return;
    }

    /* 3. Validate and act. */
    if (is_fault) {
        fault(fd, r, copy.role);
    } else if (is_recording) {
        recording(fd, r, copy.role);
    } else if (is_live) {
        stream(fd, id);
    } else if (is_snapshot) {
        char *json = malloc(FEED_JSON_MAX);
        uint64_t cursor = UINT64_MAX, listed = 0;
        size_t n = json ? feed_json(json, FEED_JSON_MAX, &cursor, 250, &listed) : 0;
        if (n) respond(fd, "200 OK", "application/json", NULL, json, n);
        else error(fd, "500 Internal Server Error", "unavailable");
        free(json);
    } else if (!strcmp(r->method, "DELETE")) {
        pthread_mutex_lock(&lock);
        s = find_session(id);
        if (s) memset(s, 0, sizeof *s);
        pthread_mutex_unlock(&lock);
        audit("DELETE /api/session", "200", copy.role);
        reply_json(fd, "200 OK",
                   "Set-Cookie: " COOKIE "=; Path=/; Max-Age=0; Secure; HttpOnly; SameSite=Strict\r\n", "{}");
    } else {
        session_reply(fd, "200 OK", &copy, NULL);
    }
}

static void serve(int fd)
{
    request_t r;
    int bad = read_request(fd, &r);
    /* Browsers open spare connections. Answering one that sent nothing would leave a stale error
     * waiting there, which the browser would read as the reply to its next request. */
    if (bad > 0) return;
    if (bad) {
        error(fd, "400 Bad Request", "invalid_request");
        return;
    }
    if (!local_host(r.host)) {
        error(fd, "421 Misdirected Request", "invalid_host");
        return;
    }
    if (!strncmp(r.path, "/api/", 5)) {
        api(fd, &r);
        return;
    }
    if (strcmp(r.method, "GET")) {
        error(fd, "405 Method Not Allowed", "method_not_allowed");
        return;
    }
    /* Static files were loaded at startup; a request can only select one by exact name. */
    const char *path = !strcmp(r.path, "/") ? "/index.html" : r.path;
    for (int i = 0; i < nassets; i++) {
        if (!strcmp(assets[i].path, path)) {
            respond(fd, "200 OK", assets[i].type, NULL, assets[i].data, assets[i].len);
            return;
        }
    }
    error(fd, "404 Not Found", "not_found");
}

static void *connection(void *arg)
{
    int fd = (int)(intptr_t)arg;
    serve(fd);
    shutdown(fd, SHUT_WR);
    close(fd);
    pthread_mutex_lock(&lock);
    connections--;
    pthread_mutex_unlock(&lock);
    return NULL;
}

/* ---------------------------------------------------------------- startup */

static const char *content_type(const char *name)
{
    static const char *const map[][2] = {
        { ".html", "text/html; charset=utf-8" }, { ".js", "text/javascript; charset=utf-8" },
        { ".css", "text/css; charset=utf-8" }, { ".svg", "image/svg+xml" },
    };
    const char *dot = strrchr(name, '.');
    for (size_t i = 0; dot && i < sizeof map / sizeof map[0]; i++)
        if (!strcmp(dot, map[i][0])) return map[i][1];
    return NULL;
}

static int load_assets(const char *root, const char *sub)
{
    char dir[400];
    snprintf(dir, sizeof dir, "%s%s", root, sub);
    DIR *d = opendir(dir);
    if (!d) return -1;
    struct dirent *e;
    int rc = 0;
    while (rc == 0 && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        char file[600], url[160];
        snprintf(file, sizeof file, "%s/%s", dir, e->d_name);
        if (snprintf(url, sizeof url, "%s/%s", sub, e->d_name) >= (int)sizeof url) continue;
        struct stat st;
        if (stat(file, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (!sub[0]) rc = load_assets(root, url);       /* one level, for assets/ */
            continue;
        }
        const char *type = content_type(e->d_name);
        if (!type || !S_ISREG(st.st_mode)) continue;
        if (nassets == MAX_FILES || st.st_size <= 0 || st.st_size > MAX_FILE_BYTES) {
            rc = -1;
            break;
        }
        asset_t *a = &assets[nassets];
        FILE *f = fopen(file, "rb");
        a->data = malloc((size_t)st.st_size);
        if (!f || !a->data || fread(a->data, 1, (size_t)st.st_size, f) != (size_t)st.st_size) rc = -1;
        if (f) fclose(f);
        a->len = (size_t)st.st_size;
        a->type = type;
        snprintf(a->path, sizeof a->path, "%s", url);
        nassets++;
    }
    closedir(d);
    return rc;
}

static int drop_privileges(long uid)
{
    if (geteuid() != 0) return 0;
    if (uid <= 0) {
        fprintf(stderr, "gateway: refusing to serve as root; pass --uid\n");
        return -1;
    }
    if (setgroups(0, NULL) != 0 || setgid((gid_t)uid) != 0 || setuid((uid_t)uid) != 0) return -1;
    return setuid(0) == 0 ? -1 : 0;
}

int main(int argc, char **argv)
{
    int port = 8080;
    setvbuf(stderr, NULL, _IOLBF, 0);
    long uid = -1;
    const char *web = "dashboard/dist", *keys = "data/secrets";
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--port")) port = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--web")) web = argv[i + 1];
        else if (!strcmp(argv[i], "--keys")) keys = argv[i + 1];
        else if (!strcmp(argv[i], "--uid")) uid = atol(argv[i + 1]);
    }
    signal(SIGPIPE, SIG_IGN);
    if (mkdir(keys, 0700) != 0 && errno != EEXIST) {
        fprintf(stderr, "gateway: cannot create %s: %s\n", keys, strerror(errno));
        return 1;
    }
    if (load_key(keys, "viewer", viewer_key) != 0 || load_key(keys, "operator", operator_key) != 0) {
        fprintf(stderr, "gateway: access keys unavailable\n");
        return 1;
    }
    if (load_assets(web, "") != 0) {
        fprintf(stderr, "gateway: cannot load the dashboard from %s (build it first)\n", web);
        return 1;
    }
    int s = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons((uint16_t)port);
    if (s < 0 || setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) != 0 ||
        bind(s, (struct sockaddr *)&a, sizeof a) != 0 || listen(s, 8) != 0) {
        fprintf(stderr, "gateway: cannot listen on 127.0.0.1:%d: %s\n", port, strerror(errno));
        return 1;
    }
    if (drop_privileges(uid) != 0) {
        fprintf(stderr, "gateway: cannot drop privileges\n");
        return 1;
    }
    login_refill_ns = md_now_ns();
    if (feed_start() != 0) return 1;
    fprintf(stderr, "gateway: http://127.0.0.1:%d (%d dashboard files)\n", port, nassets);

    for (;;) {
        /* A listening socket does not survive a restart of the network stack. Anything wrong with it ends
         * the process, so that the supervisor starts a new one with a new socket. */
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(s, &ready);
        struct timeval wait = { 1, 0 };
        int n = select(s + 1, &ready, NULL, NULL, &wait);
        if (n == 0 || (n < 0 && errno == EINTR)) continue;
        int c = n < 0 ? -1 : accept(s, NULL, NULL);
        if (c < 0) {
            if (n > 0 && (errno == EINTR || errno == ECONNABORTED)) continue;
            if (n > 0 && (errno == EMFILE || errno == ENFILE || errno == ENOBUFS || errno == ENOMEM)) {
                usleep(100000);
                continue;
            }
            fprintf(stderr, "gateway: the listening socket failed: %s\n", strerror(errno));
            return 1;
        }
        struct timeval tv = { 3, 0 };
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        pthread_mutex_lock(&lock);
        int room = connections < MAX_CONNECTIONS;
        if (room) connections++;
        pthread_mutex_unlock(&lock);
        pthread_t th;
        pthread_attr_t at;
        pthread_attr_init(&at);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        pthread_attr_setstacksize(&at, 128 * 1024);
        if (!room || pthread_create(&th, &at, connection, (void *)(intptr_t)c) != 0) {
            if (room) {
                pthread_mutex_lock(&lock);
                connections--;
                pthread_mutex_unlock(&lock);
            }
            close(c);
        }
        pthread_attr_destroy(&at);
    }
}
