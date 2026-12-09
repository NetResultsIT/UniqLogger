#ifndef TST_FILEWRITERROTATIONS_H
#define TST_FILEWRITERROTATIONS_H

#include <QObject>
#include <FileWriter.h>
class FileWriterRotations : public FileWriter
{
    Q_OBJECT

    QString m_currentSubFolder;
    QStringList m_filenames;
public:
    explicit FileWriterRotations(WriterConfig wc=WriterConfig());
    void cleanupFiles(QStringList);
    void runCompressionFailure(int compressionAlg, UNQL::FileRotationNamingPolicyType policy, bool blockAllArchives);

protected:
    //test control of the write of a batch of messages: m_failWrites makes it fail without writing; m_partialWriteBytes >= 0
    //writes only that many bytes (one time) and reports them
    qint64 writeBytesToLogFile(const QByteArray &i_data) override;
    bool m_failWrites = false;
    int m_partialWriteBytes = -1;

signals:

public slots:
    //basic time rotation test methods not to be called directly
    void testRotateForTimePolicy(int compressionAlg, UNQL::FileRotationTimePolicyType timerotPolicy, QString initdatetime);
    void testRotateForTimePolicyAndSizeHigherNewer(int compressionAlg, UNQL::FileRotationTimePolicyType timerotPolicy, QString initdatetime);
    void testRotateForTimePolicyAndSizeStrict(int compressionAlg, UNQL::FileRotationTimePolicyType timerotPolicy, QString initdatetime);

private slots:
    void init(); //called before each test
    void cleanup(); //called at the end of each test

private slots: //switch to public to ignore some
    //utility tests
    void testRenameOldFiles();
    void testCalculateLogInfo();
    void testRemoveOldestFiles();
    void testRemoveLeftovers();
    void testRemoveLeftoversCompressedZipAndGzip();
    void testRemoveLeftoversBasenameWithRegexCharacters();
    void testRemoveLeftoversOnlyOfThisBaseName();
    void testRemoveLeftoversWithoutExtension();
    void testRemoveLeftoversKeepsMaxFileNum();
    void testRemoveLeftoversKeepsAllWhenMaxFileNumIsZero();
    void testRemoveLeftoversNeverTouchesCurrentFile();
    void testRemoveLeftoversTooRecentIsInfo();
    void testRemoveLeftoversOrderOfNumberedFiles_data();
    void testRemoveLeftoversOrderOfNumberedFiles();
    //a leftover dated in the future (the clock went back) is kept, reported with a warning, and takes no place to keep
    void testRemoveLeftoversKeepsFutureDated_data();
    void testRemoveLeftoversKeepsFutureDated();
    //the leftovers kept at start join the rotation: the run never has more than maxFileNum files
    void testLeftoversJoinRotation_data();
    void testLeftoversJoinRotation();

    //Logger::flush() writes on the calling thread: concurrent writes must rotate once
    void testConcurrentWritesRotateOnce();

    //a failed compression must not lose or leak files (the archive name is taken by a directory)
    void testCompressionFailureStrictGzip();
    void testCompressionFailureStrictZip();
    void testCompressionFailureHigherNewerGzip();
    void testCompressionFailureHigherNewerZip();
    void testCompressionFailureHigherNewerOneArchiveGzip();
    void testCompressionFailureHigherNewerOneArchiveZip();

    //time rotation (simple) tests
    void testRotateWithPerMinuteRotation(int compressionAlg=0);
    void testRotateWithElapsedMinutesRotation(int compressionAlg=0);
    void testRotateWithHourlyRotation(int compressionAlg=0);
    void testRotateWithDailyRotation(int compressionAlg=0);
    void testRotateWithPerMinuteRotationGzipCompressed();
    void testRotateWithPerMinuteRotationZipCompressed();
    void testRotateWithHourlyRotationGzipCompressed();
    void testRotateWithHourlyRotationZipCompressed();
    void testRotateWithDailyRotationGzipCompressed();
    void testRotateWithDailyRotationZipCompressed();
    void testRotateWithElapsedMinutesRotationGzipCompressed();
    void testRotateWithElapsedMinutesRotationZipCompressed();

    //time rotation with incremental numbers tests
    void testRotateWithPerMinuteRotationAndSizeHigherNewer(int compressionAlg=0);
    void testRotateWithPerMinuteRotationAndSizeHigherNewerGzipCompressed();
    void testRotateWithPerMinuteRotationAndSizeHigherNewerZipCompressed();
    void testRotateWithElapsedMinutesRotationAndSizeHigherNewer(int compressionAlg=0);
    void testRotateWithElapsedMinutesRotationAndSizeHigherNewerGzipCompressed();
    void testRotateWithElapsedMinutesRotationAndSizeHigherNewerZipCompressed();
    void testRotateWithHourlyRotationAndSizeHigherNewer(int compressionAlg=0);
    void testRotateWithHourlyRotationAndSizeHigherNewerGzipCompressed();
    void testRotateWithHourlyRotationAndSizeHigherNewerZipCompressed();
    void testRotateWithDailyRotationAndSizeHigherNewer(int compressionAlg=0);
    void testRotateWithDailyRotationAndSizeHigherNewerGzipCompressed();
    void testRotateWithDailyRotationAndSizeHigherNewerZipCompressed();

    // size-based rotation tests
    void testRotateForIncrementalNumbers(int compressionAlg=0);
    void testRotateForIncrementalNumbersGzipCompressed();
    void testRotateForIncrementalNumbersZipCompressed();
    void testRotateForStrictNumbers(int compressionAlg=0);
    void testRotateForStrictNumbersGzipCompressed();
    void testRotateForStrictNumbersZipCompressed();

    //time rotation with strict numbers tests
    void testRotateWithPerMinuteRotationAndSizeStrict(int compressionAlg=0);
    void testRotateWithPerMinuteRotationAndSizeStrictGzipCompressed();
    void testRotateWithPerMinuteRotationAndSizeStrictZipCompressed();
    void testRotateWithElapsedMinutesRotationAndSizeStrict(int compressionAlg=0);
    void testRotateWithElapsedMinutesRotationAndSizeStrictGzipCompressed();
    void testRotateWithElapsedMinutesRotationAndSizeStrictZipCompressed();
    void testRotateWithHourlyRotationAndSizeStrict(int compressionAlg=0);
    void testRotateWithHourlyRotationAndSizeStrictGzipCompressed();
    void testRotateWithHourlyRotationAndSizeStrictZipCompressed();
    void testRotateWithDailyRotationAndSizeStrict(int compressionAlg=0);
    void testRotateWithDailyRotationAndSizeStrictGzipCompressed();
    void testRotateWithDailyRotationAndSizeStrictZipCompressed();

    //a dormant writer (deactivated, file closed) stays closed until activateWriter(); setWriterConfig runs on the writer thread
    void testDormantWriterIsNotReopenedByTimerTick();
    void testFinalRotationMessagesWrittenBeforeDormant();
    void testSetWriterConfigRunsOnWriterThread();

    //a failed write keeps the messages and closes the file; they are written when the file can be written again
    void testWriteFailureKeepsMessages();
    void testPartialWriteRewritesMessage();
    void testRepeatedWriteFailuresReportOnce();
    //WriterConfig::maxMessageNum bounds the messages kept while the file cannot be written; 0 keeps them all
    void testQueueLimitWhileWriteFails();
    void testUnlimitedQueueWhenMaxMessageNumIsZero();
    //a log file that cannot be opened (its folder is missing) is reported once, not at every flush, and recovers
    void testOpenFailureReportsOnce();
};

#endif // TST_FILEWRITERROTATIONS_H
