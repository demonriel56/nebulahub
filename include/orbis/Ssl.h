#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int32_t sceSslInit(size_t poolSize);
void sceSslTerm(void);
#ifdef __cplusplus
}
#endif
