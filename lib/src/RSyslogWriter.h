#ifndef UNQL_RSYSLOGWRITER_H
#define UNQL_RSYSLOGWRITER_H

#include <RemoteWriter.h>
#include <SysLogMessageFactory.h>
#include <unqlog_common.h>

class RSyslogWriter: public RemoteWriter
{
    QString m_mid;
    quint8 m_facility;
    SysLogMessageFactory m_SyslogMessageFactory;

    QString getMessage() override;
    QByteArray frameMessage(const QString &msg) const override;

public:
    RSyslogWriter(const QString &i_id, quint8 i_facility, const QString &aServerAddress, quint16 aServerPort, const WriterConfig &wconf);
    ~RSyslogWriter() override;
    QString getMessageId() const { return m_mid; }
    int getFacility() const { return m_facility; }

    static quint8 convertUnqlLogLevelToSyslog(UNQL::LogMessagePriorityType logLevel);
};

#endif // RSYSLOGWRITER_H
