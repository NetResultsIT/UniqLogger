#include "tst_FileWriterRotations.h"

#include <atomic>
#include <thread>
#include <vector>

#include <FileWriter.h>

//needed for compression name function
#include "ext/filecompressor/src/NrFileCompressor.h"

#include <QtTest/QtTest>

FileWriterRotations::FileWriterRotations(WriterConfig wc)
    : FileWriter(wc)
{

}

// UTILITY FUNX

void createFile(QString fname)
{
    QFile f(fname);
    f.open(QIODevice::WriteOnly);
    f.close();
}


void writeToFile(QString fname, int megabytes)
{
    QFile f(fname);
    QString s;
    s.fill('x', megabytes * 1E6);
    f.open(QIODevice::WriteOnly);
    f.write(s.toUtf8());
    f.close();
}


void deleteFile(QString fname)
{
    QFile f(fname);
    qDebug() << "about to remove" << fname;
    bool b = f.remove();
    if (!b) {
        qWarning() << "Could not remove file " << fname << " - " << f.errorString();
    }
}


QString getFileWithFullPath(const QString filename, QString path=(QDir::currentPath() + QDir::separator()))
{
    QChar sep = '/';
    path = QDir::fromNativeSeparators(path);
    if (!path.endsWith(sep) && !filename.startsWith(sep))
        path.append(sep);
    qDebug() << path << filename;
    return path + filename;
}


QString getCompressedExten(int alg) {
    QString compressedExt;
    switch (alg) {
        case 1:
            qDebug() << "Using Gzip compression";
            compressedExt = ".gz";
            break;
        case 2:
            qDebug() << "Using ZIP compression";
            compressedExt = ".zip";
            break;
        default:
            qDebug() << "NOT using compression";
    }
    return compressedExt;
}


QString getCompressedFilename(QString fname, int compressionAlg)
{
    QString s = NrFileCompressor::getCompressedFilename(fname, static_cast<NrFileCompressor::compressedFileFormatEnum>(compressionAlg));
    return s;
}

//END OF UTILITY FUNX

void FileWriterRotations::init()
{
    qDebug() << Q_FUNC_INFO;
    QString testName = QTest::currentTestFunction();
    m_currentSubFolder = testName;
    m_filenames.clear();

    //start from an empty folder: a previous failed or aborted run can have left files in it
    if (QDir(m_currentSubFolder).exists()) {
        QVERIFY(QDir(m_currentSubFolder).removeRecursively());
    }
    QVERIFY(QDir::current().mkdir(m_currentSubFolder));

    resetLastUsedFilenames();
    setTestingCurrentDateTime(QDateTime());
    m_Config = WriterConfig();
}

void FileWriterRotations::cleanup()
{
    cleanupFiles(m_filenames);
    //remove what is left as well (compressed files, files of a failed test): a later run must start from scratch
    bool b = QDir(m_currentSubFolder).removeRecursively();
    QVERIFY(b);
}

void FileWriterRotations::cleanupFiles(QStringList filenames) {
    foreach (QString s, filenames) {
        deleteFile(m_currentSubFolder + "/" + s);
        QVERIFY(!QFile::exists(m_currentSubFolder + "/" + s));
    }
}


void
FileWriterRotations::testCalculateLogInfo()
{
    LogFileInfo lfi;
    //this->setOutputFile("log.txt");

    lfi = this->calculateLogFilePattern("log.txt");
    qDebug() << "basename: " << lfi.basename;
    qDebug() << "path: " << lfi.path;
    qDebug() << "ext: " << lfi.extension;
    qDebug() << "pattern: " << lfi.pattern;
    QVERIFY(lfi.basename == "log");
    QVERIFY(lfi.basename != "XXX");
    QVERIFY(lfi.extension == "txt");
    QVERIFY(lfi.path == QDir::currentPath() + "/");

    lfi = this->calculateLogFilePattern("/Users/lamonica/testlog.txt");
    qDebug() << "basename: " << lfi.basename;
    qDebug() << "path: " << lfi.path;
    qDebug() << "ext: " << lfi.extension;
    qDebug() << "pattern: " << lfi.pattern;
    QVERIFY(lfi.basename == "testlog");
    QVERIFY(lfi.basename != "XXX");
    QVERIFY(lfi.extension == "txt");
    QVERIFY(lfi.path == "/Users/lamonica/");


    lfi = this->calculateLogFilePattern("/Users/lamonica/noextlog");
    qDebug() << "basename: " << lfi.basename;
    qDebug() << "path: " << lfi.path;
    qDebug() << "ext: " << lfi.extension;
    qDebug() << "pattern: " << lfi.pattern;
    QVERIFY(lfi.basename == "noextlog");
    QVERIFY(lfi.basename != "XXX");
    QVERIFY(lfi.extension == "");
    QVERIFY(lfi.path == "/Users/lamonica/");


    lfi = this->calculateLogFilePattern("/Users/f.lamonica/a-log-with.more-than.one.dot.log");
    qDebug() << "basename: " << lfi.basename;
    qDebug() << "path: " << lfi.path;
    qDebug() << "ext: " << lfi.extension;
    qDebug() << "pattern: " << lfi.pattern;
    QVERIFY(lfi.basename == "a-log-with.more-than.one.dot");
    QVERIFY(lfi.basename != "XXX");
    QVERIFY(lfi.extension == "log");
    QVERIFY(lfi.path == "/Users/f.lamonica/");
}


void
FileWriterRotations::testRemoveOldestFiles()
{
    //QSKIP("Adjusting code...");

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    m_filenames << "log.txt"
                << "log-1.txt"
                << "log-2.txt"
                << "log-3.txt";

    cleanupFiles(m_filenames);

    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 1;
    m_Config.rotationPolicy = UNQL::HigherNumbersNewer;
    m_Config.timeRotationPolicy= UNQL::NoTimeRotation;

    foreach (QString s, m_filenames) {
        createFile(path + s);
    }

    for (int i=0; i<m_filenames.size(); i++)
        m_lastUsedFilenames.enqueue(path + m_filenames[i]);

    qDebug() << m_lastUsedFilenames;
    removeOldestFiles();
    qDebug() << m_lastUsedFilenames;

    QVERIFY(!QFile::exists(path + m_filenames[0]));
    QVERIFY(QFile::exists(path + m_filenames[1]));
    QVERIFY(QFile::exists(path + m_filenames[2]));
    QVERIFY(QFile::exists(path + m_filenames[3]));
}


void
FileWriterRotations::testRemoveLeftovers()
{
    int maxfiles = 4;
    QList<QDateTime> dtlist;

    QString initialdatetime = "2021-03-19T01:57:32";
    UNQL::FileRotationTimePolicyType timerotPolicy = UNQL::HourlyRotation;

    QDateTime dt = QDateTime::fromString(initialdatetime, Qt::ISODate);
    QVERIFY(dt.isValid());

    //config
    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 0;
    //m_Config.rotationPolicy = UNQL::HigherNumbersNewer;
    m_Config.timeRotationPolicy = timerotPolicy;
    //m_Config.compressionAlgo = compressionAlg;
    m_Config.maxMinutes = 1;

    dt = adjustDateTimeForFileSuffix(dt);

    int rotation_seconds = 60;
    if (timerotPolicy == UNQL::HourlyRotation)
        rotation_seconds = 3600;
    if (timerotPolicy == UNQL::DailyRotation)
        rotation_seconds = 3600 * 24;

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    //define the filenames each more in the future than previous
    for (int i=0; i<maxfiles; i++) {
        dtlist << dt.addSecs(i * rotation_seconds); //add one minute, hour or day
        QVERIFY(dtlist[i].isValid());
        m_filenames << "log" + dtlist[i].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
        createFile(path + m_filenames[i]);
    }

    //go ahead in the future 3 hours
    setTestingCurrentDateTime(dt.addSecs(3*rotation_seconds));
    //we configured that we want just 3 files so when we set the new output file we should get rid of
    //the first two entries of filenames

    setOutputFile(path + "log.txt");
    removeLeftoversFromPreviousRun();
    qDebug() << "Looking for file (should not exist) " << path + m_filenames[0];
    QVERIFY(!QFile::exists(path + m_filenames[0]));
    qDebug() << "Looking for file (should not exist) " << path + m_filenames[1];
    QVERIFY(!QFile::exists(path + m_filenames[1]));
    qDebug() << "Looking for file " << path + m_filenames[2];
    QVERIFY(QFile::exists(path + m_filenames[2]));
    qDebug() << "Looking for file " << path + m_filenames[3];
    QVERIFY(QFile::exists(path + m_filenames[3]));
    QString currentLogFilename = QFileInfo(getCurrentLogFilename()).fileName();
    stopLogging();
    m_filenames << currentLogFilename; //add it to filename to remove in cleanup
}


