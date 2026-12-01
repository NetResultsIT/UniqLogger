#ifndef TESTSYSLOGMESSAGE_H
#define TESTSYSLOGMESSAGE_H

#include <QObject>

class TestSysLogMessage : public QObject
{
    Q_OBJECT
public:
    TestSysLogMessage();
private slots:
    void test_case1();
    void test_case2();
    void test_utf8BodyStartsWithBom();
    void test_asciiBodyHasNoBom();
};

#endif // TESTSYSLOGMESSAGE_H
