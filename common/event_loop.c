#include "event_loop.h"

#include <stdlib.h>
#include <string.h>
#include <uv.h>

/* ------------------------------------------------------------------ */
/*  Thread-safe work queue                                             */
/* ------------------------------------------------------------------ */

typedef struct work_item_s {
    nim_loop_callback cb;
    void* data;
    struct work_item_s* next;
} work_item_t;

typedef struct {
    work_item_t* head;
    work_item_t* tail;
    uv_mutex_t mutex;
} work_queue_t;

static void work_queue_init(work_queue_t* q) {
    q->head = NULL;
    q->tail = NULL;
    uv_mutex_init(&q->mutex);
}

static void work_queue_push(work_queue_t* q, nim_loop_callback cb, void* data) {
    work_item_t* item = (work_item_t*)malloc(sizeof(work_item_t));
    if (!item)
        return;
    item->cb = cb;
    item->data = data;
    item->next = NULL;

    uv_mutex_lock(&q->mutex);
    if (q->tail) {
        q->tail->next = item;
    } else {
        q->head = item;
    }
    q->tail = item;
    uv_mutex_unlock(&q->mutex);
}

static work_item_t* work_queue_drain(work_queue_t* q) {
    uv_mutex_lock(&q->mutex);
    work_item_t* head = q->head;
    q->head = NULL;
    q->tail = NULL;
    uv_mutex_unlock(&q->mutex);
    return head;
}

static void work_queue_destroy(work_queue_t* q) {
    work_item_t* item = work_queue_drain(q);
    while (item) {
        work_item_t* next = item->next;
        free(item);
        item = next;
    }
    uv_mutex_destroy(&q->mutex);
}

/* ------------------------------------------------------------------ */
/*  Timer callback context (for nim_loop_post_delayed)                 */
/* ------------------------------------------------------------------ */

typedef struct {
    uv_timer_t handle;
    nim_loop_callback cb;
    void* data;
} timer_ctx_t;

static void on_timer(uv_timer_t* handle) {
    timer_ctx_t* ctx = (timer_ctx_t*)handle;
    ctx->cb(ctx->data);
    uv_close((uv_handle_t*)handle, (uv_close_cb)free);
}

/* ------------------------------------------------------------------ */
/*  Global state                                                       */
/* ------------------------------------------------------------------ */

static uv_loop_t g_loop;
static uv_async_t g_async;
static work_queue_t g_queue;
static int g_initialized = 0;

static void on_async(uv_async_t* handle) {
    (void)handle;
    work_item_t* list = work_queue_drain(&g_queue);
    while (list) {
        work_item_t* next = list->next;
        list->cb(list->data);
        free(list);
        list = next;
    }
}

static void on_walk_close(uv_handle_t* handle, void* arg) {
    (void)arg;
    if (!uv_is_closing(handle))
        uv_close(handle, NULL);
}

/* ------------------------------------------------------------------ */
/*  Public API                                                         */
/* ------------------------------------------------------------------ */

int nim_loop_init(void) {
    if (g_initialized)
        return 0;

    if (uv_loop_init(&g_loop) != 0)
        return -1;

    work_queue_init(&g_queue);

    if (uv_async_init(&g_loop, &g_async, on_async) != 0) {
        work_queue_destroy(&g_queue);
        uv_loop_close(&g_loop);
        return -1;
    }

    g_initialized = 1;
    return 0;
}

void nim_loop_post(nim_loop_callback cb, void* data) {
    if (!g_initialized || !cb)
        return;
    work_queue_push(&g_queue, cb, data);
    uv_async_send(&g_async);
}

void nim_loop_post_delayed(nim_loop_callback cb, void* data, uint64_t delay_ms) {
    if (!g_initialized || !cb)
        return;
    timer_ctx_t* ctx = (timer_ctx_t*)malloc(sizeof(timer_ctx_t));
    if (!ctx)
        return;
    ctx->cb = cb;
    ctx->data = data;
    uv_timer_init(&g_loop, &ctx->handle);
    uv_timer_start(&ctx->handle, on_timer, delay_ms, 0);
}

void nim_loop_run(void) {
    if (!g_initialized)
        return;
    uv_run(&g_loop, UV_RUN_DEFAULT);
}

void nim_loop_stop(void) {
    if (!g_initialized)
        return;
    uv_stop(&g_loop);
}

void nim_loop_destroy(void) {
    if (!g_initialized)
        return;

    uv_walk(&g_loop, on_walk_close, NULL);
    uv_run(&g_loop, UV_RUN_DEFAULT);
    uv_loop_close(&g_loop);
    work_queue_destroy(&g_queue);
    g_initialized = 0;
}
