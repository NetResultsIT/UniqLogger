#include "SysLogMessageFactory.h"

SysLogMessageFactory::SysLogMessageFactory(QObject *parent)
    : QObject(parent)
    , m_facility(0)
    , m_severity(0)
    , m_hostname("-")
    , m_appname("-")
    , m_pid("-")
    , m_mid("-")
{

}


QString
SysLogMessageFactory::calculatePriority()
{
    QString p = "<";
    quint8 pval = (m_facility * 8) + m_severity;
    p.append(QString::number(pval));
    p.append(">");
    return p;
}


QString
SysLogMessageFactory::generateHeader()
{
    QString h;
    const QString VERSION = "1";
    const QString SP = " ";

    QString ts;
#if QT_VERSION < QT_VERSION_CHECK(5, 8, 0)
    ts = m_timestamp.toString("yyyy-MM-ddTHH:mm:ss.zzz");
#else
    ts = m_timestamp.toString(Qt::ISODateWithMs);
#endif

    h += calculatePriority() + VERSION + SP + ts + SP + m_hostname + SP + m_appname + SP + m_pid + SP + m_mid;
    return h;
}


QString
SysLogMessageFactory::generateMessage()
{
    QString s;
    QString structured_data = "-";
    //s = "<165>1 2003-08-24T05:14:15.000003-07:00 192.0.2.1 myproc 8710 - - %% It's time to make the do-nuts.";
    // RFC 5424 6.4: a MSG encoded in UTF-8 must start with the BOM. The writer encodes the message as UTF-8, so
    // a body with non-ASCII characters gets U+FEFF (EF BB BF); an ASCII body is sent as before, without it.
    QString body = m_msgBody;
    for (const QChar c : std::as_const(m_msgBody)) {
        if (c.unicode() > 0x7F) {
            body.prepend(QChar(0xFEFF));
            break;
        }
    }
    s = generateHeader() + " " + structured_data + " " + body;

    return s;
}
