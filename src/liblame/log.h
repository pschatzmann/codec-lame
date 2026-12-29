#pragma once
#include <stdio.h>
#include "config.h"
#define MAX_LOG_LEN 512
#ifdef __cplusplus
extern "C" 
#endif
void print_log(const char* file, int line, const char* current_level);

extern char log_msg[MAX_LOG_LEN];


#if USE_LOGGING_HACK

    #define DEBUGF  lame_debugf 
    #define ERRORF  lame_errorf
    #define MSGF    lame_msgf

    #define lame_log_(level, ...) do { snprintf(log_msg, MAX_LOG_LEN, __VA_ARGS__); print_log(__FILE__, __LINE__, level); } while (0)
    #define lame_errorf(gfc, ...) lame_log_("Error", __VA_ARGS__)
    #define lame_msgf(gfc, ...) lame_log_("Info", __VA_ARGS__)
    #if USE_DEBUG
        #define lame_debugf(gfc, ...) lame_log_("Debug", __VA_ARGS__)
    #else
        #define lame_debugf(gfc, ...) do {} while (0)
    #endif
#endif
