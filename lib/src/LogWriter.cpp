/********************************************************************************
 *   Copyright (C) 2010-2026 by Kalliope S.r.l. ( https://www.kalliope.com )    *
 *   Author(s):                                                                 *
 *              Francesco Lamonica      <f.lamonica@netresults.it>              *
 ********************************************************************************/

#include "LogWriter.h"

#include <QStringList>
#include <QDateTime>



/***************
 *             *
 *  LogWriter  *
 *             *
 ***************/


LogWriter::LogWriter(const WriterConfig &wc)
    : m_Config(wc)
    , m_logIsPaused(false)
{
    LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "LogWriter Started", LogMessage::getCurrentTstampString());
    LogMessage lm2(DEF_UNQL_LOG_STR, UNQL::LOG_DBG, "Opened with WriterConfig:\n" + wc.toString(), LogMessage::getCurrentTstampString());
    m_logMessageList.append(lm);
    m_logMessageList.append(lm2);
    m_pLogTimer = new QTimer(this);
}
 


/*!
  \brief In the class dtor we need to wait that underlying thread has finished to avoid crashes
  */
LogWriter::~LogWriter()
{
    m_logMessageList.clear();
    m_pLogTimer->stop();
    disconnect(m_pLogTimer);
    ULDBG << Q_FUNC_INFO;
}


/*!
 * \brief LogWriter::getWriterConfig
 * \return a const reference to the actual writer configuration
 */
const WriterConfig&
LogWriter::getWriterConfig() const
{ return m_Config; }


/*!
 * \brief LogWriter::isLoggingPaused
 * \return whether or not the logging is paused on this writer
 */
bool
LogWriter::isLoggingPaused() const
{ return m_logIsPaused; }


/*!
  \brief this method forces the logwriter to write the messages it has stored on the underlying device before its timer
  This function is useful to call before exiting the program using UniqLogger.
  */
void
LogWriter::flush()
{
    if (m_Config.compressMessages)
        compressMessages();
    this->writeToDevice();
}



/*!
 * \brief LogWriter::priv_writeToDevice this method is called from the internal timer in order to check if we have to add the
 * MARK string to the writer to show it's still alive and kicking. It will call the pure virtual writeToDevice() function.
 */
void
LogWriter::priv_writeToDevice()
{
    ULDBG << Q_FUNC_INFO << this << " writing on thread " << QThread::currentThread();

    if (m_logIsPaused) {
        ULDBG << "Not writing since logwriter is paused";
        return;
    }

    if (m_Config.writeIdleMark) {
        LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, " -- MARK -- ", LogMessage::getCurrentTstampString());
        mutex.lock();
        if ( m_logMessageList.empty() )
            m_logMessageList.append(lm);
        mutex.unlock();
    }

    if (m_Config.compressMessages)
        compressMessages();

    writeToDevice();
}


void
LogWriter::priv_startLogTimer()
{
    ULDBG << Q_FUNC_INFO << "executed in thread" << QThread::currentThread();
    m_pLogTimer->start(m_Config.writerFlushSecs * 1000);
}


void
LogWriter::priv_stopLogTimer()
{
    ULDBG << Q_FUNC_INFO << "executed in thread" << QThread::currentThread();
    m_pLogTimer->stop();
}


/*!
 * \brief LogWriter::activateWriter Starts (or restarts) the periodic flush timer on the
 *        worker thread that owns this LogWriter when transitioning from dormant to active.
 */
void
LogWriter::activateWriter()
{
    QMetaObject::invokeMethod(this, "priv_startLogTimer");
}


/*!
 * \brief LogWriter::deactivateWriter Synchronously flushes any buffered messages and
 *        stops the periodic flush timer on the worker thread when transitioning to dormant.
 */
void
LogWriter::deactivateWriter()
{
    this->flush();
    QMetaObject::invokeMethod(this, "priv_stopLogTimer");
}


/*!
 * \brief LogWriter::setWriterConfig will set a new set of configuration parameters on the specified LogWriter
 * \param wconf the configuration params we're going to set
 * \note the configuration is applied on the writer's thread and the call waits until it is applied, so it can wait for a
 *       write or a rotation running at that moment on that thread. Called on the writer's own thread, or when that thread
 *       is not running, it assigns directly.
 */
void
LogWriter::setWriterConfig(const WriterConfig &wconf)
{
    // The writer thread reads m_Config (timer tick, slots of the network writers): assign it there. Same hazard as
    // RemoteWriter::flush(): if the thread is running but its event loop has already exited, the call would block.
    if (thread() && thread()->isRunning() && QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, wconf]() { m_Config = wconf; }, Qt::BlockingQueuedConnection);
    }
    else {
        m_Config = wconf;
    }
}



