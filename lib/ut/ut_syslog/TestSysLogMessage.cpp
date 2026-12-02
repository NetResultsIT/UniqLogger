#include "TestSysLogMessage.h"

#include <QtTest>
#include <QCoreApplication>
#include <QRegularExpression>

// add necessary includes here
#include "SysLogMessageFactory.h"

TestSysLogMessage::TestSysLogMessage()
{

}

void TestSysLogMessage::initTestCase()
{
#ifdef Q_OS_WINDOWS
    // SysLogMessageFactory is not exported by the Windows DLL, the test bodies are not compiled there
    QSKIP("SysLogMessageFactory is not exported on Windows: not tested there");
#endif
}

void TestSysLogMessage::test_case1()
{
#ifndef Q_OS_WINDOWS
    SysLogMessageFactory slmf;
    QString s = "<165>1 2003-08-24T05:14:15.000003-07:00 192.0.2.1 myproc 8710 - - %% It's time to make the do-nuts.";
    QString s2 = "<165>1 2003-08-24T05:14:15.000-07:00 192.0.2.1 myproc 8710 - - %% It's time to make the do-nuts.";

    slmf.m_hostname = "192.0.2.1";
    slmf.m_appname = "myproc";
    slmf.m_pid = "8710";
    slmf.m_facility = 20;
    slmf.m_severity = 5;
    slmf.m_timestamp = QDateTime::fromString("2003-08-24T05:14:15.000003-07:00", Qt::ISODateWithMs);
    //qDebug() << slmf.m_timestamp.isValid();
    slmf.m_msgBody = "%% It's time to make the do-nuts.";

    QString sysm = slmf.generateMessage();
    QVERIFY(s != sysm);
    QVERIFY(s2 == sysm);
#endif
}

void TestSysLogMessage::test_case2()
{
#ifndef Q_OS_WINDOWS
    SysLogMessageFactory slmf;
    QString s = "<34>1 2003-10-11T22:14:15.003Z mymachine.example.com su - ID47 - 'su root' failed for lonvick on /dev/pts/8";

    slmf.m_hostname = "mymachine.example.com";
    slmf.m_appname = "su";
    slmf.m_mid = "ID47";
    slmf.m_facility = 4;
    slmf.m_severity = 2;
    slmf.m_timestamp = QDateTime::fromString("2003-10-11T22:14:15.003Z", Qt::ISODateWithMs);
    //qDebug() << slmf.m_timestamp.isValid();
    slmf.m_msgBody = "'su root' failed for lonvick on /dev/pts/8";

    QString sysm = slmf.generateMessage();
    QVERIFY(s == sysm);
#endif
}

void TestSysLogMessage::test_utf8BodyStartsWithBom()
{
#ifndef Q_OS_WINDOWS
    // RFC 5424 6.4: a MSG encoded in UTF-8 MUST start with the BOM.
    SysLogMessageFactory slmf;
    slmf.m_facility = 16;
    slmf.m_severity = 6;
    slmf.m_timestamp = QDateTime::fromString("2003-10-11T22:14:15.003Z", Qt::ISODateWithMs);
    slmf.m_msgBody = QString::fromUtf8("caff" "\xC3\xA8");

    const QByteArray sysm = slmf.generateMessage().toUtf8();
    QVERIFY2(sysm.endsWith(QByteArray(" - " "\xEF\xBB\xBF" "caff" "\xC3\xA8")), sysm.toHex(' ').constData());
#endif
}

void TestSysLogMessage::test_asciiBodyHasNoBom()
{
#ifndef Q_OS_WINDOWS
    // An ASCII MSG is sent as before (MSG-ANY), without the BOM.
    SysLogMessageFactory slmf;
    slmf.m_facility = 16;
    slmf.m_severity = 6;
    slmf.m_timestamp = QDateTime::fromString("2003-10-11T22:14:15.003Z", Qt::ISODateWithMs);
    slmf.m_msgBody = "plain ascii";

    const QByteArray sysm = slmf.generateMessage().toUtf8();
    QVERIFY2(sysm.endsWith(" - plain ascii"), sysm.constData());
    QVERIFY(!sysm.contains("\xEF\xBB\xBF"));
#endif
}