void
FileWriterRotations::testRemoveLeftoversCompressedZipAndGzip()
{
    //leftovers that were compressed by a previous run: gzip keeps the name (log-DATE.txt.gz) while zip replaces
    //the ':' of the date with '_' on Linux and macOS (log-DATE.txt.zip with a different date format)
    m_Config.maxFileNum = 1; //only the current file is kept: every old leftover is a candidate
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;
    m_Config.compressionAlgo = 2;

    QDateTime dt = adjustDateTimeForFileSuffix(QDateTime::fromString("2021-03-19T01:57:32", Qt::ISODate));
    QVERIFY(dt.isValid());

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    QString oldZip = getCompressedFilename("log" + dt.toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt", 2);
    QString oldGzip = getCompressedFilename("log" + dt.addSecs(3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt", 1);
    QString oldPlain = "log" + dt.addSecs(-3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    QString recentZip = getCompressedFilename("log" + dt.addSecs(3 * 3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt", 2);
    createFile(path + oldZip);
    createFile(path + oldGzip);
    createFile(path + oldPlain);
    createFile(path + recentZip);
    m_filenames << recentZip;

    //three hours later: the first three are too old, the last one is too recent to be removed
    setTestingCurrentDateTime(dt.addSecs(3 * 3600));
    setOutputFile(path + "log.txt");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();
    stopLogging();

    QVERIFY2(!QFile::exists(path + oldPlain), "plain leftover not removed");
    QVERIFY2(!QFile::exists(path + oldGzip), "gzip leftover not removed");
    QVERIFY2(!QFile::exists(path + oldZip), qPrintable("zip leftover not removed: " + oldZip));
    QVERIFY2(QFile::exists(path + recentZip), "recent zip leftover was removed");
}


void
FileWriterRotations::testRemoveLeftoversBasenameWithRegexCharacters()
{
    //the base name must be matched literally: "log+(1)" is not a regular expression
    m_Config.maxFileNum = 1; //only the current file is kept: every old leftover is a candidate
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;

    QDateTime dt = adjustDateTimeForFileSuffix(QDateTime::fromString("2021-03-19T01:57:32", Qt::ISODate));
    QVERIFY(dt.isValid());

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    QString oldFile = "log+(1)" + dt.toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    QString recentFile = "log+(1)" + dt.addSecs(3 * 3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    //this name is matched only if '+' and '(1)' are taken as regular expression operators, it must not be removed
    QString otherFile = "logg1" + dt.toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    createFile(path + oldFile);
    createFile(path + recentFile);
    createFile(path + otherFile);
    m_filenames << recentFile << otherFile;

    setTestingCurrentDateTime(dt.addSecs(3 * 3600));
    setOutputFile(path + "log+(1).txt");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();
    stopLogging();

    QVERIFY2(!QFile::exists(path + oldFile), "leftover with regex characters in the base name not removed");
    QVERIFY(QFile::exists(path + recentFile));
    QVERIFY2(QFile::exists(path + otherFile), "a file of another base name was removed");
}


void
FileWriterRotations::testRemoveLeftoversOnlyOfThisBaseName()
{
    //the whole file name must match: another base name that ends with ours, or a file with more after the extension,
    //belongs to someone else and must stay
    m_Config.maxFileNum = 1; //only the current file is kept: every old leftover is a candidate
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;

    QDateTime dt = adjustDateTimeForFileSuffix(QDateTime::fromString("2021-03-19T01:57:32", Qt::ISODate));
    QVERIFY(dt.isValid());
    const QString suffix = dt.toString(DEF_UNQL_TIME_ROTATION_SUFFIX);

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    QString oldFile = "log" + suffix + ".txt";
    QString oldGzip = getCompressedFilename("log" + suffix + "-1.txt", 1);
    QStringList others;
    others << "mylog" + suffix + ".txt"                                //another base name ending with ours
           << getCompressedFilename("mylog" + suffix + ".txt", 1)
           << getCompressedFilename("mylog" + suffix + ".txt", 2)
           << "log" + suffix + ".txt.bak"                              //more after the extension
           << "log" + suffix + ".txtx";
    createFile(path + oldFile);
    createFile(path + oldGzip);
    for (const QString &f : others)
        createFile(path + f);
    m_filenames << others;

    setTestingCurrentDateTime(dt.addSecs(3 * 3600));
    setOutputFile(path + "log.txt");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();
    stopLogging();

    QVERIFY2(!QFile::exists(path + oldFile), "leftover not removed");
    QVERIFY2(!QFile::exists(path + oldGzip), "compressed numbered leftover not removed");
    for (const QString &f : others)
        QVERIFY2(QFile::exists(path + f), qPrintable("a file that is not a leftover of this writer was removed: " + f));
}


void
FileWriterRotations::testRemoveLeftoversWithoutExtension()
{
    //a log file without extension: its leftovers have no extension either (or only the one of the compression)
    m_Config.maxFileNum = 1; //only the current file is kept: every old leftover is a candidate
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;

    QDateTime dt = adjustDateTimeForFileSuffix(QDateTime::fromString("2021-03-19T01:57:32", Qt::ISODate));
    QVERIFY(dt.isValid());
    const QString suffix = dt.toString(DEF_UNQL_TIME_ROTATION_SUFFIX);

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    QString oldFile = "noext" + suffix;
    QString oldGzip = getCompressedFilename("noext" + dt.addSecs(3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX), 1);
    QString otherFile = "noext" + suffix + ".txt";   //a file with an extension is not ours
    createFile(path + oldFile);
    createFile(path + oldGzip);
    createFile(path + otherFile);
    m_filenames << otherFile;

    setTestingCurrentDateTime(dt.addSecs(3 * 3600));
    setOutputFile(path + "noext");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();
    stopLogging();

    QVERIFY2(!QFile::exists(path + oldFile), "leftover without extension not removed");
    QVERIFY2(!QFile::exists(path + oldGzip), "compressed leftover without extension not removed");
    QVERIFY2(QFile::exists(path + otherFile), "a file with an extension was removed");
}


void
FileWriterRotations::testRemoveLeftoversKeepsMaxFileNum()
{
    //the rotation keeps maxFileNum files: the current one and the maxFileNum - 1 newest leftovers; the older
    //leftovers go (when they are older than one rotation period)
    m_Config.maxFileNum = 5;
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::DailyRotation;

    QDateTime now = QDateTime::fromString("2021-03-19T12:00:00", Qt::ISODate);
    QVERIFY(now.isValid());
    QDateTime base = adjustDateTimeForFileSuffix(now);

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    QStringList leftovers;
    for (int days = 1; days <= 8; ++days) {
        leftovers << "log" + base.addDays(-days).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
        createFile(path + leftovers.last());
    }
    m_filenames << leftovers;

    setTestingCurrentDateTime(now);
    setOutputFile(path + "log.txt");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();
    stopLogging();

    for (int i = 0; i < 4; ++i)
        QVERIFY2(QFile::exists(path + leftovers[i]), qPrintable("a leftover of the newest maxFileNum - 1 was removed: " + leftovers[i]));
    for (int i = 4; i < 8; ++i)
        QVERIFY2(!QFile::exists(path + leftovers[i]), qPrintable("an old leftover was not removed: " + leftovers[i]));
}


void
FileWriterRotations::testRemoveLeftoversKeepsAllWhenMaxFileNumIsZero()
{
    //maxFileNum 0 means that the rotation keeps every file: no leftover is removed
    m_logMessageList.clear(); //the writer of the test is shared: drop the messages of the previous tests
    m_Config.maxFileNum = 0;
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;

    QDateTime now = QDateTime::fromString("2021-03-19T10:30:00", Qt::ISODate);
    QVERIFY(now.isValid());
    QDateTime base = adjustDateTimeForFileSuffix(now);

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    QStringList leftovers;
    for (int hours = 2; hours <= 5; ++hours) {
        leftovers << "log" + base.addSecs(-hours * 3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
        createFile(path + leftovers.last());
    }
    m_filenames << leftovers;

    setTestingCurrentDateTime(now);
    setOutputFile(path + "log.txt");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();

    for (const QString &f : leftovers)
        QVERIFY2(QFile::exists(path + f), qPrintable("a leftover was removed: " + f));
    for (const LogMessage &lm : m_logMessageList)
        QVERIFY2(!lm.message().contains("Removing leftovers"), qPrintable("unexpected line: " + lm.message()));
    stopLogging();
}


void
FileWriterRotations::testRemoveLeftoversNeverTouchesCurrentFile()
{
    //the clock of the test is in 2021, the current file is named with the real clock: it looks years old, but it is
    //the file we write on and it must stay
    m_logMessageList.clear(); //the writer of the test is shared: drop the messages of the previous tests
    m_Config.maxFileNum = 1;
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    setTestingCurrentDateTime(QDateTime::fromString("2021-03-19T10:30:00", Qt::ISODate));
    setOutputFile(path + "log.txt");
    const QString currentFile = getCurrentLogFilename();
    const QString currentName = QFileInfo(currentFile).fileName();
    m_filenames << currentName;
    QVERIFY2(QFile::exists(currentFile), "the current file was removed");

    for (const LogMessage &lm : m_logMessageList) {
        const QString line = lm.message();
        //(the word alone is not a test: the path of a line can hold it)
        QVERIFY2(!(line.contains(currentName) && (line.contains("Removing leftover logfile") || line.contains("Could not remove leftover")
                                                  || line.contains("deemed too recent"))), qPrintable("unexpected line: " + line));
    }

    appendMessage(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "message after the start", LogMessage::getCurrentTstampString()));
    writeToDevice();
    QFile f(currentFile);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY2(QString::fromUtf8(f.readAll()).contains("message after the start"), "the message is not in the current file");
    f.close();
    stopLogging();
}


void
FileWriterRotations::testRemoveLeftoversKeepsFutureDated_data()
{
    QTest::addColumn<int>("maxFileNum");
    QTest::newRow("maxFileNum 1") << 1;
    QTest::newRow("maxFileNum 3") << 3;
}


void
FileWriterRotations::testRemoveLeftoversKeepsFutureDated()
{
    //the clock went back (a device without a battery backed clock, a corrected clock): a leftover dated tomorrow is
    //kept and reported with a warning; it takes none of the maxFileNum - 1 places of the newest leftovers
    QFETCH(int, maxFileNum);
    m_logMessageList.clear(); //the writer of the test is shared: drop the messages of the previous tests
    m_Config.maxFileNum = maxFileNum;
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;

    QDateTime now = QDateTime::fromString("2021-03-19T10:30:00", Qt::ISODate);
    QVERIFY(now.isValid());
    QDateTime base = adjustDateTimeForFileSuffix(now);

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    const QString future = "log" + base.addDays(1).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    createFile(path + future);
    QStringList past; //newest first: 2, 3 and 4 hours old
    for (int hours = 2; hours <= 4; ++hours) {
        past << "log" + base.addSecs(-hours * 3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
        createFile(path + past.last());
    }
    m_filenames << future << past;

    setTestingCurrentDateTime(now);
    setOutputFile(path + "log.txt");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();
    stopLogging();

    QVERIFY2(QFile::exists(path + future), "the leftover dated in the future was removed");
    const int keepNum = maxFileNum - 1;
    for (int i = 0; i < past.size(); ++i) {
        if (i < keepNum)
            QVERIFY2(QFile::exists(path + past[i]), qPrintable("a leftover of the newest maxFileNum - 1 was removed: " + past[i]));
        else
            QVERIFY2(!QFile::exists(path + past[i]), qPrintable("an old leftover was not removed: " + past[i]));
    }
    int warnings = 0;
    for (const LogMessage &lm : m_logMessageList) {
        if (lm.message().contains(future)) {
            QVERIFY2(lm.message().contains("in the future"), qPrintable("unexpected line: " + lm.message()));
            QCOMPARE(static_cast<int>(lm.level()), static_cast<int>(UNQL::LOG_WARNING));
            ++warnings;
        }
    }
    QCOMPARE(warnings, 1);
}

void
FileWriterRotations::testLeftoversJoinRotation_data()
{
    QTest::addColumn<int>("compressionAlg");
    QTest::newRow("plain") << 0;
    QTest::newRow("gzip") << 1;
}


//the files of this base name in i_path, without the ones of i_skip
static QStringList filesOfBaseName(const QString &i_path, const QString &i_skip)
{
    QStringList files = QDir(i_path).entryList(QStringList() << "log-*", QDir::Files, QDir::Name);
    files.removeAll(i_skip);
    return files;
}


void
FileWriterRotations::testLeftoversJoinRotation()
{
    //the leftovers kept at start are the oldest files of the rotation of the new run: each new file removes the oldest
    //one, so there are never more than maxFileNum files. A leftover dated in the future stays out of it.
    QFETCH(int, compressionAlg);
    m_logMessageList.clear(); //the writer of the test is shared: drop the messages of the previous tests
    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 0;
    m_Config.rotationPolicy = UNQL::HigherNumbersNewer;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;
    m_Config.compressionAlgo = compressionAlg;

    QDateTime now = adjustDateTimeForFileSuffix(QDateTime::fromString("2021-03-19T10:00:00", Qt::ISODate));
    QVERIFY(now.isValid());
    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    const QString future = "log" + now.addDays(1).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    createFile(path + future);
    QStringList past; //newest first: 2, 3 and 4 hours old
    for (int hours = 2; hours <= 4; ++hours) {
        past << "log" + now.addSecs(-hours * 3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
        createFile(path + past.last());
    }

    overrideLastWrittenDateTime(now);
    setTestingCurrentDateTime(now);
    setOutputFile(path + "log.txt");
    //start: the 2 newest leftovers and the new file
    QVERIFY2(!QFile::exists(path + past[2]), "the oldest leftover was not removed at start");
    QCOMPARE(filesOfBaseName(path, future).size(), 3);

    //each rotation adds a file and removes the oldest one, a leftover first
    for (int hour = 1; hour <= 3; ++hour) {
        setTestingCurrentDateTime(now.addSecs(hour * 3600));
        rotateFileForTimePolicy();
        const QStringList files = filesOfBaseName(path, future);
        QVERIFY2(files.size() == 3, qPrintable(QString("after rotation %1: %2").arg(hour).arg(files.join(", "))));
    }
    QVERIFY2(!QFile::exists(path + past[0]) && !QFile::exists(path + past[1]), "a leftover outlived the rotation");
    QVERIFY2(QFile::exists(path + future), "the leftover dated in the future was removed");

    stopLogging();
    m_filenames << future << filesOfBaseName(path, future);
    m_Config.compressionAlgo = 0;
}

void
FileWriterRotations::testRemoveLeftoversTooRecentIsInfo()
{
    //a leftover that is too recent to be removed is reported with the INFO level, it is not a warning
    m_logMessageList.clear(); //the writer of the test is shared: drop the messages of the previous tests
    m_Config.maxFileNum = 1;
    m_Config.maxFileSize = 0;
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;

    QDateTime now = QDateTime::fromString("2021-03-19T10:30:00", Qt::ISODate);
    QVERIFY(now.isValid());

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    QString leftover = "log" + now.addSecs(-600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    createFile(path + leftover);
    m_filenames << leftover;

    setTestingCurrentDateTime(now);
    setOutputFile(path + "log.txt");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();

    QVERIFY(QFile::exists(path + leftover));
    int found = 0;
    for (const LogMessage &lm : m_logMessageList) {
        if (lm.message().contains("deemed too recent")) {
            ++found;
            QVERIFY(lm.message().contains(leftover));
            //LogMessage::message() prints the level through a name table that only UniqLogger fills: compare the level
            QCOMPARE(static_cast<int>(lm.level()), static_cast<int>(UNQL::LOG_INFO));
        }
    }
    QCOMPARE(found, 1);
    stopLogging();
}


void
FileWriterRotations::testRemoveLeftoversOrderOfNumberedFiles_data()
{
    QTest::addColumn<int>("policy");
    QTest::addColumn<QStringList>("kept");
    QTest::addColumn<QStringList>("removed");
    //same date, indexes none, 1, 2, 3 (written here as the part before ".txt")
    QTest::newRow("StrictRotation") << static_cast<int>(UNQL::StrictRotation)
                                    << (QStringList() << "" << "-1") << (QStringList() << "-2" << "-3");
    QTest::newRow("HigherNumbersNewer") << static_cast<int>(UNQL::HigherNumbersNewer)
                                        << (QStringList() << "-3" << "-2") << (QStringList() << "" << "-1");
}


void
FileWriterRotations::testRemoveLeftoversOrderOfNumberedFiles()
{
    QFETCH(int, policy);
    QFETCH(QStringList, kept);
    QFETCH(QStringList, removed);

    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 0;
    m_Config.rotationPolicy = static_cast<UNQL::FileRotationNamingPolicyType>(policy);
    m_Config.timeRotationPolicy = UNQL::HourlyRotation;

    QDateTime now = QDateTime::fromString("2021-03-19T04:30:00", Qt::ISODate);
    QVERIFY(now.isValid());
    QString datePart = "log" + adjustDateTimeForFileSuffix(now).addSecs(-3 * 3600).toString(DEF_UNQL_TIME_ROTATION_SUFFIX);

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    QStringList all = kept + removed;
    for (const QString &idx : all) {
        createFile(path + datePart + idx + ".txt");
        m_filenames << datePart + idx + ".txt";
    }

    setTestingCurrentDateTime(now);
    setOutputFile(path + "log.txt");
    m_filenames << QFileInfo(getCurrentLogFilename()).fileName();
    stopLogging();

    for (const QString &idx : kept)
        QVERIFY2(QFile::exists(path + datePart + idx + ".txt"), qPrintable("a newer leftover was removed: " + datePart + idx + ".txt"));
    for (const QString &idx : removed)
        QVERIFY2(!QFile::exists(path + datePart + idx + ".txt"), qPrintable("an older leftover was kept: " + datePart + idx + ".txt"));
}


void
FileWriterRotations::testConcurrentWritesRotateOnce()
{
    //Logger::flush() runs writeToDevice() on the calling thread, so threads that flush write and rotate at the same time.
    //Each rotation must happen once: no file renamed or compressed twice, no line lost.
    const int nthreads = 8;
    const int linesPerThread = 3000;
    m_Config.maxFileNum = 30; //no file is removed by the rotation
    m_Config.maxFileSize = 1;
    m_Config.rotationPolicy = UNQL::StrictRotation;
    m_Config.timeRotationPolicy = UNQL::NoTimeRotation;
    m_Config.compressionAlgo = 1;

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    setOutputFile(path + "race.txt");
#ifdef WIN32
    const qint64 terminator = 2;
#else
    const qint64 terminator = 1;
#endif

    std::atomic<bool> go(false);
    std::atomic<qint64> loggedBytes(0);
    std::vector<std::thread> threads;
    for (int t = 0; t < nthreads; ++t) {
        threads.emplace_back([this, &go, &loggedBytes, t, terminator]() {
            while (!go.load())
                std::this_thread::yield();
            for (int i = 0; i < linesPerThread; ++i) {
                LogMessage lm("race", UNQL::LOG_INFO, QString("thread %1 line %2 ").arg(t).arg(i) + QString(400, QChar('a' + (i % 26))),
                              LogMessage::getCurrentTstampString());
                loggedBytes += lm.message().toLatin1().size() + terminator;
                appendMessage(lm);
                writeToDevice(); //what Logger::flush() does
            }
        });
    }
    go = true;
    for (std::thread &t : threads)
        t.join();
    writeToDevice();
    QString current = getCurrentLogFilename();
    stopLogging();

    //strict rotation: race.txt and race-1.txt.gz .. race-N.txt.gz, no uncompressed rotated file
    QStringList files = QDir(path).entryList(QDir::Files, QDir::Name);
    QVERIFY2(QFile::exists(current), qPrintable("the current log file is missing: " + current));
    QStringList archives = files.filter(QRegularExpression("\\.gz$"));
    QVERIFY2(archives.size() >= 10, qPrintable("too few rotations: " + files.join(", ")));
    QVERIFY2(files.size() == archives.size() + 1, qPrintable("unexpected files: " + files.join(", ")));
    for (int i = 1; i <= archives.size(); ++i)
        QVERIFY2(files.contains(QString("race-%1.txt.gz").arg(i)), qPrintable(QString("race-%1.txt.gz missing: ").arg(i) + files.join(", ")));

    //every logged line is somewhere: the sizes in the gzip footers (ISIZE) plus the current file hold at least the bytes
    //logged (the writer adds its own messages)
    qint64 storedBytes = QFileInfo(current).size();
    for (const QString &a : archives) {
        QFile f(path + a);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.seek(f.size() - 4));
        const QByteArray isize = f.read(4);
        QCOMPARE(isize.size(), 4);
        storedBytes += quint32(quint8(isize[0])) | quint32(quint8(isize[1])) << 8 | quint32(quint8(isize[2])) << 16 | quint32(quint8(isize[3])) << 24;
    }
    QVERIFY2(storedBytes >= loggedBytes.load(), qPrintable(QString("lines lost: %1 bytes logged, %2 stored").arg(loggedBytes.load()).arg(storedBytes)));

    //the writer reports nothing wrong (its messages go to the current file)
    QFile f(current);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString content = QString::fromLatin1(f.readAll());
    for (const QString &bad : {QString("Error compressing"), QString("Error removing"), QString("Cannot "), QString("Could not")})
        QVERIFY2(!content.contains(bad), qPrintable("the writer reported: " + bad));
}


/*!
 * Compression is made to fail by a directory that has the name of the archive. After the failures the
 * uncompressed files must stay part of the rotation: none lost, none left behind beyond maxFileNum, no abort.
 */
void
FileWriterRotations::runCompressionFailure(int compressionAlg, UNQL::FileRotationNamingPolicyType policy, bool blockAllArchives)
{
    const int maxFiles = 4;
    const int rotations = 5;
    const bool strict = (policy == UNQL::StrictRotation);

    m_Config.maxFileNum = maxFiles;
    m_Config.maxFileSize = 1;
    m_Config.rotationPolicy = policy;
    m_Config.compressionAlgo = compressionAlg;

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";

    //names of the files that get compressed, the archive of each of them becomes a directory
    QStringList blocked;
    if (strict) {
        blocked << "log-1.txt";
    } else if (blockAllArchives) {
        blocked << "log.txt";
        for (int i = 1; i <= rotations + 1; i++)
            blocked << QString("log-%1.txt").arg(i);
    } else {
        blocked << "log-1.txt";
    }
    foreach (QString s, blocked) {
        QVERIFY(QDir().mkpath(path + getCompressedFilename(s, compressionAlg)));
    }

    setOutputFile(path + "log.txt");

    for (int gen = 0; gen <= rotations; gen++) {
        {
            QFile f(getCurrentLogFilename());
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Append));
            f.write(QString("generation-%1\n").arg(gen).toLatin1());
            f.close();
        }
        if (gen == rotations)
            break;

        if (strict)
            rotateFileForStrictRotation();
        else
            rotateFileForIncrementalNumbers();

        //after this rotation the generations gen, gen-1, ... gen-(maxFiles-2) are in the older files
        QStringList plainContent;
        int filesOnDisk = 0;
        QDir dir(path);
        foreach (QString name, dir.entryList(QDir::Files)) {
            filesOnDisk++;
            if (name.endsWith(".gz") || name.endsWith(".zip"))
                continue;
            QFile f(path + name);
            QVERIFY(f.open(QIODevice::ReadOnly));
            plainContent << QString::fromLatin1(f.readAll());
        }
        QString all = plainContent.join("");
        QString state = QString("after rotation %1: files %2").arg(gen + 1).arg(dir.entryList(QDir::Files).join(","));
        QVERIFY2(filesOnDisk <= maxFiles, qPrintable("too many files " + state));

        if (strict || blockAllArchives) {
            //every file is uncompressed so every line of the kept generations has to be readable
            for (int g = qMax(0, gen - (maxFiles - 2)); g <= gen; g++) {
                QVERIFY2(all.contains(QString("generation-%1\n").arg(g)),
                         qPrintable(QString("generation %1 lost, ").arg(g) + state));
            }
        }
    }
    stopLogging();

    //the archive directories are left by the test: the folder is removed by init() of the next test
    QVERIFY(QDir(path).removeRecursively());
    QVERIFY(QDir::current().mkdir(m_currentSubFolder));
}

void FileWriterRotations::testCompressionFailureStrictGzip()
{
    runCompressionFailure(1, UNQL::StrictRotation, true);
}

void FileWriterRotations::testCompressionFailureStrictZip()
{
    runCompressionFailure(2, UNQL::StrictRotation, true);
}

void FileWriterRotations::testCompressionFailureHigherNewerGzip()
{
    runCompressionFailure(1, UNQL::HigherNumbersNewer, true);
}

void FileWriterRotations::testCompressionFailureHigherNewerZip()
{
    runCompressionFailure(2, UNQL::HigherNumbersNewer, true);
}

void FileWriterRotations::testCompressionFailureHigherNewerOneArchiveGzip()
{
    runCompressionFailure(1, UNQL::HigherNumbersNewer, false);
}

void FileWriterRotations::testCompressionFailureHigherNewerOneArchiveZip()
{
    runCompressionFailure(2, UNQL::HigherNumbersNewer, false);
}




//TODO - check if there is a way to test renaming without exposing the last used file Q
void
FileWriterRotations::testRenameOldFiles()
{
    //QSKIP("skipping for now");

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    m_filenames << "log.txt"
                << "log-1.txt"
                << "log-2.txt"
                << "log-3.txt";

    //cleanup possible leftover from previous (failed tests)
    cleanupFiles(m_filenames);

    m_Config.maxFileNum = 3;
    m_Config.timeRotationPolicy = UNQL::NoTimeRotation;
    m_Config.compressionAlgo = 0; //TODO - test fail if we use compression because we are not considering it when creating test files

    setOutputFile(path + m_filenames[0]);
    overrideCurrentRotationNumber(1);
    qDebug() << "manually adding " << path + m_filenames[1] << " to last used files";
    m_lastUsedFilenames.append(path + m_filenames[1]);

    stopLogging();// we need to close current logging file cause in this test we call renameOldLogFilesForStrictRotation directly
    renameOldLogFilesForStrictRotation();
    QVERIFY(!QFile::exists(path + m_filenames[0]));
    QVERIFY(QFile::exists(path + m_filenames[1]));
    //end of first test (renaming log into log-1)

    cleanupFiles(m_filenames);

    //test now rotate 2 files
    setOutputFile(path + m_filenames[0]);
    createFile(path + m_filenames[1]);
    qDebug() << "manually inserting " << path + m_filenames[1] << " to beginning of last used files";
    m_lastUsedFilenames.push_front(path + m_filenames[1]);
    qDebug() << "manually inserting " << path + m_filenames[2] << " to beginning last used files";
    m_lastUsedFilenames.push_front(path + m_filenames[2]);
    overrideCurrentRotationNumber(2);
    stopLogging();// we need to close current logging file cause in this test we call renameOldLogFilesForStrictRotation directly
    renameOldLogFilesForStrictRotation();
    QVERIFY(!QFile::exists(path + m_filenames[0]));
    QVERIFY(QFile::exists(path + m_filenames[1]));
    QVERIFY(QFile::exists(path + m_filenames[2]));
    //end of second test (renaming log-1 into log-2, then log into log-1)

    cleanupFiles(m_filenames);

    //this test is similar to the above but tests also the removal of an existing file
    setOutputFile(path + m_filenames[0]);
    createFile(path + m_filenames[1]);
    createFile(path + m_filenames[2]);
    qDebug() << "manually inserting " << path + m_filenames[1] << " to beginning of last used files";
    m_lastUsedFilenames.push_front(path + m_filenames[1]);
    qDebug() << "manually inserting " << path + m_filenames[2] << " to beginning last used files";
    m_lastUsedFilenames.push_front(path + m_filenames[2]);
    overrideCurrentRotationNumber(2);
    stopLogging();// we need to close current logging file cause in this test we call renameOldLogFilesForStrictRotation directly
    renameOldLogFilesForStrictRotation();

    QVERIFY(!QFile::exists(path + m_filenames[0]));
    QVERIFY(QFile::exists(path + m_filenames[1]));
    QVERIFY(QFile::exists(path + m_filenames[2]));
}


/***********************************
 *  TESTS FOR  TIME ROTATION SIMPLE
 *  *********************************/

void FileWriterRotations::testRotateForTimePolicy(int compressionAlg, UNQL::FileRotationTimePolicyType timerotPolicy, QString initialdatetime)
{
    //QSKIP("adjusting code");
    int maxfiles = 4;
    QList<QDateTime> dtlist;

    QDateTime dt = QDateTime::fromString(initialdatetime, DEF_UNQL_TIME_ROTATION_FMT);
    QVERIFY(dt.isValid());

    //config
    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 0;
    m_Config.rotationPolicy = UNQL::HigherNumbersNewer;
    m_Config.timeRotationPolicy = timerotPolicy;
    m_Config.compressionAlgo = compressionAlg;
    m_Config.maxMinutes = 1;

    dt = adjustDateTimeForFileSuffix(dt);

    int rotation_seconds = 60;
    if (timerotPolicy == UNQL::HourlyRotation)
        rotation_seconds = 3600;
    if (timerotPolicy == UNQL::DailyRotation)
        rotation_seconds = 3600 * 24;

    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    for (int i=0; i<maxfiles; i++) {
        dtlist << dt.addSecs(i * rotation_seconds); //add one minute, hour or day
        QVERIFY(dtlist[i].isValid());
        m_filenames << "log" + dtlist[i].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    }

    cleanupFiles(m_filenames);

    qDebug() << dtlist;
    qDebug() << m_filenames;

    overrideLastWrittenDateTime(dtlist[0]);
    setTestingCurrentDateTime(dtlist[0]);
    setOutputFile(path + "log.txt");

    qDebug() << "checking existence of " << path + m_filenames[0];
    QVERIFY(QFileInfo::exists(path + m_filenames[0]));
    qDebug() << "Currlogfilename: " + getCurrentLogFilename()
             << " FileWithFullPath: " + getFileWithFullPath(m_filenames[0], path);
    QCOMPARE(getCurrentLogFilename(), getFileWithFullPath(m_filenames[0], path));


    setTestingCurrentDateTime(dtlist[1]);
    rotateFileForTimePolicy();
    qDebug() << "Examining if compressed file (with algorithm " << compressionAlg << ")"
             << path + getCompressedFilename(m_filenames[0], compressionAlg) << "exists...";
    QVERIFY(QFileInfo::exists(path + getCompressedFilename(m_filenames[0], compressionAlg)));
    qDebug() << "Examining if " << path + m_filenames[1] << "exists...";
    QVERIFY(QFileInfo::exists(path + m_filenames[1]));

    qDebug() << "Verifying if " << getFileWithFullPath(getCompressedFilename(m_filenames[2], compressionAlg), path) << "does not exists...";
    QVERIFY(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[2], compressionAlg), path)));
    QVERIFY(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[3], compressionAlg), path)));
    if (compressionAlg != 0) { //verify that uncompressed files are not there
        QVERIFY(!QFileInfo::exists(path + m_filenames[0]));
        qDebug() << "Examining that file " << getFileWithFullPath(getCompressedFilename(m_filenames[1], compressionAlg), path) << "DOES NOT exist";
        QVERIFY2(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[1], compressionAlg), path)),
                 qPrintable("unexpected file " + getFileWithFullPath(getCompressedFilename(m_filenames[1], compressionAlg), path)));
        QVERIFY(!QFileInfo::exists(path + m_filenames[2]));
        QVERIFY(!QFileInfo::exists(path + m_filenames[3]));
    }
    QCOMPARE(getCurrentLogFilename(), getFileWithFullPath(m_filenames[1], path));

    setTestingCurrentDateTime(dtlist[2]);
    rotateFileForTimePolicy();
    QVERIFY(QFileInfo::exists(path + getCompressedFilename(m_filenames[0], compressionAlg)));
    QVERIFY(QFileInfo::exists(path + getCompressedFilename(m_filenames[1], compressionAlg)));
    if (compressionAlg != 0) { //verify that uncompressed files are not there
        QVERIFY(!QFileInfo::exists(path + m_filenames[0]));
        QVERIFY(!QFileInfo::exists(path + m_filenames[1]));
        QVERIFY(!QFileInfo::exists(path + getCompressedFilename(m_filenames[2], compressionAlg)));
        QVERIFY(!QFileInfo::exists(path + m_filenames[3]));
    }
    QVERIFY(QFileInfo::exists(path + m_filenames[2]));
    QCOMPARE(getCurrentLogFilename(), getFileWithFullPath(m_filenames[2], path));


    setTestingCurrentDateTime(dtlist[3]);
    rotateFileForTimePolicy();
    QVERIFY(!QFileInfo::exists(path + getCompressedFilename(m_filenames[0], compressionAlg)));
    QVERIFY(QFileInfo::exists(path + getCompressedFilename(m_filenames[1], compressionAlg)));
    QVERIFY(QFileInfo::exists(path + getCompressedFilename(m_filenames[2], compressionAlg)));
    QVERIFY(QFileInfo::exists(path + m_filenames[3]));
    if (compressionAlg != 0) { //verify that uncompressed files are not there
        QVERIFY(!QFileInfo::exists(path + m_filenames[0]));
        QVERIFY(!QFileInfo::exists(path + m_filenames[1]));
        QVERIFY(!QFileInfo::exists(path + m_filenames[2]));
        QVERIFY(!QFileInfo::exists(path + getCompressedFilename(m_filenames[3], compressionAlg)));
    }
    QCOMPARE(getCurrentLogFilename(), getFileWithFullPath(m_filenames[3], path));

    foreach (QString s, m_filenames) {
        deleteFile(path + getCompressedFilename(s, compressionAlg));
    }
    stopLogging();
}


