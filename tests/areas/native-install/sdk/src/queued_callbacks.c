#include "native_cases/queued_callbacks.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

static FixtureQueuedHandler registered_handler;
static void *registered_context;
static int stops;

void fixture_callbacks_start(FixtureQueuedHandler handler, void *context) {
    registered_handler = handler;
    registered_context = context;
    handler(2, context);
}

void fixture_callbacks_stop(void *context) {
    ++stops;
    if (registered_context == context) {
        registered_handler = 0;
        registered_context = 0;
    }
}

struct Work {
    FixtureQueuedHandler handler;
    void *context;
    int value;
};

#ifdef _WIN32
static DWORD WINAPI notify(void *argument) {
    const struct Work *work = argument;
    work->handler(work->value, work->context);
    return 0;
}
#else
static void *notify(void *argument) {
    const struct Work *work = argument;
    work->handler(work->value, work->context);
    return 0;
}
#endif

int fixture_callbacks_emit_from_thread(int value) {
    if (!registered_handler) return 0;
    struct Work work = {registered_handler, registered_context, value};
#ifdef _WIN32
    HANDLE thread = CreateThread(0, 0, &notify, &work, 0, 0);
    if (!thread) return -1;
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
#else
    pthread_t thread;
    if (pthread_create(&thread, 0, &notify, &work)) return -1;
    pthread_join(thread, 0);
#endif
    return 1;
}

int fixture_callbacks_stop_count(void) {
    return stops;
}

void fixture_callbacks_start_text(FixtureTextHandler handler, void *context) {
    char text[] = "copy me";
    handler(text, context);
    text[0] = 'X';
    handler(text, context);
    handler(0, context);
}

void fixture_callbacks_stop_text(void *context) { (void)context; }
