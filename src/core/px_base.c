#include "px_base.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PxRect px_rect_intersect(PxRect a, PxRect b) {
    int x0 = px_maxi(a.x, b.x);
    int y0 = px_maxi(a.y, b.y);
    int x1 = px_mini(a.x + a.w, b.x + b.w);
    int y1 = px_mini(a.y + a.h, b.y + b.h);
    if (x1 <= x0 || y1 <= y0) return px_rect(0, 0, 0, 0);
    return px_rect(x0, y0, x1 - x0, y1 - y0);
}

PxRect px_rect_union(PxRect a, PxRect b) {
    if (px_rect_is_empty(a)) return b;
    if (px_rect_is_empty(b)) return a;
    int x0 = px_mini(a.x, b.x);
    int y0 = px_mini(a.y, b.y);
    int x1 = px_maxi(a.x + a.w, b.x + b.w);
    int y1 = px_maxi(a.y + a.h, b.y + b.h);
    return px_rect(x0, y0, x1 - x0, y1 - y0);
}

PxRect px_rect_from_corners(int x0, int y0, int x1, int y1) {
    int left = px_mini(x0, x1), right = px_maxi(x0, x1);
    int top = px_mini(y0, y1), bottom = px_maxi(y0, y1);
    return px_rect(left, top, right - left, bottom - top);
}

static void out_of_memory(size_t size) {
    fprintf(stderr, PX_APP_NAME ": memória insuficiente (%.1f MB)\n", (double)size / (1024.0 * 1024.0));
    abort();
}

void *px_malloc(size_t size) {
    void *p = malloc(size ? size : 1);
    if (!p) out_of_memory(size);
    return p;
}

void *px_calloc(size_t count, size_t size) {
    void *p = calloc(count ? count : 1, size ? size : 1);
    if (!p) out_of_memory(count * size);
    return p;
}

void *px_realloc(void *ptr, size_t size) {
    void *p = realloc(ptr, size ? size : 1);
    if (!p) out_of_memory(size);
    return p;
}

void px_strlcpy(char *dst, const char *src, size_t dst_size) {
    if (dst_size == 0) return;
    size_t n = strlen(src);
    if (n >= dst_size) {
        n = dst_size - 1;
        /* não corta um caractere UTF-8 no meio: recua até o início de um código */
        while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80) n--;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

PxBlob *px_blob_new(const char *text) {
    if (!text) return NULL;
    PxBlob *b = px_malloc(sizeof *b);
    b->refcount = 1;
    b->size = strlen(text);
    b->text = px_malloc(b->size + 1);
    memcpy(b->text, text, b->size + 1);
    return b;
}

PxBlob *px_blob_retain(PxBlob *b) {
    if (b) b->refcount++;
    return b;
}

void px_blob_release(PxBlob *b) {
    if (!b) return;
    if (--b->refcount == 0) {
        free(b->text);
        free(b);
    }
}