/*!
  \brief this method creates a timer and enters the thread event loop
  */
void
LogWriter::run()
{
    connect(m_pLogTimer, SIGNAL(timeout()), this, SLOT(priv_writeToDevice()));

    ULDBG << Q_FUNC_INFO << this << "logtimer thread" << m_pLogTimer->thread() << "current thread" << QThread::currentThread();

    //We need to start the timer from the thread this object has been moved not from the one calling this method
    QMetaObject::invokeMethod(this, "priv_startLogTimer");
}
 


void
LogWriter::setMaximumAllowedMessages(int i_maxmsg)
{
    m_Config.maxMessageNum = i_maxmsg;
}



/*!
  \brief sets the milliseconds that will occur between each write on the device
  \param msec the milliseconds of the timeout
  */
void
LogWriter::setSleepingMilliSecs(int msec)
{
    m_Config.writerFlushSecs = msec / 1000;
    m_pLogTimer->setInterval(msec);
} 
 

/*!
  \brief adds a message to the internal list for later writing
  \param s the message to be logged
  */
void
LogWriter::appendMessage(const LogMessage &s)
{
    mutex.lock();
        if (!m_logIsPaused) {
            if (m_logMessageList.count() >= m_Config.maxMessageNum && m_Config.maxMessageNum > 0) {
                ULDBG << "Message List was full, discarding previous messages..." << this;
                m_logMessageList.removeFirst();
            }
            m_logMessageList.append(s);
        }
    mutex.unlock();
}
 


/*!
  \brief pause the logging of this LogWriter
  \param status the new pause status for this writer
  */
void
LogWriter::pauseLogging(bool status)
{
    m_logIsPaused = status;
}
 
/*!
 * \internal
 * \brief Compress all identical subsequent message (same raw message and
 *        same log level) inside the log message list, into a
 *        single log message
 */
void
LogWriter::compressMessages()
{
    mutex.lock();
    int nummsg = m_logMessageList.count();
    int i = 0;
    int j = 1;

    if (nummsg > 1)
    {
        QList<LogMessage> supportMsgList;
        QString endTstamp = m_logMessageList.at(i).endTstamp();
        unsigned int repetitions = m_logMessageList.at(i).repetitions(); //number of susbsequent messages
        while (j < nummsg)
        {
            if ((m_logMessageList.at(i).rawMessage() == m_logMessageList.at(j).rawMessage()) &&
                (m_logMessageList.at(i).level() == m_logMessageList.at(j).level()) &&
                (m_logMessageList.at(i).loggerName() == m_logMessageList.at(j).loggerName()) &&
                (m_logMessageList.at(i).instanceTag() == m_logMessageList.at(j).instanceTag()))
            {
                //subsequent messages, save end timestamp and look at next element
                if (m_logMessageList.at(j).endTstamp().isEmpty())
                {
                    endTstamp = m_logMessageList.at(j).initTstamp();
                }
                else
                {
                    endTstamp = m_logMessageList.at(j).endTstamp();
                }
                repetitions += m_logMessageList.at(j).repetitions();
                ++j;
            }
            else
            {
                QString loggerName = m_logMessageList.at(i).loggerName();
                QString instanceTag = m_logMessageList.at(i).instanceTag();
                UNQL::LogMessagePriorityType level = m_logMessageList.at(i).level();
                QString rawMsg = m_logMessageList.at(i).rawMessage();
                QString initTstamp = m_logMessageList.at(i).initTstamp();

                LogMessage msg(loggerName, level, rawMsg, initTstamp, endTstamp, repetitions);
                msg.setInstanceTag(instanceTag);
                msg.setFormatting(m_logMessageList.at(i).formatting());
                supportMsgList.append(msg);
                i = j;
                ++j;
                endTstamp = m_logMessageList.at(i).endTstamp();
                repetitions = m_logMessageList.at(i).repetitions();
            }

            if (j == nummsg)
            {
                //Don't want to skip last element
                QString loggerName = m_logMessageList.at(i).loggerName();
                QString instanceTag = m_logMessageList.at(i).instanceTag();
                UNQL::LogMessagePriorityType level = m_logMessageList.at(i).level();
                QString rawMsg = m_logMessageList.at(i).rawMessage();
                QString initTstamp = m_logMessageList.at(i).initTstamp();

                LogMessage msg(loggerName, level, rawMsg, initTstamp, endTstamp, repetitions);
                msg.setInstanceTag(instanceTag);
                msg.setFormatting(m_logMessageList.at(i).formatting());
                supportMsgList.append(msg);
            }
        }

        m_logMessageList = supportMsgList;
    }
    mutex.unlock();
}
