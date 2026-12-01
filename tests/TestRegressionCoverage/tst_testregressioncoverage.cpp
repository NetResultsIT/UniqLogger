#if defined(__aarch64__) && __has_include(<arm_acle.h>)
#include <arm_acle.h>
#endif
#include <QtTest>

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QSemaphore>
#include <QString>
#include <QThread>

#include <iostream>
#include <sstream>

#include <FileWriter.h>
#include <Logger.h>
#include <LogWriter.h>
#include <UniqLogger.h>
#include <WriterConfig.h>

#ifdef ENABLE_UNQL_NETLOG
#include <QElapsedTimer>
#include <QMutexLocker>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <RemoteWriter.h>
#include <RSyslogWriter.h>
#include <SysLogMessageFactory.h>
#endif

#ifdef ENABLE_UNQL_DBLOG
#include <QSqlDatabase>
#include <QSqlQuery>
#include <DbWriter.h>
#endif

#ifdef ENABLE_UNQL_NETLOG
// A TCP server on 127.0.0.1 used as the far end of the network writers.
//  Keep:           accepts, keeps the sockets, never answers (a TLS client stalls in its handshake)
//  CloseAtOnce:    closes every accepted socket right away
//  CloseAfterText: closes the first accepted socket as soon as the received bytes contain closeText
class FakeServer : public QObject
{
public:
    enum Mode { Keep, CloseAtOnce, CloseAfterText };

    QTcpServer server;
    int accepted = 0;
    int peerClosed = 0;
    QByteArray data;
    QByteArray closeText;

    explicit FakeServer(Mode mode = Keep) : m_mode(mode) {}

    bool listenOn(quint16 port = 0)
    {
        connect(&server, &QTcpServer::newConnection, this, [this]() {
            while (server.hasPendingConnections()) {
                QTcpSocket *s = server.nextPendingConnection();
                s->setParent(this);
                ++accepted;
                connect(s, &QTcpSocket::disconnected, this, [this]() { ++peerClosed; });
                connect(s, &QTcpSocket::readyRead, this, [this, s]() {
                    data += s->readAll();
                    if (m_mode == CloseAfterText && !m_closedFirst && data.contains(closeText)) {
                        m_closedFirst = true;
                        s->close();
                    }
                });
                if (m_mode == CloseAtOnce)
                    s->close();
            }
        });
        return server.listen(QHostAddress::LocalHost, port);
    }

    quint16 port() const { return server.serverPort(); }

private:
    Mode m_mode;
    bool m_closedFirst = false;
};

// Gives the tests access to the queue of the writer (the "Connection fail" messages)
class ProbeWriter : public RemoteWriter
{
public:
    using RemoteWriter::RemoteWriter;

    QStringList queuedTexts()
    {
        QMutexLocker ml(&mutex);
        QStringList l;
        for (const LogMessage &m : m_logMessageList)
            l << m.message();
        return l;
    }
};
#endif

class TestRegressionCoverage : public QObject
{
    Q_OBJECT

private:
    QString uniqueName(const QString &prefix) const;
    QString readFile(const QString &path) const;
    void removeIfExists(const QString &path) const;

private slots:
    void initTestCase();
    void test_defaultOverloadPreservesPercentSigns();
    void test_defaultInstanceNameIsUnql();
    void test_instanceTagCanBeEnabledAndDisabled();
    void test_defaultTagOnlyAffectsNewLoggers();
    void test_twoInstancesKeepDistinctTagsOnSameOutput();
    void test_threadPoolThreadNamesUseInstanceTag();
    void test_writerConfigEqualityIncludesCompressionAlgo();
    void test_fileWriterWithoutExtensionDoesNotAppendDot();
    void test_priorityOverloadFormatsConsoleOutput();
    void test_refCountUnderflowOnUnattachedWriter();
    void test_removeUnattachedWriterDoesNotDestroyActiveWriter();
    void test_recreateFileLoggerBeforeDeleteLaterCompletes();
    void test_fileRotationStatePreservedAcrossTemporaryLoggers();
#ifdef ENABLE_UNQL_NETLOG
    void test_tlsWritersUseSslSockets();
    void test_syslogMessageFactoryFormatting();
    void test_rsyslogSeverityMapping();
    void test_rsyslogWriterTransmitsOverUdp();
    void test_rsyslogWriterDormantLifecycleAndPurge();
    void test_tcpDeleteLoggerWithPurgeDeliversQueuedMessage();
    void test_tcpDeleteLoggerDormantDeliversQueuedMessage();
    void test_flushDoesNotWaitForTlsHandshake();
    void test_flushAllWritersDoesNotWaitForTlsHandshake();
    void test_deleteLoggerDoesNotWaitForTlsHandshake();
    void test_fileWriterFlushesWhileTlsHandshakeStalls();
    void test_tlsConnectTimesOutAndRetries();
    void test_tcpWriterConnectsWhenServerStartsLater();
#ifndef Q_OS_WIN
    void test_failedTlsAttemptsAreCountedOnce();
#endif
    void test_tcpWriterReconnectsAfterServerClosed();
    void test_rsyslogTcpDeleteLoggerKeepsSyslogFormat();
#endif
#ifdef ENABLE_UNQL_DBLOG
    void test_dbWriterCreatesTableAndLogsEvents();
    void test_dbWriterDormantLifecycleAndPurge();
#endif
};

