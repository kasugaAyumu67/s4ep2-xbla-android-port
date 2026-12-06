#pragma once
#include <cstdint>
struct AAudioStream; struct AAudioStreamBuilder;
typedef int32_t aaudio_result_t; typedef int32_t aaudio_data_callback_result_t;
#define AAUDIO_OK 0
#define AAUDIO_ERROR_DISCONNECTED (-899)
#define AAUDIO_CALLBACK_RESULT_CONTINUE 0
#define AAUDIO_FORMAT_PCM_FLOAT 2
#define AAUDIO_DIRECTION_OUTPUT 0
#define AAUDIO_SHARING_MODE_SHARED 0
#define AAUDIO_PERFORMANCE_MODE_NONE 10
#define AAUDIO_PERFORMANCE_MODE_LOW_LATENCY 12
#define AAUDIO_USAGE_GAME 14
#define AAUDIO_CONTENT_TYPE_MUSIC 2
typedef aaudio_data_callback_result_t (*AAudioStream_dataCallback)(AAudioStream*, void*, void*, int32_t);
typedef void (*AAudioStream_errorCallback)(AAudioStream*, void*, aaudio_result_t);
aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder** b);
const char* AAudio_convertResultToText(aaudio_result_t r);
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder*, int);
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder*, int32_t);
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder*, int32_t);
void AAudioStreamBuilder_setDirection(AAudioStreamBuilder*, int);
void AAudioStreamBuilder_setSharingMode(AAudioStreamBuilder*, int);
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder*, int);
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder*, AAudioStream_dataCallback, void*);
void AAudioStreamBuilder_setErrorCallback(AAudioStreamBuilder*, AAudioStream_errorCallback, void*);
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder*, AAudioStream**);
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder*);
aaudio_result_t AAudioStream_requestStart(AAudioStream*);
aaudio_result_t AAudioStream_requestStop(AAudioStream*);
aaudio_result_t AAudioStream_close(AAudioStream*);
int32_t AAudioStream_getBufferSizeInFrames(AAudioStream*);
void AAudioStreamBuilder_setFramesPerDataCallback(AAudioStreamBuilder*, int32_t);
void AAudioStreamBuilder_setUsage(AAudioStreamBuilder*, int32_t);
void AAudioStreamBuilder_setContentType(AAudioStreamBuilder*, int32_t);
int32_t AAudioStream_getSampleRate(AAudioStream*);
int32_t AAudioStream_getChannelCount(AAudioStream*);
int32_t AAudioStream_getFramesPerBurst(AAudioStream*);
aaudio_result_t AAudioStream_setBufferSizeInFrames(AAudioStream*, int32_t);
int32_t AAudioStream_getXRunCount(AAudioStream*);
