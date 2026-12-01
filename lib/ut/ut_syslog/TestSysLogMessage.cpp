#include "TestSysLogMessage.h"

#include <QtTest>
#include <QCoreApplication>

// add necessary includes here
#include "SysLogMessageFactory.h"

TestSysLogMessage::TestSysLogMessage()
{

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


QTEST_MAIN(TestSysLogMessage)