void FileWriterRotations::testRotateWithPerMinuteRotationGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithPerMinuteRotation(1);
}


void FileWriterRotations::testRotateWithPerMinuteRotationZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithPerMinuteRotation(2);
}


void FileWriterRotations::testRotateWithElapsedMinutesRotationGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithElapsedMinutesRotation(1);
}


void FileWriterRotations::testRotateWithElapsedMinutesRotationZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithElapsedMinutesRotation(2);
}


void FileWriterRotations::testRotateWithHourlyRotationGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithHourlyRotation(1);
}


void FileWriterRotations::testRotateWithHourlyRotationZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithHourlyRotation(2);
}

void FileWriterRotations::testRotateWithDailyRotationGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithDailyRotation(1);
}


void FileWriterRotations::testRotateWithDailyRotationZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithDailyRotation(2);
}


void FileWriterRotations::testRotateWithPerMinuteRotation(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicy(compressionAlg, UNQL::PerMinuteRotation, QDateTime::fromString("2021-03-16T23:00:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}


void FileWriterRotations::testRotateWithHourlyRotation(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicy(compressionAlg, UNQL::HourlyRotation, QDateTime::fromString("2021-03-16T23:15:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}


void FileWriterRotations::testRotateWithDailyRotation(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicy(compressionAlg, UNQL::DailyRotation, QDateTime::fromString("2021-03-16T21:42:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}


void FileWriterRotations::testRotateWithElapsedMinutesRotation(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicy(compressionAlg, UNQL::ElapsedMinutesRotation, QDateTime::fromString("2021-03-16T23:00:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}



/***************************************
 *  TESTS FOR TIME ROTATION INCREMENTAL
 *  *************************************/


void FileWriterRotations::testRotateWithPerMinuteRotationAndSizeHigherNewer(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicyAndSizeHigherNewer(compressionAlg, UNQL::PerMinuteRotation, QDateTime::fromString("2021-03-16T23:00:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}



void FileWriterRotations::testRotateWithHourlyRotationAndSizeHigherNewer(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicyAndSizeHigherNewer(compressionAlg, UNQL::HourlyRotation, QDateTime::fromString("2021-03-16T23:15:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}


void FileWriterRotations::testRotateWithDailyRotationAndSizeHigherNewer(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicyAndSizeHigherNewer(compressionAlg, UNQL::DailyRotation, QDateTime::fromString("2021-03-16T21:42:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}


void FileWriterRotations::testRotateWithElapsedMinutesRotationAndSizeHigherNewer(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicyAndSizeHigherNewer(compressionAlg, UNQL::ElapsedMinutesRotation, QDateTime::fromString("2021-03-16T23:00:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}


void FileWriterRotations::testRotateWithElapsedMinutesRotationAndSizeHigherNewerGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithElapsedMinutesRotationAndSizeHigherNewer(1);
}


void FileWriterRotations::testRotateWithElapsedMinutesRotationAndSizeHigherNewerZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithElapsedMinutesRotationAndSizeHigherNewer(2);
}


void FileWriterRotations::testRotateWithHourlyRotationAndSizeHigherNewerGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithHourlyRotationAndSizeHigherNewer(1);
}


void FileWriterRotations::testRotateWithHourlyRotationAndSizeHigherNewerZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithHourlyRotationAndSizeHigherNewer(2);
}

void FileWriterRotations::testRotateWithDailyRotationAndSizeHigherNewerGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithDailyRotationAndSizeHigherNewer(1);
}


void FileWriterRotations::testRotateWithDailyRotationAndSizeHigherNewerZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithDailyRotationAndSizeHigherNewer(2);
}


void FileWriterRotations::testRotateWithPerMinuteRotationAndSizeHigherNewerGzipCompressed()
{
    //QSKIP("");
    testRotateWithPerMinuteRotationAndSizeHigherNewer(1);
}


void FileWriterRotations::testRotateWithPerMinuteRotationAndSizeHigherNewerZipCompressed()
{
    //QSKIP("");
    testRotateWithPerMinuteRotationAndSizeHigherNewer(2);
}

void FileWriterRotations::testRotateForTimePolicyAndSizeHigherNewer(int compressionAlg, UNQL::FileRotationTimePolicyType timerotPolicy, QString initialdatetime)
{
    //QSKIP("adjusting code");

    QList<QDateTime> dtlist;

    QDateTime dt = QDateTime::fromString(initialdatetime, DEF_UNQL_TIME_ROTATION_FMT);
    QVERIFY(dt.isValid());

    //config
    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 1;
    m_Config.rotationPolicy = UNQL::HigherNumbersNewer;
    m_Config.timeRotationPolicy = timerotPolicy;
    m_Config.compressionAlgo = compressionAlg;
    m_Config.maxMinutes = 1;

    dt = adjustDateTimeForFileSuffix(dt);

    int rotation_seconds = 60;
    if (timerotPolicy == UNQL::HourlyRotation)
        rotation_seconds = 3600;
    if (timerotPolicy == UNQL::DailyRotation)
        rotation_seconds = 3600 * 24;


    // we will use 4 files that will be used for incremental size (first 3) and then we trigger the time rotation
    // so for minute-based rotation they would be like:
    //m_filenames: "log-2021-03-16T02:00:00.txt" << "log-2021-03-16T02:00:00-1.txt"
    //          << "log-2021-03-16T02:00:00-2.txt" << "log-2021-03-16T02:01:00.txt";

    //first add the first datetime
    dtlist << dt;
    //then add the second datetime (with time increment)
    dtlist << dt.addSecs(1 * rotation_seconds); //add one minute, hour or day
    QVERIFY(dtlist[1].isValid());

    //Add the filenames
    //first the basic one
    m_filenames << "log" + dtlist[0].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    //then the two rotated for size
    m_filenames << "log" + dtlist[0].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + "-1.txt";
    m_filenames << "log" + dtlist[0].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + "-2.txt";
    //finally the one rotated for time
    m_filenames << "log" + dtlist[1].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";


    cleanupFiles(m_filenames);

    qDebug() << dtlist;
    qDebug() << m_filenames;


    overrideLastWrittenDateTime(dt);
    setTestingCurrentDateTime(dt);



    qDebug() << "setting output file to " << getFileWithFullPath("log.txt", m_currentSubFolder);
    setOutputFile(getFileWithFullPath("log.txt", m_currentSubFolder));
    qDebug() << "checking existenxe of " << getFileWithFullPath(m_filenames[0], m_currentSubFolder);
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[0], m_currentSubFolder)));

    writeToFile(getFileWithFullPath(m_filenames[0], m_currentSubFolder), 2);
    rotateFilesIfNeeded(); //or rotateFileForIncrementalNumbers();
    qDebug() << "verify that exists " << getCompressedFilename(m_filenames[0], compressionAlg);
    QVERIFY(QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[0], compressionAlg), m_currentSubFolder)));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[1], m_currentSubFolder)));
    QVERIFY(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[2], compressionAlg), m_currentSubFolder)));
    QVERIFY(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[3], compressionAlg), m_currentSubFolder)));
    if (compressionAlg != 0) { //verify that uncompressed files are not there
            QVERIFY(!QFileInfo::exists(m_currentSubFolder+m_filenames[0]));
            QVERIFY(!QFileInfo::exists(m_currentSubFolder+m_filenames[2]));
            QVERIFY(!QFileInfo::exists(m_currentSubFolder+getCompressedFilename(m_filenames[1], compressionAlg)));
            QVERIFY(!QFileInfo::exists(m_currentSubFolder+m_filenames[3]));
    }
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[1], m_currentSubFolder));


    writeToFile(getFileWithFullPath(m_filenames[1], m_currentSubFolder), 2);
    rotateFilesIfNeeded(); //or rotateFileForIncrementalNumbers();
    QVERIFY(QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[0], compressionAlg), m_currentSubFolder)));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[1], compressionAlg), m_currentSubFolder)));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[2], m_currentSubFolder)));
    QVERIFY(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[3], compressionAlg), m_currentSubFolder)));
    if (compressionAlg != 0) { //verify that uncompressed files are not there
            QVERIFY(!QFileInfo::exists(getFileWithFullPath(m_filenames[0], m_currentSubFolder)));
            QVERIFY(!QFileInfo::exists(getFileWithFullPath(m_filenames[1], m_currentSubFolder)));
            QVERIFY(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[2], compressionAlg), m_currentSubFolder)));
            QVERIFY(!QFileInfo::exists(getFileWithFullPath(m_filenames[3], m_currentSubFolder)));
    }
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[2], m_currentSubFolder));


    setTestingCurrentDateTime(dtlist[1]);
    rotateFilesIfNeeded(); //or rotateFileForTimePolicy();
    QVERIFY(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[0], compressionAlg), m_currentSubFolder)));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[1], compressionAlg), m_currentSubFolder)));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[2], compressionAlg), m_currentSubFolder)));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[3], m_currentSubFolder)));
    if (compressionAlg != 0) { //verify that uncompressed files are not there
            QVERIFY(!QFileInfo::exists(getFileWithFullPath(m_filenames[0], m_currentSubFolder)));
            QVERIFY(!QFileInfo::exists(getFileWithFullPath(m_filenames[1], m_currentSubFolder)));
            QVERIFY(!QFileInfo::exists(getFileWithFullPath(getCompressedFilename(m_filenames[3], compressionAlg), m_currentSubFolder)));
            QVERIFY(!QFileInfo::exists(getFileWithFullPath(m_filenames[2], m_currentSubFolder)));
    }
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[3], m_currentSubFolder));

    //on windows we need to explicit stop logging to avoid failing to delete the last open file
    stopLogging();

    foreach (QString s, m_filenames) {
        deleteFile(getFileWithFullPath(getCompressedFilename(s, compressionAlg), m_currentSubFolder));

    }
}