void TestRegressionCoverage::initTestCase()
{
    qputenv("QT_SSL_USE_TEMPORARY_KEYCHAIN", "1");
}

QString TestRegressionCoverage::uniqueName(const QString &prefix) const
{
    return QString("%1_%2").arg(prefix).arg(QDateTime::currentMSecsSinceEpoch());
}

QString TestRegressionCoverage::readFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Failed opening" << path << ":" << f.errorString();
        return QString();
    }
    return QString::fromUtf8(f.readAll());
}

void TestRegressionCoverage::removeIfExists(const QString &path) const
{
    if (QFile::exists(path)) {
        QVERIFY2(QFile::remove(path), qPrintable(QString("Failed removing %1").arg(path)));
    }
}

void TestRegressionCoverage::test_defaultOverloadPreservesPercentSigns()
{
    const QString fileName = uniqueName("regression_percent") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_percent"), 1);
    Logger *logger = ul->createFileLogger("PercentLogger", fileName, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log("%s", "80%% complete");
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    QVERIFY2(contents.contains("80%% complete"), qPrintable(contents));
    QVERIFY(!contents.contains("80% complete"));

    delete logger;
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_priorityOverloadFormatsConsoleOutput()
{
    // Logger::log(int priority, const char*, ...) must apply printf-style
    // formatting before echoing the message to stdout, exactly like the
    // Logger::log(const char*, ...) overload already does. Regression test
    // for a bug where the raw, unformatted format string (still containing
    // e.g. "%d") was sent to the console while the file writer correctly
    // received the formatted text.
    const QString fileName = uniqueName("regression_console_format") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_consolefmt"), 1);
    Logger *logger = ul->createFileLogger("ConsoleFmtLogger", fileName, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->setVerbosityAcceptedLevel(UNQL::LOG_DBG);
    logger->printToStdOut(true);

    std::ostringstream captured;
    std::streambuf *oldBuf = std::cout.rdbuf(captured.rdbuf());
    logger->log(UNQL::LOG_INFO, "SIP call on line %d is now in terminated state", 42);
    std::cout.rdbuf(oldBuf);

    const QString consoleOutput = QString::fromStdString(captured.str());
    QVERIFY2(consoleOutput.contains("SIP call on line 42 is now in terminated state"), qPrintable(consoleOutput));
    QVERIFY2(!consoleOutput.contains("%d"), qPrintable(consoleOutput));

    ul->flushAllWriters();
    const QString fileContents = readFile(fileName);
    QVERIFY2(fileContents.contains("SIP call on line 42 is now in terminated state"), qPrintable(fileContents));

    delete logger;
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_writerConfigEqualityIncludesCompressionAlgo()
{
    WriterConfig wc1;
    WriterConfig wc2;

    wc2.compressionAlgo = 1;

    QVERIFY(wc1 != wc2);

    wc1.compressionAlgo = wc2.compressionAlgo;
    QVERIFY(wc1 == wc2);
}

void TestRegressionCoverage::test_defaultInstanceNameIsUnql()
{
    UniqLogger *ul = UniqLogger::instance();
    QCOMPARE(ul->instanceName(), QString(DEF_UNQL_INSTANCE_NAME));
}

void TestRegressionCoverage::test_instanceTagCanBeEnabledAndDisabled()
{
    const QString fileName = uniqueName("regression_tag_toggle") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    UniqLogger *ul = UniqLogger::instance();
    ul->setDefaultPrintTag(false);

    int ok = UNQL::UnqlErrorNoError;
    Logger *logger = ul->createFileLogger("TaggedLogger", fileName, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "without tag");
    logger->printTag(true);
    logger->log(UNQL::LOG_INFO, "with tag");
    logger->printTag(false);
    logger->log(UNQL::LOG_INFO, "without tag again");
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    QVERIFY2(contents.contains("[UNQL] ["), qPrintable(contents));
    QVERIFY2(contents.contains("with tag"), qPrintable(contents));
    QVERIFY2(contents.contains("without tag"), qPrintable(contents));
    QVERIFY2(contents.contains("without tag again"), qPrintable(contents));
    QVERIFY2(contents.indexOf("[UNQL] [") < contents.indexOf("with tag"), qPrintable(contents));

    const QStringList lines = contents.split('\n', Qt::SkipEmptyParts);
    QVERIFY(lines.count() >= 3);
    QVERIFY2(!lines.at(lines.count() - 3).startsWith("[UNQL] "), qPrintable(lines.at(lines.count() - 3)));
    QVERIFY2(lines.at(lines.count() - 2).startsWith("[UNQL] "), qPrintable(lines.at(lines.count() - 2)));
    QVERIFY2(!lines.at(lines.count() - 1).startsWith("[UNQL] "), qPrintable(lines.at(lines.count() - 1)));

    delete logger;
    ul->setDefaultPrintTag(false);
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_defaultTagOnlyAffectsNewLoggers()
{
    const QString fileName1 = uniqueName("regression_default_tag_old") + ".log";
    const QString fileName2 = uniqueName("regression_default_tag_new") + ".log";
    removeIfExists(fileName1);
    removeIfExists(fileName2);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_default_tag"), 1);
    ul->setDefaultPrintTag(false);

    int ok1 = UNQL::UnqlErrorNoError;
    Logger *logger1 = ul->createFileLogger("LoggerOne", fileName1, wc, ok1);
    QCOMPARE(ok1, UNQL::UnqlErrorNoError);
    QVERIFY(!logger1->tagPrintingEnabled());

    ul->setDefaultPrintTag(true);

    int ok2 = UNQL::UnqlErrorNoError;
    Logger *logger2 = ul->createFileLogger("LoggerTwo", fileName2, wc, ok2);
    QCOMPARE(ok2, UNQL::UnqlErrorNoError);
    QVERIFY(logger2->tagPrintingEnabled());
    QVERIFY(!logger1->tagPrintingEnabled());

    logger1->log(UNQL::LOG_INFO, "old logger");
    logger2->log(UNQL::LOG_INFO, "new logger");
    ul->flushAllWriters();

    const QString contents1 = readFile(fileName1);
    const QString contents2 = readFile(fileName2);
    QVERIFY2(!contents1.contains("[UL_default_tag"), qPrintable(contents1));
    QVERIFY2(contents2.contains("[UL_default_tag"), qPrintable(contents2));

    delete logger1;
    delete logger2;
    ul->setDefaultPrintTag(false);
    removeIfExists(fileName1);
    removeIfExists(fileName2);
}

void TestRegressionCoverage::test_twoInstancesKeepDistinctTagsOnSameOutput()
{
    const QString fileName = uniqueName("regression_two_instance_tags") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    const QString instanceName1 = uniqueName("UL_alpha");
    const QString instanceName2 = uniqueName("UL_beta");

    UniqLogger *ul1 = UniqLogger::instance(instanceName1, 1);
    UniqLogger *ul2 = UniqLogger::instance(instanceName2, 1);
    ul1->setDefaultPrintTag(true);
    ul2->setDefaultPrintTag(true);

    int ok1 = UNQL::UnqlErrorNoError;
    int ok2 = UNQL::UnqlErrorNoError;
    Logger *logger1 = ul1->createFileLogger("LoggerAlpha", fileName, wc, ok1);
    Logger *logger2 = ul2->createFileLogger("LoggerBeta", fileName, wc, ok2);

    QCOMPARE(ok1, UNQL::UnqlErrorNoError);
    QCOMPARE(ok2, UNQL::UnqlErrorNoError);
    QVERIFY(logger1->tagPrintingEnabled());
    QVERIFY(logger2->tagPrintingEnabled());

    logger1->log(UNQL::LOG_INFO, "message from alpha");
    logger2->log(UNQL::LOG_INFO, "message from beta");
    ul1->flushAllWriters();
    ul2->flushAllWriters();

    const QString contents = readFile(fileName);
    const QString expectedAlpha = "[" + instanceName1 + "] [";
    const QString expectedBeta = "[" + instanceName2 + "] [";

    QVERIFY2(contents.contains(expectedAlpha), qPrintable(contents));
    QVERIFY2(contents.contains(expectedBeta), qPrintable(contents));
    QVERIFY2(contents.contains("message from alpha"), qPrintable(contents));
    QVERIFY2(contents.contains("message from beta"), qPrintable(contents));

    const QStringList lines = contents.split('\n', Qt::SkipEmptyParts);
    bool foundAlpha = false;
    bool foundBeta = false;
    for (const QString &line : lines) {
        if (line.contains("message from alpha")) {
            QVERIFY2(line.startsWith("[" + instanceName1 + "] "), qPrintable(line));
            foundAlpha = true;
        }
        if (line.contains("message from beta")) {
            QVERIFY2(line.startsWith("[" + instanceName2 + "] "), qPrintable(line));
            foundBeta = true;
        }
    }

    QVERIFY2(foundAlpha, qPrintable(contents));
    QVERIFY2(foundBeta, qPrintable(contents));

    delete logger1;
    delete logger2;
    ul1->setDefaultPrintTag(false);
    ul2->setDefaultPrintTag(false);
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_threadPoolThreadNamesUseInstanceTag()
{
    const QString instanceName = uniqueName("UL_threads");
    UniqLogger *ul = UniqLogger::instance(instanceName, 2);

    const auto threads = ul->findChildren<QThread*>();
    QCOMPARE(threads.count(), 2);

    QSet<QString> names;
    for (QThread *thread : threads) {
        names.insert(thread->objectName());
    }

    const QSet<QString> expectedNames = {
        instanceName + "_LOGW T_0",
        instanceName + "_LOGW T_1"
    };

    QCOMPARE(names, expectedNames);
}

void TestRegressionCoverage::test_fileWriterWithoutExtensionDoesNotAppendDot()
{
    const QString fileName = uniqueName("regression_no_extension");
    const QString dottedFileName = fileName + ".";

    removeIfExists(fileName);
    removeIfExists(dottedFileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_noext"), 1);
    Logger *logger = ul->createFileLogger("NoExtensionLogger", fileName, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "message");
    ul->flushAllWriters();

    QVERIFY2(QFileInfo::exists(fileName), qPrintable(QString("Expected file missing: %1").arg(fileName)));
    QVERIFY2(!QFileInfo::exists(dottedFileName), qPrintable(QString("Unexpected dotted file exists: %1").arg(dottedFileName)));

    delete logger;
    removeIfExists(fileName);
    removeIfExists(dottedFileName);
}

void TestRegressionCoverage::test_refCountUnderflowOnUnattachedWriter()
{
    const QString fileName = uniqueName("regression_refcount_underflow") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_underflow"), 1);

    // 1. getFileWriter registers fw in m_DevicesMap with refcount = 0
    LogWriter &fw = ul->getFileWriter(fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> fwGuard(&fw);

    Logger *unattached = ul->createDummyLogger("Unattached", wc);
    Logger *logger1 = ul->createDummyLogger("Logger1", wc);
    Logger *logger2 = ul->createDummyLogger("Logger2", wc);

    // 2. Removing fw from a logger it was never attached to returns -1,
    //    and must NOT decrement refcount from 0 to -1.
    QCOMPARE(ul->removeWriterFromLogger(unattached, fw), -1);

    // 3. Attach fw to two active loggers (logger1 and logger2).
    //    True refcount must be 2 (not 1 due to earlier underflow to -1).
    QCOMPARE(ul->addWriterToLogger(logger1, fw), 0);
    QCOMPARE(ul->addWriterToLogger(logger2, fw), 0);

    // 4. Delete only logger2; logger1 is STILL attached to fw (refcount == 2).
    delete logger2;
    ul->purgeUnusedWriters(); // Must NOT purge fw because logger1 is still attached (refcount == 2)
    QTest::qWait(100);

    const bool writerSurvivedWhileLogger1Active = !fwGuard.isNull();
    bool logger1StillWritesToFile = false;
    bool writerPurgedWhenDormant = false;
    if (writerSurvivedWhileLogger1Active) {
        logger1->log(UNQL::LOG_INFO, "logger1 still active after logger2 deleted");
        logger1->flush();
        logger1StillWritesToFile = readFile(fileName).contains("logger1 still active after logger2 deleted");
        delete logger1; // fw transitions to dormant (refcount == 1)
        ul->purgeUnusedWriters();
        QTest::qWait(100);
        writerPurgedWhenDormant = fwGuard.isNull();
    }
    delete unattached;
    QTest::qWait(100);
    removeIfExists(fileName);

    QVERIFY2(writerSurvivedWhileLogger1Active,
             "FileWriter was prematurely destroyed while logger1 was still attached because refcount underflowed");
    QVERIFY2(logger1StillWritesToFile,
             "FileWriter stopped logging for active logger1 after logger2 was deleted");
    QVERIFY2(writerPurgedWhenDormant,
             "Dormant FileWriter (refcount == 1) was not destroyed by purgeUnusedWriters()");
}

void TestRegressionCoverage::test_removeUnattachedWriterDoesNotDestroyActiveWriter()
{
    const QString fileName = uniqueName("regression_remove_unattached") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rem_unattached"), 1);

    Logger *logger1 = ul->createFileLogger("ActiveOwner", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    LogWriter &fw = ul->getFileWriter(fileName, wc, ok);
    QPointer<LogWriter> fwGuard(&fw);

    Logger *logger2 = ul->createDummyLogger("UnrelatedLogger", wc);

    // fw is NOT attached to logger2: removeWriterFromLogger must fail with -1
    // and must NOT unregister/deactivate fw (which is still owned by logger1 with refcount == 2).
    const int res = ul->removeWriterFromLogger(logger2, fw);
    QCOMPARE(res, -1);

    ul->purgeUnusedWriters(); // If refcount had been decremented to 1, purgeUnusedWriters() would destroy fw!
    QTest::qWait(100);

    const bool writerStillAlive = !fwGuard.isNull();
    bool logger1StillWritesToFile = false;
    if (writerStillAlive) {
        logger1->log(UNQL::LOG_INFO, "still logging safely on logger1");
        logger1->flush();
        logger1StillWritesToFile = readFile(fileName).contains("still logging safely on logger1");
        delete logger1;
    }
    delete logger2;
    QTest::qWait(100);
    removeIfExists(fileName);

    QVERIFY2(writerStillAlive,
             "Failed removeWriterFromLogger(logger2, fw) destroyed FileWriter still in use by logger1");
    QVERIFY2(logger1StillWritesToFile,
             "Failed removeWriterFromLogger(logger2, fw) broke logging for active owner logger1");
}

void TestRegressionCoverage::test_recreateFileLoggerBeforeDeleteLaterCompletes()
{
    const QString fileName = uniqueName("regression_deletelater_race") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_race"), 1);

    Logger *logger1 = ul->createFileLogger("TempLogger1", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger1->log(UNQL::LOG_INFO, "message from TempLogger1");

    LogWriter &fw1 = ul->getFileWriter(fileName, wc, ok);
    QPointer<LogWriter> fw1Guard(&fw1);

    // Deterministically hold the worker thread event loop so that DeferredDelete
    // from deleteLater() is still pending when TempLogger2 opens the same file.
    QSemaphore workerEntered;
    QSemaphore allowWorkerToProceed;
    QMetaObject::invokeMethod(&fw1, [&]() {
        workerEntered.release();
        allowWorkerToProceed.tryAcquire(1, 1000);
    }, Qt::QueuedConnection);

    QVERIFY(workerEntered.tryAcquire(1, 1000));

    // Destroy the last logger on fileName and immediately create a new one on the same file
    delete logger1;
    Logger *logger2 = ul->createFileLogger("TempLogger2", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger2->log(UNQL::LOG_INFO, "message from TempLogger2");

    LogWriter &fw2 = ul->getFileWriter(fileName, wc, ok);
    const bool twoDistinctWritersAliveOnSameFile = (!fw1Guard.isNull() && (&fw1 != &fw2));

    allowWorkerToProceed.release();
    QTest::qWait(100);

    logger2->flush();
    delete logger2;
    QTest::qWait(100);
    removeIfExists(fileName);

    QVERIFY2(!twoDistinctWritersAliveOnSameFile,
             "Two distinct FileWriter instances were simultaneously alive on the same file due to deleteLater() race");
}

void TestRegressionCoverage::test_fileRotationStatePreservedAcrossTemporaryLoggers()
{
    const QString baseName = uniqueName("regression_rot_state");
    const QString file0 = baseName + ".log";
    const QString file1 = baseName + "-1.log";
    const QString file2 = baseName + "-2.log";
    removeIfExists(file0);
    removeIfExists(file1);
    removeIfExists(file2);

    WriterConfig wc;
    wc.writerFlushSecs = 60;
    wc.maxFileSize = 1; // 1 MB
    wc.maxFileNum = 2;  // Keep at most 2 files
    wc.rotationPolicy = UNQL::HigherNumbersNewer;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rot_state"), 1);

    const QByteArray chunk(1000, 'A'); // 1 KB per log line

    // 1. First temporary logger writes > 1 MB and rotates from file0 to file1
    Logger *logger1 = ul->createFileLogger("RTP_Call1", file0, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    for (int i = 0; i < 1100; ++i) {
        logger1->log(UNQL::LOG_INFO, "%s", chunk.constData());
    }
    logger1->flush();

    QVERIFY2(QFileInfo::exists(file0), qPrintable(file0));
    QVERIFY2(QFileInfo::exists(file1), qPrintable(file1));

    // Destroy the temporary logger (e.g. end of Call 1)
    delete logger1;
    QTest::qWait(100);

    // 2. Second temporary logger opens the same base file (e.g. Call 2)
    Logger *logger2 = ul->createFileLogger("RTP_Call2", file0, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger2->log(UNQL::LOG_INFO, "CALL2_MARKER_LINE");
    for (int i = 0; i < 1100; ++i) {
        logger2->log(UNQL::LOG_INFO, "%s", chunk.constData());
    }
    logger2->flush();

    const QString file1Contents = readFile(file1);
    const bool call2WroteToFile1 = file1Contents.contains("CALL2_MARKER_LINE");
    const bool file2Created = QFileInfo::exists(file2);
    const bool oldestFile0Removed = !QFileInfo::exists(file0);

    delete logger2;
    QTest::qWait(100);
    removeIfExists(file0);
    removeIfExists(file1);
    removeIfExists(file2);

    QVERIFY2(call2WroteToFile1,
             "Temporary logger recreation lost m_rotationCurFileNumber and reset output back to file 0 instead of file -1");
    QVERIFY2(file2Created,
             "Second rotation did not advance to file -2");
    QVERIFY2(oldestFile0Removed,
             "Temporary logger recreation lost m_lastUsedFilenames and failed to remove oldest rotated file0");
}

#ifdef ENABLE_UNQL_NETLOG
void TestRegressionCoverage::test_tlsWritersUseSslSockets()
{
    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_tls"), 1);
    LogWriter &writer = ul->getNetworkWriter("127.0.0.1", 6514, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const auto sslSockets = writer.findChildren<QSslSocket*>();
    QVERIFY2(!sslSockets.isEmpty(), "TLS network writer should own at least one QSslSocket");
}

void TestRegressionCoverage::test_syslogMessageFactoryFormatting()
{
    SysLogMessageFactory slmf;
    slmf.m_hostname = "testhost.example.com";
    slmf.m_appname = "testapp";
    slmf.m_pid = "4321";
    slmf.m_mid = "MSG_ID_42";
    slmf.m_facility = 16; // local0
    slmf.m_severity = 6;  // informational
    slmf.m_timestamp = QDateTime::fromString("2026-10-27T12:00:00.000Z", Qt::ISODateWithMs);
    slmf.m_msgBody = "Syslog message test body";

    const QString msg = slmf.generateMessage();

    // Priority = facility * 8 + severity = 16 * 8 + 6 = 134 -> starts with "<134>1 "
    QVERIFY2(msg.startsWith("<134>1 "), qPrintable(msg));
    QVERIFY2(msg.contains("testhost.example.com testapp 4321 MSG_ID_42 -"), qPrintable(msg));
    QVERIFY2(msg.endsWith("Syslog message test body"), qPrintable(msg));
}

void TestRegressionCoverage::test_rsyslogSeverityMapping()
{
    // RFC 5424 Table 2 mapping
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_FATAL), static_cast<quint8>(0));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_ALARM), static_cast<quint8>(1));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_CRITICAL), static_cast<quint8>(2));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_ERROR), static_cast<quint8>(3));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_WARNING), static_cast<quint8>(4));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_NOTICE), static_cast<quint8>(5));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_INFO), static_cast<quint8>(6));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_DBG), static_cast<quint8>(7));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_DBG_ALL), static_cast<quint8>(7));
}

