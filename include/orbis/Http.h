#pragma once
#include <stddef.h>
#include <stdint.h>
#include <orbis/_types/http.h>
#ifdef __cplusplus
extern "C" {
#endif
int32_t sceHttpCreateConnectionWithURL(int32_t templateId, const char *url, bool isKeepalive);
int32_t sceHttpCreateRequestWithURL(int32_t connId, int32_t method, const char *url, uint64_t contentLength);
int32_t sceHttpCreateTemplate(int32_t httpCtxId, const char *userAgent, int32_t httpVer, int32_t proxy);
int32_t sceHttpDeleteConnection(int32_t connId);
int32_t sceHttpDeleteRequest(int32_t reqId);
int32_t sceHttpDeleteTemplate(int32_t templateId);
int32_t sceHttpGetResponseContentLength(int32_t reqId, int32_t *result, size_t *contentLength);
int32_t sceHttpGetStatusCode(int32_t reqId, int32_t *statusCode);
int32_t sceHttpInit(int32_t memId, int32_t sslId, size_t poolSize);
int32_t sceHttpReadData(int32_t reqId, void *data, uint32_t size);
int32_t sceHttpSendRequest(int32_t reqId, const void *postData, size_t size);
int32_t sceHttpSetConnectTimeOut(int32_t id, uint32_t usec);
int32_t sceHttpSetResolveTimeOut(int32_t id, uint32_t usec);
int32_t sceHttpSetSendTimeOut(int32_t id, uint32_t usec);
int32_t sceHttpTerm(int32_t httpCtxId);
#ifdef __cplusplus
}
#endif