/*********************************
 *  TEST TIME ROTATION STRICT
 *  ******************************/



void FileWriterRotations::testRotateForTimePolicyAndSizeStrict(int compressionAlg, UNQL::FileRotationTimePolicyType timerotPolicy, QString initialdatetime)
{
    //QSKIP("adjusting code");

    QList<QDateTime> dtlist;

    QDateTime dt = QDateTime::fromString(initialdatetime, DEF_UNQL_TIME_ROTATION_FMT);
    QVERIFY(dt.isValid());

    //config
    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 1;
    m_Config.rotationPolicy = UNQL::StrictRotation;
    m_Config.timeRotationPolicy = timerotPolicy;
    m_Config.compressionAlgo = compressionAlg;
    m_Config.maxMinutes = 1;

    dt = adjustDateTimeForFileSuffix(dt);

    int rotation_seconds = 60;
    if (timerotPolicy == UNQL::HourlyRotation)
        rotation_seconds = 3600;
    if (timerotPolicy == UNQL::DailyRotation)
        rotation_seconds = 3600 * 24;


    // we will use 5 files that will be used for incremental size (first 3) and then we trigger the time rotation
    // and again the size rotation so for minute-based rotation they would be like:
    /*    m_filenames << "log-2021-03-16T02:00:00.txt" << "log-2021-03-16T02:00:00-1.txt"
                  << "log-2021-03-16T02:00:00-2.txt" << "log-2021-03-16T02:01:00.txt"
                  << "log-2021-03-16T02:01:00-1.txt";*/

    //first add the first datetime
    dtlist << dt;
    //then add the second datetime (with time increment)
    dtlist << dt.addSecs(1 * rotation_seconds); //add one minute, hour or day
    QVERIFY(dtlist[1].isValid());

    //Add the filenames
    //first the basic one
    m_filenames << m_currentSubFolder + "/log" + dtlist[0].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    //then the two rotated for size
    m_filenames << m_currentSubFolder + "/log" + dtlist[0].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + "-1.txt";
    m_filenames << m_currentSubFolder + "/log" + dtlist[0].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + "-2.txt";
    //finally the one rotated for time
    m_filenames << m_currentSubFolder + "/log" + dtlist[1].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + ".txt";
    m_filenames << m_currentSubFolder + "/log" + dtlist[1].toString(DEF_UNQL_TIME_ROTATION_SUFFIX) + "-1.txt";


    cleanupFiles(m_filenames);

    qDebug() << dtlist;
    qDebug() << m_filenames;

    overrideLastWrittenDateTime(dt);
    setOutputFile(m_currentSubFolder + "/log.txt");

    QVERIFY(QFileInfo::exists(m_filenames[0]));

    writeToFile(m_filenames[0], 2);
    rotateFileForStrictRotation();
    QVERIFY(QFileInfo::exists(m_filenames[0]));
    QVERIFY(QFileInfo::exists(getCompressedFilename(m_filenames[1], compressionAlg)));
    QVERIFY(!QFileInfo::exists(m_filenames[2]));
    QVERIFY(!QFileInfo::exists(m_filenames[3]));
    QVERIFY(!QFileInfo::exists(m_filenames[4]));
    QVERIFY(getCurrentLogFilename() == m_filenames[0]);


    writeToFile(m_filenames[0], 2);
    rotateFileForStrictRotation();
    QVERIFY(QFileInfo::exists(m_filenames[0]));
    QVERIFY(QFileInfo::exists(getCompressedFilename(m_filenames[1], compressionAlg)));
    QVERIFY(QFileInfo::exists(getCompressedFilename(m_filenames[2], compressionAlg)));
    QVERIFY(!QFileInfo::exists(m_filenames[3]));
    QVERIFY(!QFileInfo::exists(m_filenames[4]));
    QVERIFY(getCurrentLogFilename() == m_filenames[0]);


    setTestingCurrentDateTime(dtlist[1]);
    rotateFileForTimePolicy();
    QVERIFY(QFileInfo::exists(getCompressedFilename(m_filenames[0], compressionAlg)));
    QVERIFY(QFileInfo::exists(getCompressedFilename(m_filenames[1], compressionAlg)));
    QVERIFY(!QFileInfo::exists(m_filenames[2]));
    QVERIFY(QFileInfo::exists(m_filenames[3]));
    QVERIFY(!QFileInfo::exists(m_filenames[4]));
    QVERIFY(getCurrentLogFilename() == m_filenames[3]);


    writeToFile(m_filenames[3], 2);
    rotateFileForStrictRotation();
    QVERIFY(QFileInfo::exists(getCompressedFilename(m_filenames[0], compressionAlg)));
    QVERIFY(QFileInfo::exists(m_filenames[3]));
    QVERIFY(QFileInfo::exists(getCompressedFilename(m_filenames[4], compressionAlg)));
    QVERIFY(!QFileInfo::exists(m_filenames[1]));
    QVERIFY(!QFileInfo::exists(m_filenames[2]));
    QVERIFY(getCurrentLogFilename() == m_filenames[3]);

    cleanupFiles(m_filenames);
    foreach(QString s, m_filenames) {
        deleteFile(getCompressedFilename(s, compressionAlg));
    }
}

