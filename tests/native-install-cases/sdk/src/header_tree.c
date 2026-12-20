#include "native_cases/header_tree.h"
int fixture_tree_count = 1;
int fixture_tree_root(int value) { return value; }
int fixture_tree_port(int value) { return value + 1; }
int fixture_tree_send(int value) { return value + 2; }
int fixture_tree_packet(int value) { return value + 3; }
