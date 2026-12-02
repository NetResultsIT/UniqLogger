#include "SysLogMessageFactory.h"

#include <QTimeZone>
#include <QVector> // QString::toUcs4() returns a QVector in Qt 5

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


// RFC 5424 6: a header field is printable US-ASCII (33..126) without spaces, has a maximum length and is "-" when
// empty. Each code point (not each UTF-16 unit) outside the range becomes '_'.
static QString
headerField(const QString &value, int maxLength)
{
    QString out;
    const auto cps = value.toUcs4(); // QVector<uint> in Qt 5, QList<uint> in Qt 6
    for (const uint cp : cps) {
        if (out.size() >= maxLength)
            break;
        out.append((cp >= 33 && cp <= 126) ? QChar(ushort(cp)) : QChar('_'));
    }
    return out.isEmpty() ? QString("-") : out;
}


QString
SysLogMessageFactory::calculatePriority()
{
    QString p = "<";
    const int pval = int(m_facility) * 8 + int(m_severity);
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

    // RFC 5424 6.2.3: the TIMESTAMP has the UTC offset ("Z" or "+hh:mm"); "-" when there is no valid time
    QString ts = "-";
    if (m_timestamp.isValid()) {
#if QT_VERSION < QT_VERSION_CHECK(5, 8, 0)
        ts = m_timestamp.toString("yyyy-MM-ddTHH:mm:ss.zzz");
#else
        QDateTime t = m_timestamp;
        if (t.timeSpec() == Qt::LocalTime) {
            // a local time prints without offset: make the offset of that moment part of the value
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
            t = t.toTimeZone(QTimeZone::fromSecondsAheadOfUtc(t.offsetFromUtc()));
#else
            t = t.toOffsetFromUtc(t.offsetFromUtc());
#endif
        }
        ts = t.toString(m_timestampHasFraction ? Qt::ISODateWithMs : Qt::ISODate);
#endif
    }

    h += calculatePriority() + VERSION + SP + ts + SP + headerField(m_hostname, 255) + SP
            + headerField(m_appname, 48) + SP + headerField(m_pid, 128) + SP + headerField(m_mid, 32);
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
    const QString &msgBody = m_msgBody; // const: no detach (std::as_const needs C++17, not set for Qt 5)
    for (const QChar c : msgBody) {
        if (c.unicode() > 0x7F) {
            body.prepend(QChar(0xFEFF));
            break;
        }
    }
    s = generateHeader() + " " + structured_data + " " + body;

    return s;
}