void FileWriterRotations::testRotateWithPerMinuteRotationAndSizeStrict(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicyAndSizeHigherNewer(compressionAlg, UNQL::PerMinuteRotation, QDateTime::fromString("2021-03-16T23:00:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}

void FileWriterRotations::testRotateWithPerMinuteRotationAndSizeStrictGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithPerMinuteRotationAndSizeStrict(1);
}


void FileWriterRotations::testRotateWithPerMinuteRotationAndSizeStrictZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithPerMinuteRotationAndSizeStrict(2);
}


void FileWriterRotations::testRotateWithElapsedMinutesRotationAndSizeStrict(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicyAndSizeHigherNewer(compressionAlg, UNQL::ElapsedMinutesRotation, QDateTime::fromString("2021-03-16T23:00:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}

void FileWriterRotations::testRotateWithElapsedMinutesRotationAndSizeStrictGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithElapsedMinutesRotationAndSizeStrict(1);
}


void FileWriterRotations::testRotateWithElapsedMinutesRotationAndSizeStrictZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithElapsedMinutesRotationAndSizeStrict(2);
}


void FileWriterRotations::testRotateWithHourlyRotationAndSizeStrict(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicyAndSizeHigherNewer(compressionAlg, UNQL::HourlyRotation, QDateTime::fromString("2021-03-16T23:00:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}

void FileWriterRotations::testRotateWithHourlyRotationAndSizeStrictGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithHourlyRotationAndSizeStrict(1);
}


void FileWriterRotations::testRotateWithHourlyRotationAndSizeStrictZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithHourlyRotationAndSizeStrict(2);
}


void FileWriterRotations::testRotateWithDailyRotationAndSizeStrict(int compressionAlg)
{
    //QSKIP("Adjusting code");
    testRotateForTimePolicyAndSizeHigherNewer(compressionAlg, UNQL::DailyRotation, QDateTime::fromString("2021-03-16T23:00:12", Qt::ISODate).toString(DEF_UNQL_TIME_ROTATION_FMT));
}

void FileWriterRotations::testRotateWithDailyRotationAndSizeStrictGzipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithDailyRotationAndSizeStrict(1);
}


void FileWriterRotations::testRotateWithDailyRotationAndSizeStrictZipCompressed()
{
    //QSKIP("Adjusting code");
    testRotateWithDailyRotationAndSizeStrict(2);
}

/************************************
 * TESTS FOR SIZE BASED ROTATION
 * *********************************/

void FileWriterRotations::testRotateForIncrementalNumbers(int compressionAlgorithm)
{
    //QSKIP("adjusting code");

    //init
    QString path = QDir::currentPath() + QDir::separator() + m_currentSubFolder + "/";
    m_filenames << "log.txt"
                << "log-1.txt"
                << "log-2.txt"
                << "log-3.txt";

    //cleanup possible leftover from previous (failed tests)
    cleanupFiles(m_filenames);

    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 1;
    m_Config.rotationPolicy = UNQL::HigherNumbersNewer;
    m_Config.compressionAlgo = compressionAlgorithm;

    QString compressedExt = getCompressedExten(compressionAlgorithm);

    //create base file
    setOutputFile(path + m_filenames[0]);

    //write to log.txt more than allowed size and rotate
    writeToFile(path + m_filenames[0], 2);
    rotateFileForIncrementalNumbers();

    //verify we created the new file
    QVERIFY(QFileInfo::exists(path + m_filenames[0] + compressedExt));
    QVERIFY(QFileInfo::exists(path + m_filenames[1]));
    QVERIFY(!QFileInfo::exists(path + m_filenames[2]));
    QVERIFY(!QFileInfo::exists(path + m_filenames[3]));
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[1], path));


    //write to log-1 more than allowed size and rotate
    writeToFile(path + m_filenames[1], 2);
    rotateFileForIncrementalNumbers();
    QVERIFY(QFileInfo::exists(path + m_filenames[0] + compressedExt));
    QVERIFY(QFileInfo::exists(path + m_filenames[1] + compressedExt));
    QVERIFY(QFileInfo::exists(path + m_filenames[2]));
    QVERIFY(!QFileInfo::exists(path + m_filenames[3]));
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[2], path));


    //write to log-2 more than allowed size and rotate
    writeToFile(path + m_filenames[2], 2);
    rotateFileForIncrementalNumbers();

    QVERIFY(!QFileInfo::exists(path + m_filenames[0] + compressedExt));
    QVERIFY(QFileInfo::exists(path + m_filenames[1] + compressedExt));
    QVERIFY(QFileInfo::exists(path + m_filenames[2] + compressedExt));
    QVERIFY(QFileInfo::exists(path + m_filenames[3]));
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[3], path));

    if (!compressedExt.isEmpty()) {
        QStringList compressedFilenames;
        foreach (QString s, m_filenames) {
            compressedFilenames << (s + compressedExt);
        }
        cleanupFiles(compressedFilenames);
    }

    stopLogging();
}

