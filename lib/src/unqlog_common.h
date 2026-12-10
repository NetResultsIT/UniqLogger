#ifndef UNQL_GLOBAL_INCS
#define UNQL_GLOBAL_INCS

#if defined(__aarch64__) && __has_include(<arm_acle.h>)
#include <arm_acle.h>
#endif

#ifdef ENABLE_UNQL_DBG
    #define ULDBG qDebug()
#else
    #define ULDBG if (true) {} else qDebug()
#endif

#ifdef WIN32
 #ifdef ULOG_LIB_EXPORTS
   #define ULOG_LIB_API __declspec(dllexport)
 #else
   #define ULOG_LIB_API __declspec(dllimport)
 #endif
#else
 #define ULOG_LIB_API
#endif

namespace UNQL {

enum LogMessagePriorityType
{
    LOG_FATAL       = 0,
    LOG_EMERGENCY   = 5,
    LOG_ALARM       = 8,
    LOG_ALERT       = 8,
    LOG_CRITICAL    = 10,
    LOG_ERROR       = 50,
    LOG_WARNING     = 100,
    LOG_NOTICE      = 500,
    LOG_INFO        = 1000,
    LOG_DBG         = 10000,
    LOG_DBG_ALL     = 100000,
    LOG_TRACE       = 100000,
    LOG_OFF         = -1,
    /*! level of the messages written by \c Logger::monitor() */
    LOG_MONITOR     = -10,
    /*! written whatever the accepted verbosity level of the logger, through \c log() and \c << */
    LOG_FORCED      = -100
};


enum LogStreamManipType
{
    eom,
    EOM=eom,
    fls,
    FLS=fls
};


enum ErrorType
{
    UnqlErrorNoError                    =  0,
    UnqlErrorFileNotWritable            = -1,
    UnqlErrorWriterConfigIncompatible   = -10,
    UnqlErrorWriterConfigNotSane        = -11,
    UnqlErrorImpossibleToCreateLogger   = -20,
    UnqlErrorImpossibleToCreateWriter   = -21
};

#define DEF_UNQL_TSTAMP_FMT "yyyy-MM-dd HH:mm:ss"
#define DEF_UNQL_INSTANCE_NAME "UNQL"
#define DEF_UNQL_LOG_STR DEF_UNQL_INSTANCE_NAME

// Used for FileWriter when timerotation is enabled
//NOTE: if you change these values, you must also change the regexp value in FileWriter::removeLeftoversFromPreviousRun
#ifdef WIN32
#define DEF_UNQL_TIME_ROTATION_FMT "yyyy-MM-ddTHH_mm_ss"
#define DEF_UNQL_TIME_ROTATION_SUFFIX "-yyyy-MM-ddTHH_mm_ss"
#else
#define DEF_UNQL_TIME_ROTATION_FMT "yyyy-MM-ddTHH:mm:ss"
#define DEF_UNQL_TIME_ROTATION_SUFFIX "-yyyy-MM-ddTHH:mm:ss"
#endif
}

#endif
