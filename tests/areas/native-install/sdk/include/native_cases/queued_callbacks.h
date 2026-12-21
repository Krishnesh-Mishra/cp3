#ifndef CP3_NATIVE_INSTALL_CASES_QUEUED_CALLBACKS_H
#define CP3_NATIVE_INSTALL_CASES_QUEUED_CALLBACKS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*FixtureQueuedHandler)(int value, void *context);

/** @cp3 queued_callback fixture_callbacks_stop */
void fixture_callbacks_start(FixtureQueuedHandler handler, void *context);
void fixture_callbacks_stop(void *context);
int fixture_callbacks_emit_from_thread(int value);
int fixture_callbacks_stop_count(void);
typedef void (*FixtureTextHandler)(const char *text, void *context);
/** @cp3 queued_callback fixture_callbacks_stop_text */
void fixture_callbacks_start_text(FixtureTextHandler handler, void *context);
void fixture_callbacks_stop_text(void *context);

#ifdef __cplusplus
}
#endif

#endif
