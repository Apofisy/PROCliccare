/* Tiny JSON reader/writer, enough for config.json. UTF-8 in memory. */
#ifndef PC_JSON_H
#define PC_JSON_H
typedef enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ } JType;
typedef struct JV {
    JType t;
    double n;       /* number, or 0/1 for bool */
    char *s;        /* string value */
    struct JV **kid;/* array items / object values */
    char **key;     /* object keys */
    int cnt, cap;
} JV;

JV  *json_parse(const char *text);          /* NULL on error */
void json_free(JV *v);
JV  *json_get(const JV *obj, const char *key);
JV  *json_new(JType t);
JV  *json_num(double n);
JV  *json_bool(int b);
JV  *json_str(const char *s);
void json_add(JV *arr, JV *item);                  /* array push */
void json_set(JV *obj, const char *key, JV *item); /* object set (replaces) */
char *json_dump(const JV *v);               /* indent=2, ASCII only, caller frees */
#endif
