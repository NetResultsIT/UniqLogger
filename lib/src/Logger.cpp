/********************************************************************************
 *   Copyright (C) 2010-2026 by Kalliope S.r.l. ( https://www.kalliope.com )    *
 *   Author(s):                                                                 *
 *              Francesco Lamonica      <f.lamonica@netresults.it>              *
 ********************************************************************************/

#include "Logger.h"
#include "LogWriter.h"

#include <QStringList>
#include <QDateTime>
#include <QMutexLocker>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iostream>

namespace {
/*!
 * \brief the mutex that serializes the std::cout output of all loggers, so that their lines are not mixed
 * It is a leaf: nothing else is taken while it is held, and it is held only around the write to std::cout. qDebug() is
 * called without it: the Qt message handler (code of the application, installed with qInstallMessageHandler) can log
 * through any logger, also one that prints to the console, and Qt hands each qDebug() message to it whole.
 * A function-local static, so its construction is thread safe.
 */
QMutex &consoleMutex()
{
    static QMutex mutex;
    return mutex;
}

/*!
 * \brief the priority of the message being streamed by the calling thread
 * \param i_buffers the stream buffers of a logger, its mutex must be held
 * \return the priority of the buffer of the calling thread; LOG_INFO (the default of BufferOfStrings) when it has none
 */
UNQL::LogMessagePriorityType streamPriorityOfCurrentThread(const QMap<QThread*, BufferOfStrings> &i_buffers)
{
    const QMap<QThread*, BufferOfStrings>::const_iterator it = i_buffers.constFind(QThread::currentThread());
    return it == i_buffers.constEnd() ? UNQL::LOG_INFO : it.value().priority();
}

/*!
 * \brief tells if a part streamed at the given priority is needed: it reaches the writers or the console
 * The same rule is applied when the part is streamed and when the message is dispatched.
 */
bool isStreamPartUsed(const Logger &i_logger, UNQL::LogMessagePriorityType i_priority)
{
    return i_logger.isLevelEnabled(i_priority) || i_logger.printToStdOut() || i_logger.printToQDebug();
}
}


// For the stream operators whose conversion is the library's own (numbers, characters, C strings): checks that the
// part is used, converts it and appends it in one critical section of muxMessages (one lock per part; measured faster
// than checking and appending under two locks). Not for QVariant: its conversion can run code of the application
// (QMetaType converters), which must not run under the mutex. It returns from the calling operator.
#define UNQL_APPEND_IF_USED(EXPR) \
    do { \
        QMutexLocker lockOfParts(&muxMessages); \
        if (!isStreamPartUsed(*this, streamPriorityOfCurrentThread(m_bufferedStreamMessages))) \
            return *this; \
        m_bufferedStreamMessages[QThread::currentThread()].append(EXPR); \
    } while (0)

/*!
  */
Logger::Logger()
{
    m_logDeviceList.clear();
    m_timeStampFormat = DEF_UNQL_TSTAMP_FMT;
    m_moduleName = "Generic Module";
    m_logVerbosityAcceptedLevel = UNQL::LOG_INFO;
    m_logVerbosityDefaultLevel = UNQL::LOG_INFO;
    m_spacingString = ' ';
    m_startEncasingChar = '[';
    m_endEncasingChar = ']';
    m_printInstanceTag = false;
    m_printToQDebug = false;
    m_printToStdOut = false;
    m_printThreadID = false;
}

/*!
  \brief the destructor
  \note a Logger must not be used by another thread while it is being deleted: the destructor reads the list of its
        writers without holding the lock that protects it
  */
Logger::~Logger()
{
    ULDBG << Q_FUNC_INFO << "Deleting logger " << m_moduleName;

    //before emptying the list, notify it to uniqlogger
    emit writersToDelete(m_logDeviceList);
    m_logDeviceList.clear();
}



/*!
 * \brief Logger::getVerbosityLevel
 * \return the current logging priority level of this logger (for the calling thread)
 */
