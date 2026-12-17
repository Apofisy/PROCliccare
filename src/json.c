#include "json.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

JV *json_new(JType t) { JV *v = (JV *)calloc(1, sizeof *v); if (v) v->t = t; return v; }
JV *json_num(double n) { JV *v = json_new(J_NUM); if (v) v->n = n; return v; }
JV *json_bool(int b) { JV *v = json_new(J_BOOL); if (v) v->n = b ? 1 : 0; return v; }
JV *json_str(const char *s) {
    JV *v = json_new(J_STR);
    if (v) { v->s = _strdup(s ? s : ""); }
    return v;
}

void json_free(JV *v) {
    int i;
    if (!v) return;
    for (i = 0; i < v->cnt; i++) {
        json_free(v->kid[i]);
        if (v->key) free(v->key[i]);
    }
    free(v->kid); free(v->key); free(v->s); free(v);
}

static void grow(JV *v) {
    if (v->cnt < v->cap) return;
    v->cap = v->cap ? v->cap * 2 : 8;
    v->kid = (JV **)realloc(v->kid, (size_t)v->cap * sizeof(JV *));
    if (v->t == J_OBJ) v->key = (char **)realloc(v->key, (size_t)v->cap * sizeof(char *));
}

void json_add(JV *arr, JV *item) { grow(arr); arr->kid[arr->cnt++] = item; }

void json_set(JV *obj, const char *key, JV *item) {
    int i;
    for (i = 0; i < obj->cnt; i++)
        if (strcmp(obj->key[i], key) == 0) { json_free(obj->kid[i]); obj->kid[i] = item; return; }
    grow(obj);
    obj->key[obj->cnt] = _strdup(key);
    obj->kid[obj->cnt++] = item;
}

JV *json_get(const JV *obj, const char *key) {
    int i;
    if (!obj || obj->t != J_OBJ) return NULL;
    for (i = 0; i < obj->cnt; i++)
        if (strcmp(obj->key[i], key) == 0) return obj->kid[i];
    return NULL;
}

/* ---------------- parser ---------------- */
typedef struct { const char *p; int bad; } P;

static void ws(P *p) { while (*p->p == ' ' || *p->p == '\t' || *p->p == '\r' || *p->p == '\n') p->p++; }