void FileWriterRotations::testRotateForIncrementalNumbersGzipCompressed()
{
    testRotateForIncrementalNumbers(1);
}


void FileWriterRotations::testRotateForIncrementalNumbersZipCompressed()
{
    //QSKIP("");
    testRotateForIncrementalNumbers(2);
}

void FileWriterRotations::testRotateForStrictNumbers(int compressionAlgorithm)
{
    //QSKIP("adjusting code");

    m_filenames << "log.txt"
                << "log-1.txt"
                << "log-2.txt"
                << "log-3.txt";

    cleanupFiles(m_filenames);

    m_Config.maxFileNum = 3;
    m_Config.maxFileSize = 1;
    m_Config.rotationPolicy = UNQL::StrictRotation;
    m_Config.compressionAlgo = compressionAlgorithm;

    QString compressedExt = getCompressedExten(compressionAlgorithm);
    //in this test we use a subfolder

    //create base file
    setOutputFile(getFileWithFullPath(m_filenames[0], m_currentSubFolder));

    //write to log.txt more than allowed size and rotate
    writeToFile(getFileWithFullPath(m_filenames[0], m_currentSubFolder), 2);
    rotateFileForStrictRotation();

    //verify we created the new file
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[0], m_currentSubFolder)));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[1], m_currentSubFolder) + compressedExt));
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[0], m_currentSubFolder));


    //write to log more than allowed size and rotate
    writeToFile(getFileWithFullPath(m_filenames[0], m_currentSubFolder), 2);
    rotateFileForStrictRotation();

    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[0], m_currentSubFolder)));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[1], m_currentSubFolder) + compressedExt));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[2], m_currentSubFolder) + compressedExt));
    QVERIFY(!QFileInfo::exists(getFileWithFullPath(m_filenames[3], m_currentSubFolder) + compressedExt));
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[0], m_currentSubFolder));


    //write to log more than allowed size and rotate
    writeToFile(getFileWithFullPath(m_filenames[0], m_currentSubFolder), 2);
    rotateFileForStrictRotation();

    QVERIFY(!QFileInfo::exists(getFileWithFullPath(m_filenames[3], m_currentSubFolder) + compressedExt));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[2], m_currentSubFolder) + compressedExt));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[1], m_currentSubFolder) + compressedExt));
    QVERIFY(QFileInfo::exists(getFileWithFullPath(m_filenames[0], m_currentSubFolder)));
    QVERIFY(getCurrentLogFilename() == getFileWithFullPath(m_filenames[0], m_currentSubFolder));

    if (!compressedExt.isEmpty()){
        QStringList filenamesCompressed;
        foreach (QString s, m_filenames) {
            filenamesCompressed << (s + compressedExt);
        }
        cleanupFiles(filenamesCompressed);
    }

    stopLogging();
}



