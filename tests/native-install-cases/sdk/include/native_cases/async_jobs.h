#ifndef CP3_NATIVE_INSTALL_CASES_ASYNC_JOBS_H
#define CP3_NATIVE_INSTALL_CASES_ASYNC_JOBS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Count-based socket jobs. Handles are opaque long long values (the
   allocated job cast to long long); 0 is never a valid handle. */

long long fixture_job_start(int total, int fail_mode);
int fixture_job_socket(long long handle);
int fixture_job_poll_custom(long long handle);
int fixture_job_poll_default(long long handle);
void fixture_job_close(long long handle);

long long fixture_never_start(void);
int fixture_never_socket(long long handle);
int fixture_never_poll_custom(long long handle);
int fixture_never_poll_default(long long handle);
void fixture_never_close(long long handle);

/* Pure blocking work for io.runBlocking. */
int fixture_blocking_sum(int n);
int fixture_blocking_delay_ms(int ms);
/* Concurrency counters for fixture_blocking_delay_ms: current load,
   the observed peak, and how many delay calls have started. Reset
   only when no delay call is running. */
int fixture_blocking_peak_concurrency(void);
int fixture_blocking_run_count(void);
void fixture_blocking_reset_concurrency(void);

/* Queued-callback job (same shape as queued_callbacks.h). */
typedef void (*FixtureAsyncHandler)(int value, void *context);

/** @cp3 queued_callback fixture_async_stop */
void fixture_async_start(FixtureAsyncHandler handler, void *context);
void fixture_async_stop(void *context);
int fixture_async_emit_from_thread(int value);
int fixture_async_stop_count(void);

#ifdef __cplusplus
}
#endif

#endif
