#ifndef CP3_TEST_TCP_H
#define CP3_TEST_TCP_H
#include "network.h"
#define TCP_OFFSET 3
enum TcpStatus { TcpReady = 1, TcpClosed = 0 };
#ifdef __cplusplus
extern "C" {
#endif
int fixture_tree_send(int value);
extern int fixture_tree_count;
#ifdef __cplusplus
}
#endif
#endif