int
Logger::getVerbosityLevel() const
{
    {
        // the streaming threads insert and remove their buffers in this map
        QMutexLocker lockOfParts(&muxMessages);
        const QMap<QThread*, BufferOfStrings>::const_iterator it = m_bufferedStreamMessages.constFind(QThread::currentThread());
        if (it != m_bufferedStreamMessages.constEnd())
            return static_cast<int>(it.value().priority());
    }
    return m_logVerbosityDefaultLevel;
}




/*!
  \brief gets the verbosity level of this logger
  */
int
Logger::getVerbosityAcceptedLevel() const
{ return m_logVerbosityAcceptedLevel; }



/*!
  \brief sets the verbosity level of this logger
  \param v the value that must be reached before the actual logging take place
  */
void
Logger::setVerbosityAcceptedLevel(const int &v)
{ m_logVerbosityAcceptedLevel = v; }




/*!
  \brief gets the default verbosity level of this logger
  */
int
Logger::getVerbosityDefaultLevel() const
{ return m_logVerbosityDefaultLevel; }


/*!
  \brief tells if a message of the given level passes the level filter of this logger and is sent to its writers
  \param level the level of the message
  \return true if a message of this level is sent to the writers of this logger: LOG_FORCED always, LOG_OFF never,
  any other level when it is not above the accepted level
  Use it to skip building expensive arguments of a message that would be dropped. log(), log() at the default level
  and operator<< all follow it. Console printing (printToStdOut(), printToQDebug()) is not filtered by level.
  \note The stream operators use it: a part streamed with operator<< while the level of its message is not enabled
  and both console outputs are off is dropped at that moment, without being formatted. Raising the accepted level
  afterwards (or switching the console on) does not bring it back; only the parts streamed later are kept.
  \version 1.4.0
  */
bool
Logger::isLevelEnabled(int level) const
{
    return level == UNQL::LOG_FORCED || (level != UNQL::LOG_OFF && level <= m_logVerbosityAcceptedLevel);
}



/*!
  \brief sets the verbosity default level of this logger
  \param v the value that must be reached before the actual logging take place
  The default value takes place whenever during the log() function call no level is specified
  */
void
Logger::setVerbosityDefaultLevel(const int &v)
{ m_logVerbosityDefaultLevel = v; }



/*!
  \brief change the timestamp format for this logger
  \param s is the string reprensenting the timestamp format, the default is HH:mm:ss (hour:minutes:seconds)
  \note for valid format see Qt::QDateTime valid formats. Most common is: yyyy-MM-dd HH:mm:ss.zzz
  */
void
Logger::setTimeStampFormat(const QString &s)
{ m_timeStampFormat = s; }


/*!
  \brief change the starting end ending characters that are used for this logger
  \param startChar is the starting character that encases the module names and priority levels, the default is '['
  \param endChar is the ending character that encases the module names and priority levels, the default is ']'
  */
void
Logger::setEncasingChars(const QChar &startChar, const QChar &endChar)
{
    m_startEncasingChar = startChar;
    m_endEncasingChar = endChar;
}



/*!
  \brief change the spacing character that is used for this logger
  \param spStr is the spacing string that separates the module names and priority levels, the default is ' '
  */
void
Logger::setSpacingString(const QString &spStr)
{ m_spacingString = spStr; }



/*!
  \brief sets the name for this logger, as it will appear in the log messages
  \param s the logger modulename
  */
void
Logger::setModuleName(const QString &s)
{
    log(UNQL::LOG_INFO, "Changing logger name from %s to %s", m_moduleName.toUtf8().constData(), s.toUtf8().constData());
    m_moduleName = s;
}


void
Logger::setInstanceTag(const QString &instanceTag)
{
    m_instanceTag = instanceTag;
}



/*!
  \brief adds a new logwriter to this logger
  \param el the pointer to a new LogWriter
  \return a negative value if an error occurred, 0 otherwise
  this method will add a new LogWriter to which this logger will dispatch its messages
  */
int
Logger::addLogDevice(LogWriter *el)
{
    QMutexLocker lock(&muxDevices);
    if (m_logDeviceList.contains(el))
        return -1;

    m_logDeviceList.append(el);
    return 0;
}


