#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int32_t sceNetInit(void);
int32_t sceNetPoolCreate(const char *name, int32_t size, int32_t flags);
void sceNetPoolDestroy(int32_t poolId);
void sceNetTerm(void);
#ifdef __cplusplus
}
#endif