static int hex4(const char *s) {
    int i, v = 0;
    for (i = 0; i < 4; i++) {
        int c = s[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= c - '0';
        else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
        else return -1;
    }
    return v;
}

static void put8(char **o, unsigned cp) {
    char *d = *o;
    if (cp < 0x80) *d++ = (char)cp;
    else if (cp < 0x800) { *d++ = (char)(0xC0 | (cp >> 6)); *d++ = (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { *d++ = (char)(0xE0 | (cp >> 12)); *d++ = (char)(0x80 | ((cp >> 6) & 63)); *d++ = (char)(0x80 | (cp & 63)); }
    else { *d++ = (char)(0xF0 | (cp >> 18)); *d++ = (char)(0x80 | ((cp >> 12) & 63)); *d++ = (char)(0x80 | ((cp >> 6) & 63)); *d++ = (char)(0x80 | (cp & 63)); }
    *o = d;
}

static char *pstr(P *p) {
    const char *s = p->p + 1; /* after opening quote */
    size_t cap = strlen(s) + 1;
    char *out = (char *)malloc(cap), *o = out;
    while (*s && *s != '"') {
        if (*s == '\\') {
            s++;
            switch (*s) {
            case 'n': *o++ = '\n'; break;
            case 't': *o++ = '\t'; break;
            case 'r': *o++ = '\r'; break;
            case 'b': *o++ = '\b'; break;
            case 'f': *o++ = '\f'; break;
            case 'u': {
                int c = hex4(s + 1);
                if (c < 0) { p->bad = 1; free(out); return NULL; }
                s += 4;
                if (c >= 0xD800 && c < 0xDC00 && s[1] == '\\' && s[2] == 'u') {
                    int lo = hex4(s + 3);
                    if (lo >= 0xDC00 && lo < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); s += 6; }
                }
                put8(&o, (unsigned)c);
                break; }
            case 0: p->bad = 1; free(out); return NULL;
            default: *o++ = *s; break;
            }
            s++;
        } else *o++ = *s++;
    }
    if (*s != '"') { p->bad = 1; free(out); return NULL; }
    *o = 0;
    p->p = s + 1;
    return out;
}

static JV *pval(P *p, int depth) {
    JV *v;
    ws(p);
    if (depth > 64) { p->bad = 1; return NULL; }
    switch (*p->p) {
    case '{': {
        v = json_new(J_OBJ);
        p->p++; ws(p);
        if (*p->p == '}') { p->p++; return v; }
        for (;;) {
            char *k; JV *item;
            ws(p);
            if (*p->p != '"') { p->bad = 1; break; }
            k = pstr(p); if (!k) break;
            ws(p);
            if (*p->p != ':') { free(k); p->bad = 1; break; }
            p->p++;
            item = pval(p, depth + 1);
            if (!item) { free(k); break; }
            json_set(v, k, item); free(k);
            ws(p);
            if (*p->p == ',') { p->p++; continue; }
            if (*p->p == '}') { p->p++; return v; }
            p->bad = 1; break;
        }
        json_free(v); return NULL; }
    case '[': {
        v = json_new(J_ARR);
        p->p++; ws(p);
        if (*p->p == ']') { p->p++; return v; }
        for (;;) {
            JV *item = pval(p, depth + 1);
            if (!item) break;
            json_add(v, item);
            ws(p);
            if (*p->p == ',') { p->p++; continue; }
            if (*p->p == ']') { p->p++; return v; }
            p->bad = 1; break;
        }
        json_free(v); return NULL; }
    case '"': {
        char *s = pstr(p);
        if (!s) return NULL;
        v = json_new(J_STR); v->s = s; return v; }
    case 't': if (!strncmp(p->p, "true", 4)) { p->p += 4; return json_bool(1); } break;
    case 'f': if (!strncmp(p->p, "false", 5)) { p->p += 5; return json_bool(0); } break;
    case 'n': if (!strncmp(p->p, "null", 4)) { p->p += 4; return json_new(J_NULL); } break;
    default:
        if (*p->p == '-' || isdigit((unsigned char)*p->p)) {
            char *end; double d = strtod(p->p, &end);
            if (end != p->p) { p->p = end; return json_num(d); }
        }
    }
    p->bad = 1;
    return NULL;
}

JV *json_parse(const char *text) {
    P p; JV *v;
    p.p = text; p.bad = 0;
    if ((unsigned char)p.p[0] == 0xEF && (unsigned char)p.p[1] == 0xBB && (unsigned char)p.p[2] == 0xBF) p.p += 3;
    v = pval(&p, 0);
    if (!v || p.bad) { json_free(v); return NULL; }
    ws(&p);
    if (*p.p) { json_free(v); return NULL; }
    return v;
}

/* ---------------- writer ---------------- */
typedef struct { char *b; size_t n, cap; } B;
static void bc(B *b, char c) {
    if (b->n + 2 > b->cap) { b->cap = b->cap ? b->cap * 2 : 1024; b->b = (char *)realloc(b->b, b->cap); }
    b->b[b->n++] = c; b->b[b->n] = 0;
}
static void bs(B *b, const char *s) { while (*s) bc(b, *s++); }
static void bind(B *b, int d) { int i; for (i = 0; i < d * 2; i++) bc(b, ' '); }

static void wstr(B *b, const char *s) {
    bc(b, '"');
    while (*s) {
        unsigned char c = (unsigned char)*s;
        if (c == '"') bs(b, "\\\"");
        else if (c == '\\') bs(b, "\\\\");
        else if (c == '\n') bs(b, "\\n");
        else if (c == '\r') bs(b, "\\r");
        else if (c == '\t') bs(b, "\\t");
        else if (c < 0x20) { char t[8]; sprintf(t, "\\u%04x", c); bs(b, t); }
        else if (c < 0x80) bc(b, (char)c);
        else { /* decode UTF-8 -> \uXXXX like Python's ensure_ascii */
            unsigned cp = 0; int extra = 0;
            if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
            else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
            else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
            while (extra-- > 0 && (s[1] & 0xC0) == 0x80) { s++; cp = (cp << 6) | ((unsigned char)*s & 63); }
            if (cp >= 0x10000) {
                char t[16]; cp -= 0x10000;
                sprintf(t, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF)); bs(b, t);
            } else { char t[8]; sprintf(t, "\\u%04x", cp); bs(b, t); }
        }
        s++;
    }
    bc(b, '"');
}

static void wval(B *b, const JV *v, int d) {
    int i;
    switch (v->t) {
    case J_NULL: bs(b, "null"); break;
    case J_BOOL: bs(b, v->n ? "true" : "false"); break;
    case J_NUM: {
        char t[40];
        if (v->n == (double)(long long)v->n && v->n > -1e15 && v->n < 1e15) sprintf(t, "%lld", (long long)v->n);
        else sprintf(t, "%.15g", v->n);
        bs(b, t); break; }
    case J_STR: wstr(b, v->s); break;
    case J_ARR:
        if (!v->cnt) { bs(b, "[]"); break; }
        bs(b, "[\n");
        for (i = 0; i < v->cnt; i++) {
            bind(b, d + 1); wval(b, v->kid[i], d + 1);
            if (i + 1 < v->cnt) bc(b, ',');
            bc(b, '\n');
        }
        bind(b, d); bc(b, ']'); break;
    case J_OBJ:
        if (!v->cnt) { bs(b, "{}"); break; }
        bs(b, "{\n");
        for (i = 0; i < v->cnt; i++) {
            bind(b, d + 1); wstr(b, v->key[i]); bs(b, ": "); wval(b, v->kid[i], d + 1);
            if (i + 1 < v->cnt) bc(b, ',');
            bc(b, '\n');
        }
        bind(b, d); bc(b, '}'); break;
    }
}

char *json_dump(const JV *v) {
    B b = { 0, 0, 0 };
    wval(&b, v, 0);
    return b.b;
}