/*!
 * \brief Logger::removeLogDevice removes a logwriter from this logger
 * \param el the pointer to the writer we want to remove
 * \return a negative value if an error occurred, 0 otherwise
  this method will remove a LogWriter from the ones this logger dispatches its messages
 */
int
Logger::removeLogDevice(LogWriter *el)
{
    QMutexLocker lock(&muxDevices);
    if (!m_logDeviceList.contains(el))
        return -1;

    m_logDeviceList.removeAll(el);
    return 0;
}
 

void
Logger::dispatchMessage(const LogMessage &m)
{
    QMutexLocker lock(&muxDevices);
    for (int i=0; i<m_logDeviceList.count(); i++)
    {
        if (m_logDeviceList.at(i) == nullptr)
            qWarning() << "NULL WRITER";
        else
            m_logDeviceList.at(i)->appendMessage(m);
    }
}


/*!
 * \brief Logger::flush forces this Logger to write all its messages to the connected writers
 */
void
Logger::flush()
{
    this->dispatchBufferedMessages();

    QMutexLocker lock(&muxDevices);
    for (int i=0; i<m_logDeviceList.count(); i++)
    {
        m_logDeviceList.at(i)->flush();
    }
}



void
Logger::monitor(const QVariant &d, const QString &key, const QString &desc)
{
    bool status = false;

    muxMonitorVar->lock();
    if (m_varMonitorMap->contains(key)) {
        ULDBG  << key << " is in the map, checking its status...";
        status = (*m_varMonitorMap)[key];
        ULDBG << key << " monitor status is " << status;
    }
    else {
        ULDBG << key << " is not in the map... adding it";
        m_varMonitorMap->insert(key, false);
    }

    if (status) {
        LogMessage lm(m_moduleName, UNQL::LOG_MONITOR, desc + ": " + d.toString(),
                      QDateTime::currentDateTime().toString(m_timeStampFormat));

        QPair<QChar,QChar> encasingPair(m_startEncasingChar, m_endEncasingChar);
        LogMessageFormatting lmf(m_spacingString, encasingPair);
        if (m_printInstanceTag)
            lm.setInstanceTag(m_instanceTag);
        lm.setFormatting(lmf);
        dispatchMessage(lm);
    }
    else {
        ULDBG << "not monitoring " << key << " is not enabled in the map";
    }
    muxMonitorVar->unlock();
}


/*!
 * \brief Logger::priv_addThreadPointer adds the thread pointer to the message
 * \param i_msg the message that should be modified to include the thread pointer
 * \return a new string with the thread pointer included
 */
QString Logger::priv_addThreadPointer(const QString &i_msg)
{
    QString msg = i_msg;
    if (Q_UNLIKELY(m_printThreadID)) {
        msg = QString("(Th. 0x%1) %2").arg((quint64)QThread::currentThread(), 0, 16).arg(i_msg);
    };

    return msg;
}


/*!
  \brief log a message with a given priority
  \param i_priority the priority of the message
  \param i_msg the message to be logged
  */
void
Logger::priv_log(int i_priority, const QString &i_msg)
{
    UNQL::LogMessagePriorityType lev = selectCorrectLogLevel(i_priority);


    QString msg = priv_addThreadPointer(i_msg);

    QPair<QChar,QChar> encasingPair(m_startEncasingChar, m_endEncasingChar);
    LogMessageFormatting lmf(m_spacingString, encasingPair);
    LogMessage lm(m_moduleName, lev, msg, QDateTime::currentDateTime().toString(m_timeStampFormat));

    if (m_printInstanceTag)
        lm.setInstanceTag(m_instanceTag);
    lm.setFormatting(lmf);
    dispatchMessage(lm);
}