void TestRegressionCoverage::test_rsyslogWriterTransmitsOverUdp()
{
    QUdpSocket receiver;
    QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));
    const quint16 port = receiver.localPort();

    WriterConfig wc;
    wc.netProtocol = UNQL::UDP;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_udp"), 1);

    const QString msgId = "TEST_UDP_ID";
    const quint8 facility = 16; // local0
    Logger *logger = ul->createRSyslogLogger("RSyslogUdpLogger", msgId, facility, "127.0.0.1", port, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QString logLine = "UDP Syslog Datagram Delivered";
    logger->log(UNQL::LOG_INFO, "%s", qPrintable(logLine));
    logger->flush();

    bool foundExpectedLogLine = false;
    for (int attempts = 0; attempts < 10; ++attempts) {
        while (receiver.hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(receiver.pendingDatagramSize());
            receiver.readDatagram(datagram.data(), datagram.size());

            const QString packet = QString::fromUtf8(datagram);
            if (packet.contains(logLine)) {
                foundExpectedLogLine = true;
                // facility 16 * 8 + severity 6 (LOG_INFO) = 134
                QVERIFY2(packet.startsWith("<134>1"), qPrintable(packet));
                QVERIFY2(packet.contains(msgId), qPrintable(packet));
                break;
            }
        }
        if (foundExpectedLogLine) break;
        receiver.waitForReadyRead(300);
    }

    QVERIFY2(foundExpectedLogLine, "Did not receive the expected UDP syslog datagram");

    delete logger;
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_rsyslogWriterDormantLifecycleAndPurge()
{
    WriterConfig wc;
    wc.netProtocol = UNQL::UDP;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_lc"), 1);

    LogWriter &rw = ul->getRSyslogWriter("MID_LC", 16, "127.0.0.1", 5140, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> rwGuard(&rw);

    Logger *l1 = ul->createDummyLogger("RsysL1", wc);
    Logger *l2 = ul->createDummyLogger("RsysL2", wc);

    QCOMPARE(ul->addWriterToLogger(l1, rw), 0);
    QCOMPARE(ul->addWriterToLogger(l2, rw), 0);

    delete l2;
    ul->purgeUnusedWriters();
    QVERIFY2(!rwGuard.isNull(), "RSyslogWriter was purged while l1 was still attached");

    delete l1; // Transitions to dormant (refcount == 1)
    ul->purgeUnusedWriters();
    QTest::qWait(100);
    QVERIFY2(rwGuard.isNull(), "Dormant RSyslogWriter was not purged by purgeUnusedWriters()");
}

void TestRegressionCoverage::test_tcpDeleteLoggerWithPurgeDeliversQueuedMessage()
{
    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.writerFlushSecs = 3600;
    wc.reconnectionSecs = 1;

    const QString text = "T0a_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t0a"), 1);
    Logger *logger = ul->createNetworkLogger("T0aLogger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));
    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(QTest::qWaitFor([&]() { return srv.data.contains(text.toLatin1()); }, 2000),
             "The server did not receive the message of a deleted logger");
}

void TestRegressionCoverage::test_rsyslogTcpDeleteLoggerKeepsSyslogFormat()
{
    // the messages still queued when a syslog writer is destroyed must be sent as syslog messages: the final flush
    // must not run in ~RemoteWriter, where RSyslogWriter::getMessage() is no longer reachable
    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.writerFlushSecs = 3600;
    wc.reconnectionSecs = 1;

    const QString text = "Tsys_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_tsys"), 1);
    Logger *logger = ul->createRSyslogLogger("TsysLogger", "MSGID", 16, "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));
    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(QTest::qWaitFor([&]() { return srv.data.contains(text.toLatin1()); }, 3000),
             "The server did not receive the message of a deleted syslog logger");
    // a message formatted without the syslog header starts with its time stamp "[yyyy-..."; on this version a
    // multi-line message continues on lines of its own (CR LF framing), so only the message starts are checked
    const QList<QByteArray> lines = srv.data.split('\n');
    int checked = 0;
    for (const QByteArray &line : lines) {
        if (line.contains(text.toLatin1()) || line.contains("LogWriter Started")) {
            QVERIFY2(line.startsWith("<"), qPrintable("A message without the syslog header was sent: " + QString::fromLatin1(line)));
            ++checked;
        }
        QVERIFY2(!line.startsWith("[2"), qPrintable("A message without the syslog header was sent: " + QString::fromLatin1(line)));
    }
    QVERIFY(checked >= 2);
}

