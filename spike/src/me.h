#pragma once
#include "ai.h"
#ifdef __cplusplus
extern "C" {
#endif
int  meStart(void);                 // 0 ok, <0 not available
void mePost(struct Job* j);         // start a batch; returns at once
int  meWait(void);                  // 0 done, <0 timed out
#ifdef __cplusplus
}
#endif