UNQL::LogMessagePriorityType
Logger::selectCorrectLogLevel(int chosenPriority) const
{
    if (chosenPriority == UNQL::LOG_FORCED || chosenPriority == UNQL::LOG_MONITOR)
        return static_cast<UNQL::LogMessagePriorityType>(chosenPriority);

    UNQL::LogMessagePriorityType loglevel = UNQL::LOG_OFF;

    if (chosenPriority >= UNQL::LOG_DBG_ALL)
        loglevel = UNQL::LOG_DBG_ALL;
    else if (chosenPriority >= UNQL::LOG_DBG)
        loglevel = UNQL::LOG_DBG;
    else if (chosenPriority >= UNQL::LOG_INFO)
        loglevel = UNQL::LOG_INFO;
    else if (chosenPriority >= UNQL::LOG_NOTICE)
        loglevel = UNQL::LOG_NOTICE;
    else if (chosenPriority >= UNQL::LOG_WARNING)
        loglevel = UNQL::LOG_WARNING;
    else if (chosenPriority >= UNQL::LOG_ERROR)
        loglevel = UNQL::LOG_ERROR;
    else if (chosenPriority >= UNQL::LOG_CRITICAL)
        loglevel = UNQL::LOG_CRITICAL;
    else if (chosenPriority >= UNQL::LOG_ALARM)
        loglevel = UNQL::LOG_ALARM;
    else if (chosenPriority >= UNQL::LOG_EMERGENCY)
        loglevel = UNQL::LOG_EMERGENCY;
    else if (chosenPriority >= UNQL::LOG_FATAL)
        loglevel = UNQL::LOG_FATAL;

    return loglevel;
}


/*!
 * \brief Logger::printToStdOut will enable or disable the printout of logged message to stdout
 * \param enable the new status of the std::cout printout
 * \note the printing will \em not take log priority into account so \em every message will be printed to std::cout
 * The purpose of this function is to cleanup code during debugging and allow programmers see all the messages that might go into log files
 * directly on console
 * \note the lines of all loggers are printed one at a time (a process wide mutex is held while a line is written)
 * When it is on, the parts streamed with operator<< are kept whatever the level of their message, so that the message can be printed
 */
void Logger::printToStdOut(bool enable)
{ m_printToStdOut = enable; }


/*!
 * \brief Logger::printToQDebug
 * \param enable the new status of the qDebug() printout
 * \note the printing will \em not take log priority into account so \em every message will be printed with qDebug()
 * The purpose of this function is to cleanup code during debugging and allow programmers see all the messages that might go into log files
 * directly on console
 * \note qDebug() is called without any lock of the library held: a Qt message handler (qInstallMessageHandler) can log
 * through any logger, also one that prints to the console (a handler that logs through a logger with printToQDebug on
 * calls itself again)
 * When it is on, the parts streamed with operator<< are kept whatever the level of their message, so that the message can be printed
 */
void Logger::printToQDebug(bool enable)
{ m_printToQDebug = enable; }


/*!
 * \brief Logger::printThreadID
 * \param enable the new status of the thread ID printing
 * The purpose of this method is to enable the logging of the thread ID that is currently executing the log message
 */
void Logger::printThreadID(bool enable)
{ m_printThreadID = enable; }


void Logger::printTag(bool enable)
{ m_printInstanceTag = enable; }


QString
Logger::prependInstanceTagIfRequired(const QString &message) const
{
    if (m_printInstanceTag && !m_instanceTag.isEmpty())
        return "[" + m_instanceTag + "] " + message;

    return message;
}


/*!
 * \brief Logger::printAlsoToConsoleIfRequired will print out to std::cout and/or with qDebug() (that is std::cerr but with different timing due to buffering)
 * \param mess the QString containing the message to print
 */
void Logger::printAlsoToConsoleIfRequired(const QString &mess)
{
    if (!m_printToQDebug && !m_printToStdOut)
        return;

    // the text is built outside the mutex
    const QString m = prependInstanceTagIfRequired(priv_addThreadPointer(mess));
    const std::string out = m_printToStdOut ? m.toStdString() : std::string();

    // without a lock: the Qt message handler may log through another logger that prints to the console
    if (m_printToQDebug)
        qDebug() << m;
    if (m_printToStdOut) {
        QMutexLocker lock(&consoleMutex()); // one line at a time; a leaf, no code of the application runs under it
        std::cout << out << std::endl;
    }
}

