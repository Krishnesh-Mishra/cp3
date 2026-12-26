#include "native_cases/registrations.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

static Transform transform;
static void (*notify_text)(const char *);
static void (*audit_handler)(int);

static int triple(int input) { return input * 3; }
Transform get_transform(void) { return triple; }
int register_transform(Transform next) {
    transform = next;
    return next ? 17 : 0;
}
int trigger_transform(int input) { return transform ? transform(input) : -1; }
void unregister_transform(void) { transform = 0; }
void on_audit(void (*handler)(int)) { audit_handler = handler; }
void stop_audit(void) { audit_handler = 0; }
void audit(int value) { if (audit_handler) audit_handler(value); }
void watch_text(void (*notify)(const char *)) { notify_text = notify; }
void unwatch_text(void) { notify_text = 0; }

#ifdef _WIN32
static DWORD WINAPI send_text(void *unused) {
#else
static void *send_text(void *unused) {
#endif
    (void)unused;
    char text[] = "first";
    notify_text(text);
    text[0] = 'F';
    notify_text(text);
    return 0;
}

int post_text(void) {
    if (!notify_text) return 0;
#ifdef _WIN32
    HANDLE thread = CreateThread(0, 0, send_text, 0, 0, 0);
    if (!thread) return -1;
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
#else
    pthread_t thread;
    if (pthread_create(&thread, 0, send_text, 0)) return -1;
    pthread_join(thread, 0);
#endif
    return 1;
}
