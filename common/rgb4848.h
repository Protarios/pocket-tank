#pragma once
/* Optional 4848 experiments. Enable FLIP alone for Test8 or add COPY_PAUSE for Test9. */
// #define PT_4848_FLIP 1
// #define PT_4848_COPY_PAUSE 1
// #define PT_4848_BUFFER_LINES 24

#if defined(PT_4848_COPY_PAUSE) && defined(PT_4848_FLIP)
#include <stdatomic.h>
extern atomic_bool pt_rgb_copy_active;
#endif