void TestRegressionCoverage::test_tcpDeleteLoggerDormantDeliversQueuedMessage()
{
    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.writerFlushSecs = 3600;
    wc.reconnectionSecs = 1;

    const QString text = "T0b_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t0b"), 1);
    Logger *logger = ul->createNetworkLogger("T0bLogger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));
    delete logger; // the writer becomes dormant, no purge

    QVERIFY2(QTest::qWaitFor([&]() { return srv.data.contains(text.toLatin1()); }, 2000),
             "The server did not receive the message of a deleted logger (dormant writer)");
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_flushDoesNotWaitForTlsHandshake()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 3600;

    const QString text = "T1_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t1"), 1);
    Logger *logger = ul->createNetworkLogger("T1Logger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));
    QVERIFY2(QTest::qWaitFor([&]() { return !srv.data.isEmpty(); }, 10000), "No ClientHello arrived");

    QElapsedTimer t;
    t.start();
    logger->flush();
    const qint64 elapsed = t.elapsed();

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(elapsed < 1000, qPrintable(QString("flush() took %1 ms during a stalled TLS handshake").arg(elapsed)));
    QVERIFY2(!srv.data.contains(text.toLatin1()), "The log text reached a server that never completed the handshake");
}

void TestRegressionCoverage::test_flushAllWritersDoesNotWaitForTlsHandshake()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t2"), 1);
    Logger *logger = ul->createNetworkLogger("T2Logger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "T2 message");
    QVERIFY2(QTest::qWaitFor([&]() { return !srv.data.isEmpty(); }, 10000), "No ClientHello arrived");

    QElapsedTimer t;
    t.start();
    ul->flushAllWriters();
    const qint64 elapsed = t.elapsed();

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(elapsed < 1000, qPrintable(QString("flushAllWriters() took %1 ms during a stalled TLS handshake").arg(elapsed)));
}

