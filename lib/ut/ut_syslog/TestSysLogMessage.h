#ifndef TESTSYSLOGMESSAGE_H
#define TESTSYSLOGMESSAGE_H

#include <QObject>

class TestSysLogMessage : public QObject
{
    Q_OBJECT
public:
    TestSysLogMessage();
private slots:
    void initTestCase();
    void test_case1();
    void test_case2();
    void test_utf8BodyStartsWithBom();
    void test_asciiBodyHasNoBom();
    void test_localTimestampHasOffset();
    void test_timestampWithoutFraction();
    void test_invalidTimestampIsNil();
    void test_headerFieldsAreSanitized();
    void test_priorityRange();
};

#endif // TESTSYSLOGMESSAGE_H
