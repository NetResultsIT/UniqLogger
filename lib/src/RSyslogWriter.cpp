#include "RSyslogWriter.h"

#include <QCoreApplication>
#include <QHostInfo>
#include <QRegularExpression>

RSyslogWriter::RSyslogWriter(const QString &i_id, quint8 i_facility, const QString &aServerAddress, quint16 aServerPort, const WriterConfig &wconf)
    : RemoteWriter(aServerAddress, aServerPort, wconf)
    , m_mid(i_id)
    , m_facility(i_facility)
{
    m_Config.compressMessages = false; //force to not compress messages
    m_SyslogMessageFactory.m_hostname = QHostInfo::localHostName();
    m_SyslogMessageFactory.m_appname = QCoreApplication::applicationName();
    m_SyslogMessageFactory.m_pid = QString::number(QCoreApplication::applicationPid());
    m_SyslogMessageFactory.m_mid = m_mid;
    m_SyslogMessageFactory.m_facility = m_facility;
}


/*!
  \brief writes the queued messages here, while getMessage() and frameMessage() still format and frame them as syslog
         messages
  */
RSyslogWriter::~RSyslogWriter()
{
    finalFlush();
}


/*!
 * \brief RemoteWriter::getMessage composes and returns the next message string to be printed by this writer
 * This is an internal method that is supposed to be called within the mutex.lock()
 * \return the composed message string
 */
QByteArray
RSyslogWriter::frameMessage(const QString &msg) const
{
    const QByteArray bytes = msg.toUtf8();
    // UDP: one message per datagram, no trailer (RFC 5426 3.1). TCP and TLS: octet counting, "<length> SP <message>"
    // (RFC 5425 4.3, RFC 6587 3.4.1), the length being the number of bytes of the message.
    if (m_Config.netProtocol == UNQL::UDP)
        return bytes;
    return QByteArray::number(bytes.size()) + ' ' + bytes;
}


QString
RSyslogWriter::getMessage()
{

    //now get data from logmessage
    LogMessage lm = m_logMessageList.takeFirst();

    m_SyslogMessageFactory.m_severity = convertUnqlLogLevelToSyslog(lm.level());
    // The message carries its time as text in the format of the logger: when it is the default one (ISO 8601) the
    // message keeps the time of the event, otherwise the time of sending is used (late by up to writerFlushSecs);
    // RFC 5424 6.2.3 allows the NILVALUE only when the time cannot be obtained.
    const QDateTime parsed = QDateTime::fromString(lm.initTstamp(), Qt::ISODateWithMs);
    if (parsed.isValid()) {
        m_SyslogMessageFactory.m_timestamp = parsed;
        static const QRegularExpression fractionRe("\\d\\d:\\d\\d:\\d\\d[.,]\\d");
        m_SyslogMessageFactory.m_timestampHasFraction = fractionRe.match(lm.initTstamp()).hasMatch();
    } else {
        m_SyslogMessageFactory.m_timestamp = QDateTime::currentDateTime();
        m_SyslogMessageFactory.m_timestampHasFraction = true;
    }
    m_SyslogMessageFactory.m_msgBody = lm.message();

    QString msg = m_SyslogMessageFactory.generateMessage();

    return msg;
}


quint8
RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LogMessagePriorityType logLevel)
{
    //Note all the return code are specified in Syslog RFC 5424 6.2.1 Table 2
    if (logLevel >= UNQL::LOG_DBG)
        return 7;
    if (logLevel == UNQL::LOG_INFO)
        return 6;
    if (logLevel == UNQL::LOG_NOTICE)
        return 5;
    if (logLevel == UNQL::LOG_WARNING)
        return 4;
    if (logLevel == UNQL::LOG_ERROR)
        return 3;
    if (logLevel == UNQL::LOG_CRITICAL)
        return 2;
    if (logLevel == UNQL::LOG_ALARM)
        return 1;
    if (logLevel == UNQL::LOG_FATAL)
        return 0;

    //by default return INFO
    return 6;
}
