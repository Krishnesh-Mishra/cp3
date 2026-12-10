// Temporary forwarding header: the std/buffer -> std/data move agent owns
// the real rename of buffer.hpp to data.hpp; this shim keeps concurrent
// consumers (std/network) building until that lands.
#pragma once

#include "cp3/std/buffer.hpp"