void TestRegressionCoverage::test_deleteLoggerDoesNotWaitForTlsHandshake()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t3"), 1);
    LogWriter &rw = ul->getNetworkWriter("127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> rwGuard(&rw);

    Logger *logger = ul->createDummyLogger("T3Logger", wc);
    QCOMPARE(ul->addWriterToLogger(logger, rw), 0);
    logger->log(UNQL::LOG_INFO, "T3 message");
    QVERIFY2(QTest::qWaitFor([&]() { return !srv.data.isEmpty(); }, 10000), "No ClientHello arrived");

    QElapsedTimer t;
    t.start();
    delete logger;
    ul->purgeUnusedWriters();
    const qint64 elapsed = t.elapsed();

    QVERIFY2(elapsed < 1000, qPrintable(QString("delete logger + purgeUnusedWriters() took %1 ms during a stalled TLS handshake").arg(elapsed)));

    // the writer thread may still wait for the end of the attempt (at most 10 s) before it destroys the writer
    QVERIFY2(QTest::qWaitFor([&]() { return rwGuard.isNull(); }, 20000), "The purged writer was not destroyed");
    QVERIFY2(QTest::qWaitFor([&]() { return srv.peerClosed >= 1; }, 5000), "The server did not see the client close");
}

void TestRegressionCoverage::test_fileWriterFlushesWhileTlsHandshakeStalls()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    const QString fileName = uniqueName("regression_t4") + ".log";
    removeIfExists(fileName);

    WriterConfig fwc;
    fwc.writerFlushSecs = 1;

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t4"), 1);
    Logger *fileLogger = ul->createFileLogger("T4File", fileName, fwc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    Logger *netLogger = ul->createNetworkLogger("T4Net", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    QVERIFY2(QTest::qWaitFor([&]() { return !srv.data.isEmpty(); }, 10000), "No ClientHello arrived");

    const QString marker = "T4_marker_" + uniqueName("x");
    fileLogger->log(UNQL::LOG_INFO, "%s", qPrintable(marker));
    const bool found = QTest::qWaitFor([&]() { return readFile(fileName).contains(marker); }, 3000);

    delete netLogger;
    delete fileLogger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);

    QVERIFY2(found, "The file writer did not flush within 3 s while the TLS writer was stalled");
}

