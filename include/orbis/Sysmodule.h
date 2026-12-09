#pragma once
#include <stdint.h>
typedef enum OrbisSysModuleInternal {
    ORBIS_SYSMODULE_INTERNAL_HTTP = 0x8000000A,
    ORBIS_SYSMODULE_INTERNAL_SSL = 0x8000000B,
    ORBIS_SYSMODULE_INTERNAL_NET = 0x8000001C
} OrbisSysModuleInternal;
#ifdef __cplusplus
extern "C" {
#endif
uint32_t sceSysmoduleLoadModuleInternal(OrbisSysModuleInternal moduleId);
#ifdef __cplusplus
}
#endif