void TestSysLogMessage::test_localTimestampHasOffset()
{
#ifndef Q_OS_WINDOWS
    SysLogMessageFactory slmf;
    slmf.m_facility = 16;
    slmf.m_severity = 6;
    slmf.m_timestamp = QDateTime(QDate(2026, 1, 15), QTime(10, 20, 30, 123));
    slmf.m_msgBody = "x";

    const QString token = slmf.generateMessage().split(' ').at(1);
    QRegularExpression re("^\\d{4}-\\d\\d-\\d\\dT\\d\\d:\\d\\d:\\d\\d\\.\\d{3}(Z|[+-]\\d\\d:\\d\\d)$");
    QVERIFY2(re.match(token).hasMatch(), qPrintable(token));
    QCOMPARE(token.left(23), QString("2026-01-15T10:20:30.123"));

    const int off = slmf.m_timestamp.offsetFromUtc();
    const QString offStr = token.mid(23);
    if (off == 0) {
        QVERIFY2(offStr == "Z" || offStr == "+00:00", qPrintable(offStr));
    } else {
        const int a = qAbs(off);
        const QString expected = QString("%1%2:%3").arg(off < 0 ? '-' : '+')
                .arg(a / 3600, 2, 10, QChar('0')).arg((a % 3600) / 60, 2, 10, QChar('0'));
        QCOMPARE(offStr, expected);
    }
#endif
}

void TestSysLogMessage::test_timestampWithoutFraction()
{
#ifndef Q_OS_WINDOWS
    SysLogMessageFactory slmf;
    slmf.m_facility = 16;
    slmf.m_severity = 6;
    slmf.m_timestamp = QDateTime(QDate(2026, 1, 15), QTime(10, 20, 30, 123));
    slmf.m_timestampHasFraction = false;
    slmf.m_msgBody = "x";

    const QString token = slmf.generateMessage().split(' ').at(1);
    QVERIFY2(!token.contains('.'), qPrintable(token));
    QVERIFY2(token.startsWith("2026-01-15T10:20:30"), qPrintable(token));
#endif
}

void TestSysLogMessage::test_invalidTimestampIsNil()
{
#ifndef Q_OS_WINDOWS
    SysLogMessageFactory slmf;
    slmf.m_facility = 16;
    slmf.m_severity = 6;
    slmf.m_timestamp = QDateTime();
    slmf.m_msgBody = "x";

    const QString m = slmf.generateMessage();
    QVERIFY2(m.startsWith("<134>1 - "), qPrintable(m));
#endif
}

void TestSysLogMessage::test_headerFieldsAreSanitized()
{
#ifndef Q_OS_WINDOWS
    SysLogMessageFactory slmf;
    slmf.m_facility = 16;
    slmf.m_severity = 6;
    slmf.m_timestamp = QDateTime::fromString("2003-10-11T22:14:15.003Z", Qt::ISODateWithMs);
    slmf.m_hostname = "";
    slmf.m_appname = QString::fromUtf8("My App");
    slmf.m_pid = "12 3";
    slmf.m_mid = QString(40, 'x');
    slmf.m_msgBody = "x";

    QStringList t = slmf.generateMessage().split(' ');
    QCOMPARE(t.at(2), QString("-"));
    QCOMPARE(t.at(3), QString("My_App"));
    QCOMPARE(t.at(4), QString("12_3"));
    QCOMPARE(t.at(5), QString(32, 'x'));

    // a letter with accent and an emoji (outside the BMP): one '_' for each code point
    slmf.m_appname = QString::fromUtf8("Caff" "\xC3\xA8" "\xF0\x9F\x99\x82");
    t = slmf.generateMessage().split(' ');
    QCOMPARE(t.at(3), QString("Caff__"));
#endif
}

void TestSysLogMessage::test_priorityRange()
{
#ifndef Q_OS_WINDOWS
    SysLogMessageFactory slmf;
    slmf.m_facility = 23;
    slmf.m_severity = 7;
    slmf.m_timestamp = QDateTime::fromString("2003-10-11T22:14:15.003Z", Qt::ISODateWithMs);
    slmf.m_msgBody = "x";

    const QString m = slmf.generateMessage();
    QVERIFY2(m.startsWith("<191>1 "), qPrintable(m));
#endif
}


QTEST_MAIN(TestSysLogMessage)