/*!
 * \brief formatLogText formats printf-style arguments into a buffer of UNQL_ERRMSG_SIZE bytes
 * \param i_format the printf format
 * \param i_args the arguments
 * \return the text; when it filled the buffer, an incomplete UTF-8 sequence at its end is dropped
 */
static QString
formatLogText(const char *i_format, va_list i_args)
{
    char buffer[UNQL_ERRMSG_SIZE];

#if defined(_MSC_VER) && _MSC_VER < 1400
    _vsnprintf(buffer, UNQL_ERRMSG_SIZE-1, i_format, i_args);
#else
    vsnprintf(buffer, UNQL_ERRMSG_SIZE-1, i_format, i_args);
#endif
    buffer[UNQL_ERRMSG_SIZE-1] = '\0';

    size_t len = strlen(buffer);
    if (len == UNQL_ERRMSG_SIZE-2) {
        // the text was probably cut: do not leave half of a UTF-8 character at its end
        size_t pos = len;
        int continuation = 0;
        while (pos > 0 && continuation < 3 && (static_cast<unsigned char>(buffer[pos-1]) & 0xC0) == 0x80) {
            --pos;
            ++continuation;
        }
        if (pos > 0) {
            const unsigned char lead = static_cast<unsigned char>(buffer[pos-1]);
            if (lead >= 0xC0) {
                const int seqLen = (lead >= 0xF0) ? 4 : (lead >= 0xE0) ? 3 : 2;
                if (seqLen > continuation + 1)
                    len = pos - 1;
            }
        }
    }

    return QString::fromUtf8(buffer, static_cast<int>(len));
}

/*!
  \brief this is the main method called to log a message on this logger module
  \param priority is the priority level (and string) that will be logged along with the message
  \param mess is the C string containing the message to be logged
  This function uses variadic argument so that the message can be in the printf() formatting
  \note the message is written when isLevelEnabled(priority) is true, the same rule as operator<<. Since 1.4.0 a message
  with priority LOG_OFF is not written; before it was written with the level name UNKNOWN.
  */
void
Logger::log(int priority, const char* mess, ...)
{
    const bool written = isLevelEnabled(priority);
    if (!written && !m_printToStdOut && !m_printToQDebug) {
        // neither the writers nor the console want the message: do not format it
        ULDBG << "Won't log message " << mess << "because it's priority ("
              << priority << ") was not high enough for this logger (" << m_logVerbosityAcceptedLevel << ")";
        return;
    }

    va_list args;
    va_start(args, mess);
    const QString msg = formatLogText(mess, args);
    va_end(args);

    printAlsoToConsoleIfRequired(msg);

    if (written)
    {
        priv_log(priority, msg);
    }
    else {
        ULDBG << "Won't log message " << mess << "because it's priority ("
              << priority << ") was not high enough for this logger (" << m_logVerbosityAcceptedLevel << ")";
    }
}



/*!
  \brief this is an overloaded method to allow logging with the default priority level
  \param mess the message to be logged
  Since the message can be in printf() format we have to parse the variadic args and then use the base log() function passing the already
  reconstructed text message.
  */
void
Logger::log(const char* mess, ...)
{
    const bool written = isLevelEnabled(m_logVerbosityDefaultLevel);
    if (!written && !m_printToStdOut && !m_printToQDebug) {
        // neither the writers nor the console want the message: do not format it
        ULDBG << "Won't log message " << mess << "because it's priority ("
              << m_logVerbosityDefaultLevel << ") was not high enough for this logger (" << m_logVerbosityAcceptedLevel << ")";
        return;
    }

    va_list args;

    va_start(args,mess);
    const QString msg = formatLogText(mess, args);
    va_end(args);

    printAlsoToConsoleIfRequired(msg);

    if (written)
    {
        priv_log(m_logVerbosityDefaultLevel, msg);
    }
    else {
        ULDBG << "Won't log message " << msg << "because it's priority ("
              << m_logVerbosityDefaultLevel << ") was not high enough for this logger (" << m_logVerbosityAcceptedLevel << ")";
    }
}



