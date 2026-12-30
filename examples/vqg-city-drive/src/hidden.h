/* x86_64 only: qenlink has no GOT, so extern data must be hidden. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#pragma GCC visibility push(hidden)