void TestRegressionCoverage::test_tlsConnectTimesOutAndRetries()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 1;

    const QString text = "T5_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t5"), 1);
    Logger *logger = ul->createNetworkLogger("T5Logger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));

    QVERIFY2(QTest::qWaitFor([&]() { return srv.accepted >= 1; }, 10000), "No connection arrived");

    // no overlapping attempts while the first one is still running (it times out after 10 s)
    QTest::qWait(8000);
    const int acceptedDuring = srv.accepted;

    const bool retried = QTest::qWaitFor([&]() { return srv.accepted >= 2; }, 15000);
    const int closedByClient = srv.peerClosed;
    const bool textLeaked = srv.data.contains(text.toLatin1());

    delete logger;
    ul->purgeUnusedWriters();

    QCOMPARE(acceptedDuring, 1);
    QVERIFY2(retried, "The writer never retried after a stalled TLS handshake");
    QVERIFY2(closedByClient >= 1, "The client did not close the stalled connection");
    QVERIFY2(!textLeaked, "The log text reached a server that never completed the handshake");
}

void TestRegressionCoverage::test_tcpWriterConnectsWhenServerStartsLater()
{
    quint16 port = 0;
    {
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        port = probe.serverPort();
        probe.close();
    }

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.reconnectionSecs = 1;
    wc.writerFlushSecs = 1;

    const QString text = "T6_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t6"), 1);
    Logger *logger = ul->createNetworkLogger("T6Logger", "127.0.0.1", port, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));

    QTest::qWait(1500);
    FakeServer srv;
    QVERIFY(srv.listenOn(port));

    const bool got = QTest::qWaitFor([&]() { return srv.data.contains(text.toLatin1()); }, 10000);

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(got, "The writer did not connect to a server that started later");
}