void
Logger::dispatchBufferedMessages()
{
    BufferOfStrings bos;

    // only the buffer of the calling thread is taken under the mutex: joining, printing to the console and
    // dispatching to the writers do not hold it, so other threads can stream meanwhile
    muxMessages.lock();
    bos = m_bufferedStreamMessages.take(QThread::currentThread());
    muxMessages.unlock();
    //qDebug() << "buffer of thread" << QThread::currentThread() << "has " << bos.count() << "messages" << bos.list();

    if (bos.count() > 0) {
        const QString s = bos.list().join(m_spacingString);
        printAlsoToConsoleIfRequired(s);
        const int p = bos.priority();
        if ( isLevelEnabled(p) ) {

            this->priv_log(p, s);
        }
    }
}


Logger&
Logger::operator<< ( const UNQL::LogMessagePriorityType& lmt )
{
    muxMessages.lock();
        const UNQL::LogMessagePriorityType currentPriority = m_bufferedStreamMessages.value(QThread::currentThread()).priority();
    muxMessages.unlock(); // <-- We need to unlock since dispatchBufferedMessages() will try to acquire the mutex

    if(lmt != currentPriority) {
        dispatchBufferedMessages();
    }

    muxMessages.lock();
        m_bufferedStreamMessages[QThread::currentThread()].setPriority(lmt);
    muxMessages.unlock();

    return *this;
}



Logger&
Logger::operator<< ( const UNQL::LogStreamManipType& lsm )
{
    dispatchBufferedMessages();
    switch(lsm) {
        case UNQL::fls:
            this->flush();
            break;
        case UNQL::eom:
        default:
            //do nothing
        break;
    }

    return *this;
}


/*!
 * \brief Logger::priv_appendToStream appends a text to the stream buffer of the calling thread
 * \param i_text the text to append
 */
void
Logger::priv_appendToStream(const QString &i_text)
{
    QMutexLocker lock(&muxMessages);
    if (!isStreamPartUsed(*this, streamPriorityOfCurrentThread(m_bufferedStreamMessages)))
        return;
    m_bufferedStreamMessages[QThread::currentThread()].append(i_text);
}


/*!
 * \brief Logger::priv_isStreamPartUsed tells if a part streamed now by the calling thread is needed
 * \return true if the message being streamed by the calling thread reaches the writers or the console. The QVariant
 * operator asks first and converts outside the mutex, so a part that is dropped is never converted (the other
 * operators check and convert under the mutex, see UNQL_APPEND_IF_USED).
 */
bool
Logger::priv_isStreamPartUsed()
{
    QMutexLocker lock(&muxMessages);
    return isStreamPartUsed(*this, streamPriorityOfCurrentThread(m_bufferedStreamMessages));
}


Logger&
Logger::operator<< ( const QVariant& v )
{
    // asks first and converts outside the mutex: the conversion can run code of the application
    if (!priv_isStreamPartUsed())
        return *this;
    priv_appendToStream(v.toString());
    return *this;
}


Logger&
Logger::operator<< ( const QStringList& sl )
{
    QMutexLocker lock(&muxMessages);
    if (!isStreamPartUsed(*this, streamPriorityOfCurrentThread(m_bufferedStreamMessages)))
        return *this;
    for (const QString &str : sl) {
        m_bufferedStreamMessages[QThread::currentThread()].append(str);
    }
    return *this;
}

/* Previous implementation is still here commented since there was bit of a hack for android that need to be tested
Logger&
Logger::operator<< ( double d )
{
#ifdef Q_OS_ANDROID
    QString s = "%1.%2";

    quint64 integral = static_cast<quint64>(d);
    quint16 decimal = static_cast<quint16>((d - integral)*1000);
    s = s.arg(integral).arg(decimal);

    muxMessages.lock();
        m_bufferedStreamMessages[QThread::currentThread()].append(s);
    muxMessages.unlock();
#else
    muxMessages.lock();
        m_bufferedStreamMessages[QThread::currentThread()].append(QString::number(d));
    muxMessages.unlock();
#endif
    return *this;
}
*/