void FileWriterRotations::testRotateForStrictNumbersGzipCompressed()
{
    testRotateForStrictNumbers(1);
}


void FileWriterRotations::testRotateForStrictNumbersZipCompressed()
{
    //QSKIP("");
    testRotateForStrictNumbers(2);
}


//Leaves the test object active and closed, with an empty queue and the default configuration, even when a QVERIFY fails
#define DORMANT_TEST_GUARD() \
    struct StateGuard { \
        FileWriterRotations *w; \
        ~StateGuard() { \
            w->activateWriter(); \
            w->stopLogging(); \
            w->priv_stopLogTimer(); \
            { QMutexLocker ml(&w->mutex); w->m_logMessageList.clear(); } \
            w->m_Config = WriterConfig(); \
        } \
    } stateGuard = { this }


static QString readWholeFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}


void FileWriterRotations::testDormantWriterIsNotReopenedByTimerTick()
{
    DORMANT_TEST_GUARD();
    m_Config.writeIdleMark = true;
    const QString path = QDir::currentPath() + "/" + m_currentSubFolder + "/dormant.txt";
    setOutputFile(path);
    appendMessage(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "before", LogMessage::getCurrentTstampString()));
    writeToDevice();
    deactivateWriter();
    QVERIFY(!isLogFileOpen());
    const qint64 sizeWhenDormant = QFileInfo(path).size();

    //the timer tick that is still delivered after the deactivation
    priv_writeToDevice();
    QVERIFY2(!isLogFileOpen(), "a timer tick reopened the file of a dormant writer");
    QCOMPARE(QFileInfo(path).size(), sizeWhenDormant);

    activateWriter();
    appendMessage(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "after", LogMessage::getCurrentTstampString()));
    writeToDevice();
    const QString content = readWholeFile(path);
    QVERIFY(content.contains("before"));
    QVERIFY(content.contains("after"));
}


void FileWriterRotations::testFinalRotationMessagesWrittenBeforeDormant()
{
    DORMANT_TEST_GUARD();
    m_Config.rotationPolicy = UNQL::StrictRotation;
    m_Config.maxFileSize = 1;
    m_Config.maxFileNum = 3;
    m_Config.compressionAlgo = 0;
    const QString path = QDir::currentPath() + "/" + m_currentSubFolder + "/rot.txt";
    writeToFile(path, 2); //the file is opened in append mode: the first write rotates it
    setOutputFile(path);
    appendMessage(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "last", LogMessage::getCurrentTstampString()));
    deactivateWriter(); //its final write rotates: rot.txt -> rot-1.txt and a new rot.txt is opened

    QVERIFY(!isLogFileOpen());
    QVERIFY2(QFileInfo(QDir::currentPath() + "/" + m_currentSubFolder + "/rot-1.txt").isFile(), "the file was not rotated");
    QVERIFY(QFileInfo(path).isFile());
    QVERIFY2(readWholeFile(path).contains("Opened logfile"), "the messages of the rotation done by the last write were lost");

    //what flushAllWriters() and ~FileWriter do on a dormant writer
    const qint64 sizeWhenDormant = QFileInfo(path).size();
    writeToDevice();
    QVERIFY2(!isLogFileOpen(), "a flush reopened the file of a dormant writer");
    QCOMPARE(QFileInfo(path).size(), sizeWhenDormant);
}


void FileWriterRotations::testSetWriterConfigRunsOnWriterThread()
{
    WriterConfig cfgA;
    cfgA.writerFlushSecs = 5;
    WriterConfig cfgB;
    cfgB.writerFlushSecs = 7;
    QVERIFY(!cfgA.neededSanitizing());
    QVERIFY(!cfgB.neededSanitizing());
    QVERIFY(cfgA != cfgB);
    const QString folder = QDir::currentPath() + "/" + m_currentSubFolder + "/";

    //a writer on a running thread: the call waits until the writer thread applies the configuration
    {
        FileWriter *w = new FileWriter(cfgA);
        w->setOutputFile(folder + "thr.txt");
        QThread th;
        connect(&th, &QThread::finished, w, &QObject::deleteLater);
        w->moveToThread(&th);
        th.start();

        QSemaphore parked, gate;
        QMetaObject::invokeMethod(w, [&]() { parked.release(); gate.acquire(); }, Qt::QueuedConnection);
        parked.acquire();

        std::atomic<bool> returned(false);
        std::thread t([&]() { w->setWriterConfig(cfgB); returned = true; });
        QTest::qWait(300);
        const bool returnedWhileParked = returned.load();
        const bool stillA = (w->getWriterConfig() == cfgA);
        gate.release(); //let the writer thread go, whatever the checks below say
        t.join();
        th.quit();
        QVERIFY(th.wait(5000));
        QVERIFY2(!returnedWhileParked, "setWriterConfig returned although the writer thread was busy");
        QVERIFY(stillA);
        QVERIFY(returned.load());
        //the writer was deleted on its own thread when it finished: nothing to inspect, the config check follows in a fresh run
    }

    //the same, checking the configuration after the call
    {
        FileWriter *w = new FileWriter(cfgA);
        w->setOutputFile(folder + "thr2.txt");
        QThread th;
        connect(&th, &QThread::finished, w, &QObject::deleteLater);
        w->moveToThread(&th);
        th.start();
        w->setWriterConfig(cfgB);
        QVERIFY(w->getWriterConfig() == cfgB);
        th.quit();
        QVERIFY(th.wait(5000));
    }

    //a writer on the calling thread: no wait
    {
        FileWriter w(cfgA);
        w.setOutputFile(folder + "main.txt");
        w.setWriterConfig(cfgB);
        QVERIFY(w.getWriterConfig() == cfgB);
    }

    //a writer moved to a thread that was never started: no wait
    {
        QThread th;
        FileWriter *w = new FileWriter(cfgA);
        w->setOutputFile(folder + "idle.txt");
        w->moveToThread(&th);
        w->setWriterConfig(cfgB);
        QVERIFY(w->getWriterConfig() == cfgB);
        delete w;
    }
}



