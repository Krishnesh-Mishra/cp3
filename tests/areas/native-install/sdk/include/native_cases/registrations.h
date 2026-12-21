#pragma once
#ifdef __cplusplus
extern "C" {
#endif

typedef int (*Transform)(int);
int register_transform(Transform transform);
int trigger_transform(int input);
void unregister_transform(void);
Transform get_transform(void);
void watch_text(void (*notify)(const char *));
int post_text(void);
void unwatch_text(void);
/** @cp3 retain_callback audit */
void on_audit(void (*handler)(int));
/** @cp3 release_callback audit */
void stop_audit(void);
void audit(int value);
/** @cp3 retain_callback incomplete */
void orphan_callback(void (*handler)(int));

#ifdef __cplusplus
}
#endif