Logger&
Logger::operator<< ( unsigned long d )
{
    UNQL_APPEND_IF_USED(QString::number(d));
    return *this;
}

Logger&
Logger::operator<< ( signed long d )
{
    UNQL_APPEND_IF_USED(QString::number(d));
    return *this;
}

Logger&
Logger::operator<< ( unsigned int d )
{
    UNQL_APPEND_IF_USED(QString::number(d));
    return *this;
}

Logger&
Logger::operator<< ( signed int d )
{
    UNQL_APPEND_IF_USED(QString::number(d));
    return *this;
}

Logger&
Logger::operator<< (quint64 d )
{
    UNQL_APPEND_IF_USED(QString::number(d));
    return *this;
}

Logger&
Logger::operator<< ( qint64 d )
{
    UNQL_APPEND_IF_USED(QString::number(d));
    return *this;
}

/*!
 * \brief appends a double to the stream buffer of the calling thread
 * \param d the value, written with 15 significant digits (since 1.4.0; before it was 6)
 */
Logger&
Logger::operator<< ( double d )
{
    UNQL_APPEND_IF_USED(QString::number(d, 'g', 15));
    return *this;
}

Logger&
Logger::operator<< ( bool b )
{
    UNQL_APPEND_IF_USED(QString(b ? "true" : "false"));
    return *this;
}

Logger&
Logger::operator<< ( const char* s )
{
    UNQL_APPEND_IF_USED(QString(s));
    return *this;
}

Logger&
Logger::operator<< ( char c )
{
    UNQL_APPEND_IF_USED(QString(QChar(c)));
    return *this;
}

/*!
 * \brief appends a string to the stream buffer of the calling thread
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( const QString &s )
{
    priv_appendToStream(s);
    return *this;
}

/*!
 * \brief appends a string view to the stream buffer of the calling thread
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( QStringView s )
{
    UNQL_APPEND_IF_USED(s.toString());
    return *this;
}

/*!
 * \brief appends a Latin-1 string to the stream buffer of the calling thread
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( QLatin1String s )
{
    UNQL_APPEND_IF_USED(QString(s));
    return *this;
}

/*!
 * \brief appends a character to the stream buffer of the calling thread
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( QChar c )
{
    UNQL_APPEND_IF_USED(QString(c));
    return *this;
}

/*!
 * \brief appends a UTF-16 character to the stream buffer of the calling thread
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( char16_t c )
{
    UNQL_APPEND_IF_USED(QString(QChar(c)));
    return *this;
}

/*!
 * \brief appends a null terminated UTF-16 text to the stream buffer of the calling thread (a null pointer appends an empty string)
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( const char16_t *s )
{
    UNQL_APPEND_IF_USED(s ? QStringView(s).toString() : QString());
    return *this;
}

/*!
 * \brief appends UTF-8 text to the stream buffer of the calling thread
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( const QByteArray &ba )
{
    UNQL_APPEND_IF_USED(QString::fromUtf8(ba));
    return *this;
}

/*!
 * \brief appends the address of a pointer, as 0x and hexadecimal digits, to the stream buffer of the calling thread
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( const void *p )
{
    UNQL_APPEND_IF_USED("0x" + QString::number(reinterpret_cast<quintptr>(p), 16));
    return *this;
}

/*!
 * \brief appends the address 0x0 of a null pointer to the stream buffer of the calling thread
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( std::nullptr_t )
{
    UNQL_APPEND_IF_USED(QStringLiteral("0x0"));
    return *this;
}

/*!
 * \brief appends a float to the stream buffer of the calling thread, with 6 significant digits
 * \version 1.4.0
 */
Logger&
Logger::operator<< ( float f )
{
    UNQL_APPEND_IF_USED(QString::number(f, 'g', 6));
    return *this;
}

#undef UNQL_APPEND_IF_USED