#ifndef Q_OS_WIN
void TestRegressionCoverage::test_failedTlsAttemptsAreCountedOnce()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv(FakeServer::CloseAtOnce);
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 1;

    QThread thread;
    ProbeWriter *writer = new ProbeWriter("127.0.0.1", srv.port(), wc);
    writer->moveToThread(&thread);
    thread.start();
    writer->run();

    QTest::qWait(4500);
    const int accepted = srv.accepted;
    const QStringList texts = writer->queuedTexts();
    int failures = 0, disconnections = 0;
    for (const QString &s : texts) {
        if (s.contains("Connection fail to server"))
            ++failures;
        if (s.contains("Disconnected from server"))
            ++disconnections;
    }

    QMetaObject::invokeMethod(writer, [writer]() { delete writer; }, Qt::BlockingQueuedConnection);
    thread.quit();
    QVERIFY(thread.wait(15000));

    QVERIFY2(accepted >= 2, qPrintable(QString("only %1 connections").arg(accepted)));
    QVERIFY2(failures >= 2, qPrintable(QString("%1 'Connection fail' messages: %2").arg(failures).arg(texts.join(" | "))));
    QVERIFY2(disconnections == 0, qPrintable(QString("%1 'Disconnected from server' messages for attempts that never succeeded").arg(disconnections)));
}
#endif

