/********************************************************************************
 *   Copyright (C) 2008-2026 by Kalliope S.r.l. ( https://www.kalliope.com )    *
 *   Author(s):                                                                 *
 *              Francesco Lamonica      <f.lamonica@netresults.it>              *
 ********************************************************************************/

#ifndef UNQL_EXTERNAL_LOGGER_INCS
#define UNQL_EXTERNAL_LOGGER_INCS

#include <QThread>
#include <QStringList>
#include <QMutex>
#include <QTimer>
#include <QDebug>

#include "LogMessage.h"
#include "WriterConfig.h"

class LogWriter: public QObject
{
    Q_OBJECT

    QString m_lastMessage;

    friend class UniqLogger;
    /*! \brief Returns a copy of the configuration taken while holding the writer's mutex. */
    WriterConfig lockedConfigCopy() const;

protected:
    QTimer *m_pLogTimer;
    QList<LogMessage> m_logMessageList;
    WriterConfig m_Config;
    bool m_logIsPaused;
    mutable QMutex mutex;

    void compressMessages();

protected Q_SLOTS:
    virtual void writeToDevice()=0;
    void priv_writeToDevice();
    void priv_startLogTimer(); // <-- BEWARE this method is called with invokeMethod do NOT change its name
    /*! \brief Stops the periodic log timer on the worker thread. */
    void priv_stopLogTimer();

public:
    LogWriter(const WriterConfig &);
    virtual ~LogWriter();

    /*! \brief Starts (or restarts) the periodic flush timer on the worker thread when transitioning from dormant to active. */
    virtual void activateWriter();
    /*! \brief Synchronously flushes buffered messages and stops the periodic flush timer when transitioning to dormant state. */
    virtual void deactivateWriter();

    const WriterConfig& getWriterConfig() const;
    bool isAlreadyConfigured() const;
    bool isLoggingPaused() const;

    /* SETTERs */
    void setSleepingMilliSecs(int);
    void setMaximumAllowedMessages(int);
    void appendMessage(const LogMessage&);
    virtual void run();
    void pauseLogging(bool);
    virtual void flush();
    /*! \brief Sets a new configuration. It is applied on the writer's thread and the call waits until it is applied, so it
        can wait for a write or rotation running at that moment on that thread; called on the writer's own thread, or when
        that thread is not running, it assigns directly. */
    virtual void setWriterConfig( const WriterConfig &wconf);
};

#endif

