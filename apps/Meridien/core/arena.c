#include "mer.h"
#include <stdlib.h>
struct Block { struct Block *next; size_t used, cap; };
struct Arena { struct Block *head; };
Arena *arena_new(void) { Arena *a = (Arena *)calloc(1, sizeof *a); return a; }
void *arena_alloc(Arena *a, size_t n)
{
    struct Block *b = a->head; n = (n + 7) & ~(size_t)7;
    if (!b || b->used + n > b->cap)
    {
        size_t cap = n > 65536 ? n : 65536;
        b = (struct Block *)malloc(sizeof *b + cap);
        if (!b) return NULL;
        b->next = a->head; b->used = 0; b->cap = cap; a->head = b;
    }
    { void *p = (char *)(b + 1) + b->used; b->used += n; memset(p, 0, n); return p; }
}
char *arena_strndup(Arena *a, const char *s, size_t n) { char *p = (char *)arena_alloc(a, n + 1); if (p) { memcpy(p, s, n); p[n] = 0; } return p; }
void arena_free(Arena *a) { struct Block *b = a->head, *nx; while (b) { nx = b->next; free(b); b = nx; } free(a); }
void arena_reset(Arena *a) { struct Block *b = a->head, *nx; while (b) { nx = b->next; free(b); b = nx; } a->head = NULL; }
