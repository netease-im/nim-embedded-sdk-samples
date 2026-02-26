#ifndef NIM_SAMPLES_COMMON_EVENT_LOOP_H_
#define NIM_SAMPLES_COMMON_EVENT_LOOP_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*nim_loop_callback)(void* data);

/**
 * Initialize the global event loop. Must be called from the main thread
 * before any other nim_loop_* functions.
 * @return 0 on success, -1 on failure.
 */
int nim_loop_init(void);

/**
 * Post a callback to be executed on the main (loop) thread.
 * Thread-safe — can be called from any SDK callback thread.
 *
 * @param cb    Function to execute on the main thread.
 * @param data  Opaque pointer passed to cb.
 */
void nim_loop_post(nim_loop_callback cb, void* data);

/**
 * Post a delayed callback to be executed on the main (loop) thread.
 *
 * Must be called from the main (loop) thread.
 *
 * @param cb         Function to execute after the delay.
 * @param data       Opaque pointer passed to cb.
 * @param delay_ms   Delay in milliseconds before executing cb.
 */
void nim_loop_post_delayed(nim_loop_callback cb, void* data, uint64_t delay_ms);

/**
 * Run the event loop. Blocks until nim_loop_stop() is called.
 * Must be called from the main thread.
 */
void nim_loop_run(void);

/**
 * Stop the event loop. Thread-safe — can be called from any thread.
 * Causes nim_loop_run() to return.
 */
void nim_loop_stop(void);

/**
 * Destroy the event loop and free all resources.
 * Must be called from the main thread after nim_loop_run() returns.
 */
void nim_loop_destroy(void);

#ifdef __cplusplus
}
#endif

#endif /* NIM_SAMPLES_COMMON_EVENT_LOOP_H_ */