void TestRegressionCoverage::test_tcpWriterReconnectsAfterServerClosed()
{
    FakeServer srv(FakeServer::CloseAfterText);
    const QString text1 = "T8_first_" + uniqueName("x");
    const QString text2 = "T8_second_" + uniqueName("x");
    srv.closeText = text1.toLatin1();
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.reconnectionSecs = 1;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t8"), 1);
    Logger *logger = ul->createNetworkLogger("T8Logger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text1));
    QVERIFY2(QTest::qWaitFor([&]() { return srv.data.contains(text1.toLatin1()); }, 5000), "First message not received");
    QTest::qWait(300); // the client notices the close

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text2));
    const bool got = QTest::qWaitFor([&]() { return srv.data.contains(text2.toLatin1()); }, 8000);
    const int accepted = srv.accepted;

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(got, "Second message not received after the server closed the connection");
    QVERIFY2(accepted >= 2, "No second connection");
}
#endif

#ifdef ENABLE_UNQL_DBLOG
void TestRegressionCoverage::test_dbWriterCreatesTableAndLogsEvents()
{
    const QString dbFile = uniqueName("regression_db_events") + ".sqlite";
    removeIfExists(dbFile);

    WriterConfig wc;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_db_events"), 1);

    Logger *logger = ul->createDbLogger("TestDbModule", dbFile, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "Info message in SQLite");
    logger->log(UNQL::LOG_WARNING, "Warning message in SQLite");
    logger->flush();

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(QFile::exists(dbFile), "Database file was not created");

    const QString connName = uniqueName("verify_db_conn");
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
        db.setDatabaseName(dbFile);
        QVERIFY2(db.open(), "Failed to open SQLite database directly");

        // Verify ul_level table
        QSqlQuery qLevel(db);
        QVERIFY(qLevel.exec("SELECT COUNT(*) FROM ul_level"));
        QVERIFY(qLevel.next());
        QVERIFY2(qLevel.value(0).toInt() >= 7, "ul_level has missing rows");

        // Verify ul_event table
        QSqlQuery qEvent(db);
        QVERIFY(qEvent.exec("SELECT module, level, message FROM ul_event WHERE module = 'TestDbModule' ORDER BY id ASC"));

        QVERIFY(qEvent.next());
        QCOMPARE(qEvent.value(0).toString(), QString("TestDbModule"));
        QCOMPARE(qEvent.value(1).toInt(), static_cast<int>(UNQL::LOG_INFO));
        QCOMPARE(qEvent.value(2).toString(), QString("Info message in SQLite"));

        QVERIFY(qEvent.next());
        QCOMPARE(qEvent.value(0).toString(), QString("TestDbModule"));
        QCOMPARE(qEvent.value(1).toInt(), static_cast<int>(UNQL::LOG_WARNING));
        QCOMPARE(qEvent.value(2).toString(), QString("Warning message in SQLite"));

        db.close();
    }
    QSqlDatabase::removeDatabase(connName);
    removeIfExists(dbFile);
    removeIfExists("NRDBH.log");
}

void TestRegressionCoverage::test_dbWriterDormantLifecycleAndPurge()
{
    const QString dbFile = uniqueName("regression_db_lifecycle") + ".sqlite";
    removeIfExists(dbFile);

    WriterConfig wc;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_db_lifecycle"), 1);

    LogWriter &dw = ul->getDbWriter(dbFile, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> dwGuard(&dw);

    Logger *l1 = ul->createDummyLogger("DbL1", wc);
    Logger *l2 = ul->createDummyLogger("DbL2", wc);

    QCOMPARE(ul->addWriterToLogger(l1, dw), 0);
    QCOMPARE(ul->addWriterToLogger(l2, dw), 0);

    delete l2;
    ul->purgeUnusedWriters();
    QVERIFY2(!dwGuard.isNull(), "DbWriter was purged while l1 was still attached");

    delete l1; // Transitions to dormant (refcount == 1)
    ul->purgeUnusedWriters();
    QTest::qWait(100);
    QVERIFY2(dwGuard.isNull(), "Dormant DbWriter was not purged by purgeUnusedWriters()");

    removeIfExists(dbFile);
    removeIfExists("NRDBH.log");
}
#endif

QTEST_MAIN(TestRegressionCoverage)

#include "tst_testregressioncoverage.moc"