qint64 FileWriterRotations::writeBytesToLogFile(const QByteArray &i_data)
{
    if (m_failWrites)
        return -1;
    if (m_partialWriteBytes >= 0) {
        const int n = qMin(m_partialWriteBytes, int(i_data.size()));
        m_partialWriteBytes = -1;
        FileWriter::writeBytesToLogFile(i_data.left(n));
        return n;
    }
    return FileWriter::writeBytesToLogFile(i_data);
}


static QStringList fileLines(const QString &path)
{
    QStringList lines = readWholeFile(path).split('\n');
    for (QString &l : lines)
        if (l.endsWith('\r'))
            l.chop(1);
    return lines;
}

//the index of the first line that ends with i_text (the lines start with the time stamp and the logger name), -1 if none
static int lineIndex(const QStringList &i_lines, const QString &i_text)
{
    for (int i = 0; i < i_lines.size(); ++i)
        if (i_lines.at(i).endsWith(i_text))
            return i;
    return -1;
}

static int lineCount(const QStringList &i_lines, const QString &i_text)
{
    int n = 0;
    for (const QString &l : i_lines)
        if (l.endsWith(i_text))
            ++n;
    return n;
}

static LogMessage testMsg(const QString &i_text, UNQL::LogMessagePriorityType i_prio = UNQL::LOG_INFO)
{
    return LogMessage(DEF_UNQL_LOG_STR, i_prio, i_text, LogMessage::getCurrentTstampString());
}


void FileWriterRotations::testWriteFailureKeepsMessages()
{
    DORMANT_TEST_GUARD();
    const QString path = QDir::currentPath() + "/" + m_currentSubFolder + "/failing.txt";
    setOutputFile(path);
    appendMessage(testMsg("a"));
    writeToDevice();
    QVERIFY(lineIndex(fileLines(path), "a") >= 0);

    m_failWrites = true;
    appendMessage(testMsg("b"));
    appendMessage(testMsg("c"));
    writeToDevice();
    QStringList lines = fileLines(path);
    QVERIFY(lineIndex(lines, "b") < 0);
    QVERIFY(lineIndex(lines, "c") < 0);
    QVERIFY2(!isLogFileOpen(), "the file stays open after a failed write");

    m_failWrites = false;
    writeToDevice();
    appendMessage(testMsg("d"));
    writeToDevice(); //the lines about the failure and the recovery are queued after b and c
    lines = fileLines(path);
    QCOMPARE(lineCount(lines, "b"), 1);
    QCOMPARE(lineCount(lines, "c"), 1);
    QVERIFY(lineIndex(lines, "a") < lineIndex(lines, "b"));
    QVERIFY(lineIndex(lines, "b") < lineIndex(lines, "c"));
    const QString content = readWholeFile(path);
    QCOMPARE(content.count("Cannot write to logfile"), 1);
    QCOMPARE(content.count("Writing to logfile"), 1);
    QVERIFY(content.contains("again"));
}


void FileWriterRotations::testPartialWriteRewritesMessage()
{
    DORMANT_TEST_GUARD();
    const QString path = QDir::currentPath() + "/" + m_currentSubFolder + "/partial.txt";
    setOutputFile(path);
    appendMessage(testMsg("a"));
    writeToDevice();

    const LogMessage whole = testMsg("bbbb");
    const QString wholeText = whole.message();
    //the write ends inside the message, after "bb"
    m_partialWriteBytes = (wholeText + "\n").toUtf8().size() - 3;
    appendMessage(whole);
    appendMessage(testMsg("c"));
    writeToDevice();
    QVERIFY(!isLogFileOpen());
    QVERIFY(lineIndex(fileLines(path), "c") < 0);

    writeToDevice();
    appendMessage(testMsg("d"));
    writeToDevice();
    const QStringList lines = fileLines(path);
    //the part stays in the file, then the whole message follows on the same line
    const QString content = readWholeFile(path);
    QCOMPARE(content.count(wholeText), 1);
    QVERIFY(content.contains(wholeText.left(wholeText.size() - 2) + wholeText));
    QCOMPARE(lineCount(lines, "c"), 1);
    QCOMPARE(lineCount(lines, "a"), 1);
    QVERIFY(lineIndex(lines, "a") < lineIndex(lines, "bbbb"));
    QVERIFY(lineIndex(lines, "bbbb") < lineIndex(lines, "c"));
}


void FileWriterRotations::testRepeatedWriteFailuresReportOnce()
{
    DORMANT_TEST_GUARD();
    const QString path = QDir::currentPath() + "/" + m_currentSubFolder + "/repeat.txt";
    setOutputFile(path);
    appendMessage(testMsg("a"));
    writeToDevice();

    m_failWrites = true;
    appendMessage(testMsg("b"));
    for (int i = 0; i < 5; ++i)
        writeToDevice();
    m_failWrites = false;
    writeToDevice();
    appendMessage(testMsg("d"));
    writeToDevice();
    const QString content = readWholeFile(path);
    QCOMPARE(content.count("Cannot write to logfile"), 1);
    QCOMPARE(content.count("Opened logfile"), 1);
    QCOMPARE(content.count("Cannot open logfile"), 0);
    QCOMPARE(lineCount(fileLines(path), "b"), 1);
}


void FileWriterRotations::testQueueLimitWhileWriteFails()
{
    DORMANT_TEST_GUARD();
    const QString path = QDir::currentPath() + "/" + m_currentSubFolder + "/queuelimit.txt";
    setOutputFile(path);
    appendMessage(testMsg("start"));
    writeToDevice();

    setMaximumAllowedMessages(5);
    m_failWrites = true;
    for (int i = 0; i < 10; ++i)
        appendMessage(testMsg(QString("m%1").arg(i)));  //m0..m4 are dropped: the queue keeps m5..m9
    writeToDevice();                                    //fails; the writer queues its CRITICAL line (6 messages)
    appendMessage(testMsg("m10"));                      //the queue is full: m5 is dropped
    m_failWrites = false;
    writeToDevice();
    appendMessage(testMsg("end"));
    writeToDevice();                                    //writes the lines about the recovery and the full queue
    setMaximumAllowedMessages(WriterConfig().maxMessageNum);

    const QStringList lines = fileLines(path);
    for (int i = 0; i <= 5; ++i)
        QVERIFY2(lineIndex(lines, QString("m%1").arg(i)) < 0, qPrintable(QString("m%1 should have been dropped").arg(i)));
    for (int i = 6; i <= 10; ++i)
        QCOMPARE(lineCount(lines, QString("m%1").arg(i)), 1);
    QVERIFY(lineIndex(lines, "m6") < lineIndex(lines, "m10"));
    const QString content = readWholeFile(path);
    QCOMPARE(content.count("reached its limit of 5"), 1);
    QCOMPARE(content.count("Cannot write to logfile"), 1);
}


void FileWriterRotations::testUnlimitedQueueWhenMaxMessageNumIsZero()
{
    DORMANT_TEST_GUARD();
    const QString path = QDir::currentPath() + "/" + m_currentSubFolder + "/queueunlimited.txt";
    setOutputFile(path);
    appendMessage(testMsg("start"));
    writeToDevice();

    setMaximumAllowedMessages(0);
    m_failWrites = true;
    for (int i = 0; i < 20; ++i)
        appendMessage(testMsg(QString("u%1").arg(i, 2, 10, QChar('0'))));
    writeToDevice();
    m_failWrites = false;
    writeToDevice();
    setMaximumAllowedMessages(WriterConfig().maxMessageNum);

    const QStringList lines = fileLines(path);
    for (int i = 0; i < 20; ++i)
        QCOMPARE(lineCount(lines, QString("u%1").arg(i, 2, 10, QChar('0'))), 1);
    QCOMPARE(readWholeFile(path).count("reached its limit"), 0);
}


void FileWriterRotations::testOpenFailureReportsOnce()
{
    DORMANT_TEST_GUARD();
    const QString dir = QDir::currentPath() + "/" + m_currentSubFolder + "/missing";
    const QString path = dir + "/openfail.txt";
    setOutputFile(path); //the folder does not exist: the file cannot be opened
    QVERIFY(!isLogFileOpen());
    appendMessage(testMsg("a"));
    appendMessage(testMsg("b"));
    appendMessage(testMsg("c"));
    for (int i = 0; i < 5; ++i)
        writeToDevice(); //every flush tries to open the file again
    QVERIFY(!isLogFileOpen());
    int queuedReports = 0;
    {
        QMutexLocker ml(&mutex);
        const QList<LogMessage> &queued = m_logMessageList; //const: no detach (qAsConst is deprecated in Qt 6)
        for (const LogMessage &lm : queued)
            if (lm.message().contains("Cannot open logfile"))
                ++queuedReports;
    }
    QCOMPARE(queuedReports, 1);

    QVERIFY(QDir().mkpath(dir));
    writeToDevice();
    appendMessage(testMsg("d"));
    writeToDevice();
    const QStringList lines = fileLines(path);
    const QString content = readWholeFile(path);
    QCOMPARE(content.count("Cannot open logfile"), 1);
    QCOMPARE(content.count("Writing to logfile"), 1);
    for (const char *t : {"a", "b", "c", "d"})
        QCOMPARE(lineCount(lines, t), 1);
    QVERIFY(lineIndex(lines, "a") < lineIndex(lines, "b"));
    QVERIFY(lineIndex(lines, "b") < lineIndex(lines, "c"));
    QVERIFY(lineIndex(lines, "c") < lineIndex(lines, "d"));
}



QTEST_GUILESS_MAIN(FileWriterRotations)

// the pattern "moc_*" is for when Q_OBJECT macro in a .h file (and included by Makefile)
// if we have just the .cpp we would have a .moc file to include (FL)
//#include "tst_FileWriterRotations.moc"
