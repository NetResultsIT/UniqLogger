/********************************************************************************
 *   Copyright (C) 2010-2026 by Kalliope S.r.l. ( https://www.kalliope.com )    *
 *   Author(s):                                                                 *
 *              Francesco Lamonica      <f.lamonica@netresults.it>              *
 ********************************************************************************/

#include "FileWriter.h"

#include <algorithm>
#include <QStringList>
#include <QTime>
#include <QFileInfo>
#include <QDir>
#include <QQueue>
#include <QRegularExpression>
#include <QRegularExpressionMatch>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

#include "NrFileCompressor.h"
#include <TimeUtils.h>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#endif

/*
  Writes i_data at the current end of the log file and returns the number of bytes written, -1 on error.
  On Windows, Qt opens a file for QIODevice::Append with ordinary write access and moves to the end only once, when the
  file is opened: two FileWriters on the same file (two UniqLogger instances, or two processes) would then write at
  their own positions and overwrite each other's lines. On Linux and macOS Qt passes O_APPEND and every write goes to
  the end. So on Windows each write is passed to WriteFile with the end-of-file offset (0xFFFFFFFF in both offset
  fields), which Microsoft documents as "functionally equivalent to previously calling the CreateFile function to open
  hFile using FILE_APPEND_DATA access". The file itself keeps Qt's normal open: a handle opened with FILE_APPEND_DATA
  only is not recovered by Windows after the connection to a network share drops (every later write fails with
  ERROR_UNEXP_NET_ERR), while a handle with ordinary write access is reconnected and loses nothing.
  The data bypasses the QFile buffer: m_LogFile must not be written with QFile::write() as well.
  */
static qint64 appendToLogFile(QFile &io_file, const QByteArray &i_data)
{
#ifdef Q_OS_WIN
    const int fd = io_file.handle();
    if (fd == -1)
        return -1;
    const HANDLE h = reinterpret_cast<HANDLE>(_get_osfhandle(fd));
    if (h == INVALID_HANDLE_VALUE)
        return -1;
    OVERLAPPED ov = {};
    ov.Offset = 0xFFFFFFFF;
    ov.OffsetHigh = 0xFFFFFFFF;
    DWORD written = 0;
    if (!WriteFile(h, i_data.constData(), static_cast<DWORD>(i_data.size()), &written, &ov))
        return -1;
    return written;
#else
    return io_file.write(i_data);
#endif
}

/*!
  \brief Writes i_data at the end of the log file; returns the number of bytes written, -1 on error
  */
qint64 FileWriter::writeBytesToLogFile(const QByteArray &i_data)
{
    return appendToLogFile(m_LogFile, i_data);
}


/*!
  \brief tells whether the file we have open is no longer the file at its path, because another process removed or
  renamed it (an administrator, logrotate without copytruncate)
  \note a file truncated in place keeps its identity: it is not "replaced"
  */
bool FileWriter::logFileWasReplaced() const
{
#ifdef Q_OS_UNIX
    struct stat openStat;
    struct stat pathStat;
    if (::fstat(m_LogFile.handle(), &openStat) != 0)
        return false;
    if (::stat(QFile::encodeName(m_LogFile.fileName()).constData(), &pathStat) != 0)
        return true;
    return openStat.st_dev != pathStat.st_dev || openStat.st_ino != pathStat.st_ino;
#else
    //Qt opens the file without FILE_SHARE_DELETE: no other process can remove or rename it while it is open
    return false;
#endif
}


namespace {

//the end of a line in the log file
QString logLineTerminator()
{
#ifdef WIN32
    return QStringLiteral("\r\n");
#else
    return QStringLiteral("\n");
#endif
}

}


FileWriter::FileWriter(const WriterConfig &wc)
    : LogWriter(wc)
    , m_rotationCurFileNumber(0)
    , m_isDormant(false)
    , m_writeFailing(false)
    , m_queueReachedLimit(false)
    , m_hasOpenedFile(false)
{
    m_logfileBaseName = "uniqlogfile.txt";
    m_lastWrittenDateTime = QDateTime::currentDateTime();

    //sanity check for time rotation
    if (wc.timeRotationPolicy == UNQL::ElapsedMinutesRotation && wc.maxMinutes <= 0) {
        QString msg = "This FileWriter was configured for time-based rotation based on elapsed minutes but maxMinutes values was set to %1: rotation will NOT happen ";
        msg = msg.arg(m_Config.maxMinutes);
        LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_WARNING, msg, LogMessage::getCurrentTstampString());
        m_logMessageList.append(lm);
    }
}


/*!
  \brief In the class dtor we want to flush whatever we might have got that is not written
  */
FileWriter::~FileWriter()
{
    //on exit, write all we've got
    this->flush();
    m_LogFile.close();
    ULDBG << Q_FUNC_INFO << "Deleting filewriter on " << m_LogFile.fileName();
}


/*!
  \brief sets the maximum size (in Megabytes) allowed for a single log file
  \param filesize the max allowed file size
  \note thread safe; it waits for a write or a rotation in progress on the file
  */
void FileWriter::setLogfileMaxSize(int filesize)
{
    QMutexLocker writeLock(&m_writeMutex);
    QMutexLocker ml(&mutex);
    m_Config.maxFileSize = filesize;
}
 

/*!
  \brief sets the number of files to be used in log rotation
  \param maxfilenum is the number of files the logger should use before doing a rotation
  \note thread safe; it waits for a write or a rotation in progress on the file
 */
void FileWriter::setLogfileRotationRange(int maxfilenum)
{
    QMutexLocker writeLock(&m_writeMutex);
    QMutexLocker ml(&mutex);
    m_Config.maxFileNum = maxfilenum;
}


/*!
  \brief sets a new configuration, see LogWriter::setWriterConfig()
  \note the assignment holds m_writeMutex, then the writer's mutex: the rotation code reads the configuration under
        m_writeMutex only
  */
void FileWriter::setWriterConfig(const WriterConfig &wconf)
{
    if (thread() && thread()->isRunning() && QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, wconf]() {
            QMutexLocker writeLock(&m_writeMutex);
            QMutexLocker ml(&mutex);
            m_Config = wconf;
        }, Qt::BlockingQueuedConnection);
    }
    else {
        QMutexLocker writeLock(&m_writeMutex);
        QMutexLocker ml(&mutex);
        m_Config = wconf;
    }
}
 

/*!
 * \brief FileWriter::overrideCurrentRotationNumber Sets a new value for m_rotationCurFileNumber member
 * \param index the new value for m_rotationCurFileNumber
 * \warning this function should only be used for unit testing, using in production might stop correct uniqlogger behaviour
 */
void FileWriter::overrideCurrentRotationNumber(int index)
{ m_rotationCurFileNumber = index; }


/*!
 * \brief FileWriter::overrideLastWrittenDateTime Sets a new value for lastWrittenDateTime member
 * \param dt the new date time that should be used
 * \warning this function should only be used for unit testing, using in production might stop correct uniqlogger behaviour
 */
void FileWriter::overrideLastWrittenDateTime(QDateTime dt)
{ m_lastWrittenDateTime = dt; }


/*!
 * \brief FileWriter::overrideLastWrittenDateTime Sets a new value to be used as QDateTime::getCurrentDateTime()
 * \param dt the new date time that should be used as current DateTime
 * \warning this function *MUST* only be used for unit testing, using in production WILL stop correct uniqlogger behaviour
 */
void FileWriter::setTestingCurrentDateTime(QDateTime dt)
{ m_currentDateTimeUsedForTest = dt; }


/*!
 * \brief FileWriter::resetLastUsedFilenames clear the Queue containg the last used filenames
 * \warning this is a method to be used only during testing.
 */
void FileWriter::resetLastUsedFilenames()
{ m_lastUsedFilenames.clear(); }


/*!
 * \brief FileWriter::getCurrentDateTime a utility function that wraps QDateTime::currentDateTime and might override it for testing
 * \return current QDateTime
 */
QDateTime FileWriter::getCurrentDateTime() const
{
    if (m_currentDateTimeUsedForTest.isValid()) {
        ULDBG << "WARNING - using a user-set datetime: " << m_currentDateTimeUsedForTest;
        return m_currentDateTimeUsedForTest;
    }

    return QDateTime::currentDateTime();
}


/*!
 * \brief FileWriter::secsPassedSinceTimeRotationWasNeeded
 * \return the number of seconds passed since the last time-rotation was needed (or 0 if such time did not pass)
 */
int FileWriter::secsPassedSinceTimeRotationWasNeeded()
{
    int timePassed = 0;

    //use testing qdatetime if valid or the real now() if not.
    QDateTime now = getCurrentDateTime();

    if (
         (m_Config.timeRotationPolicy == UNQL::HourlyRotation
          && TimeUtils::hourTicked(m_lastWrittenDateTime, now))
       ||
         (m_Config.timeRotationPolicy == UNQL::DailyRotation
          && TimeUtils::dayTicked(m_lastWrittenDateTime, now))
       ||
         (m_Config.timeRotationPolicy == UNQL::PerMinuteRotation
          && TimeUtils::minuteTicked(m_lastWrittenDateTime, now))
       ||
         (m_Config.timeRotationPolicy == UNQL::ElapsedMinutesRotation
          && m_Config.maxMinutes > 0
          && m_lastWrittenDateTime.secsTo(now) >= 60 * m_Config.maxMinutes)
       )
    {
        timePassed = m_lastWrittenDateTime.secsTo(now);
    }

    return timePassed;
}


/*!
 * \brief FileWriter::calculateLogFilePattern calculates the pattern (i.e. the logfilename with a placeholder for file numbering) for the logfile
 * \param i_filename the log basefilename that will be analyzed to split into basic info and fill the LogFileInfo
 * \return LogFileInfo class containing data about the current log file
 */
LogFileInfo FileWriter::calculateLogFilePattern(const QString &i_filename)
{
    QString fullfilename = QDir::fromNativeSeparators(i_filename);
    QString filename = fullfilename.split("/").takeLast();

    LogFileInfo lfi;

    if (fullfilename.lastIndexOf("/") >= 0) {
        lfi.path = fullfilename.left(fullfilename.lastIndexOf("/")) + "/";
    } else {
        lfi.path = QDir::currentPath() + "/";
    }

    //find how many dots are there within logfile name
    QStringList sl = filename.split(".");
    //qDebug() << filename << sl;

    if (sl.count() == 1) //no dots e.g. Mylog
    {
        lfi.basename = filename;
    }
    else // one or more than one dot e.g. log.txt or a.long.name.with.dots.log
         // eveything before last dot is considered filename the last part the extension
    {
        lfi.extension = sl.takeLast();
        lfi.basename = sl.join(".");
    }

    // Calculate the logfile pattern using %1 for the file index and a *prepended* %2 in case
    // we're using a time-based rotation
    lfi.pattern = "%1";
    if (m_Config.timeRotationPolicy != UNQL::NoTimeRotation)
        lfi.pattern.prepend("%2");

    return lfi;
}


/*!
 * \brief FileWriter::calculatePreviousLogFileName is simply a wrapper around calculateLogFileNameForIndex()
 * \param index the rotation index of the logfile we want to calculate the name of
 * \return the complete logfile name
 */
QString
FileWriter::calculatePreviousLogFileName(int index)
{
    Q_ASSERT(index>=0);
    ULDBG << "Calculating previous log filename for index " << index;

    QString tempfilename;

    tempfilename = calculateLogFileNameForIndex(index);

    ULDBG << "calculated old log filename: " << tempfilename;
    return tempfilename;
}


QDateTime
FileWriter::adjustDateTimeForFileSuffix(QDateTime dt)
{
    QTime t = dt.time();
    switch (m_Config.timeRotationPolicy) {
    case UNQL::DailyRotation:
        t.setHMS(0, 0, 0);
        break;
    case UNQL::HourlyRotation:
        t.setHMS(t.hour(), 0, 0);
        break;
    case UNQL::PerMinuteRotation:
        t.setHMS(t.hour(), t.minute(), 0);
        break;
    default:
        //we do nothing for NoRotation or ElapsedMinutesRotation
        break;
    }

    if (m_Config.timeRotationPolicy != UNQL::ElapsedMinutesRotation) {
        dt.setTime(t);
    }
    return dt;
}

/*!
 * \brief FileWriter::calculateLogFileNameForIndex calculate the full name of the log file
 * \param index the rotation index used o calculate the new filename
 * \return a string containing the desired logfilename
 * This method will return the complete logfile name including its rotation index and time suffix
 * i.e.
 */
QString
FileWriter::calculateLogFileNameForIndex(int index)
{
    QString patt;
    if (index == 0) {
        if (m_Config.timeRotationPolicy != UNQL::NoTimeRotation) {
            // If we have a time rotation we have a pattern like %2%1 so the first argument
            // will be placed after the second one. See calculateLogFilePattern()
            patt = m_LogfileInfo.pattern.arg("").arg(m_lastWrittenDateTime.toString(DEF_UNQL_TIME_ROTATION_SUFFIX));
        }
    }
    else {
        if (m_Config.timeRotationPolicy != UNQL::NoTimeRotation) {
            // If we have a time rotation we have a pattern like %2%1 so the first argument
            // will be placed after the second one. See calculateLogFilePattern()
            patt = m_LogfileInfo.pattern.arg("-" + QString::number(index)).arg(m_lastWrittenDateTime.toString(DEF_UNQL_TIME_ROTATION_SUFFIX));
        } else {
            patt = m_LogfileInfo.pattern.arg("-" + QString::number(index));
        }
    }

    //bool separatorPresent = (m_LogfileInfo.path.endsWith(QDir::separator()) || m_LogfileInfo.basename.startsWith(QDir::separator()));
    bool separatorPresent = (m_LogfileInfo.path.endsWith("/") || m_LogfileInfo.basename.startsWith("/")); // win separators were replaced to unix ones
    QString extensionSuffix;
    if (!m_LogfileInfo.extension.isEmpty()) {
        extensionSuffix = "." + m_LogfileInfo.extension;
    }

    return QString(m_LogfileInfo.path + (separatorPresent ? QString("") : "/") + m_LogfileInfo.basename + patt + extensionSuffix);
}


/*!
  \brief calculates the log file that is going to be used for the logging the next messages
  This will return the log file name with all its full path to be used for logging
  \note In StrictRotation mode, m_rotationCurFileNumber tracks the highest rotated archive
        index (1..maxFileNum-1), whereas the active log file is always index 0.
        In HigherNumbersNewer mode, m_rotationCurFileNumber is the active file index.
  */
QString
FileWriter::calculateNextLogFileName()
{
    if (m_Config.rotationPolicy == UNQL::StrictRotation) {
        return calculateLogFileNameForIndex(0);
    }
    return calculateLogFileNameForIndex(m_rotationCurFileNumber);
}



/*!
  \brief this method changes the logfile that is used for the log file
  \param i_filename the new file to be used
  This method is used during log rotation and the filename cannot change extension or path
  \note m_writeMutex must be held by the caller (the public entry points take it)
  */
void
FileWriter::changeOutputFile(const QString &i_filename)
{
    QMutexLocker ml(&mutex);
    ULDBG << "Setting new log file: " << i_filename;
    if (m_LogFile.isOpen()) //we were already logging to a file so we close it
    {
        ULDBG << "closing logfile already opened: " << m_LogFile.fileName();
        LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, QString("Closing previously opened logfile ").append(getCurrentLogFilename()) , LogMessage::getCurrentTstampString());
        m_logMessageList.append(lm);
        m_LogFile.flush();
        m_LogFile.close();
    }

    m_LogFile.setFileName(i_filename);
    ULDBG << "Opening new logfile " << i_filename;
    //unbuffered, so that write() returns the real result (see priv_writeLocked())
    m_LogFile.open( QIODevice::WriteOnly | QIODevice::Append | QIODevice::Unbuffered );
    if (!m_LogFile.isOpen()) //we were already logging to a file
    {
        ULDBG << "ERROR - Cannot open new logfile " << i_filename;
        //every flush retries the open: the failure is reported once, and the first complete write reports the recovery
        //(see priv_writeLocked()); otherwise each retry would queue this line again, above WriterConfig::maxMessageNum
        if (!m_writeFailing) {
            m_writeFailing = true;
            LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_CRITICAL, "Cannot open logfile " + i_filename + " for writing", LogMessage::getCurrentTstampString());
            m_logMessageList.append(lm);
        }
        m_LogFile.close();
        //TODO - the fallback case is not very clear, we try to log on the default file...
    }
    else
    {
        //the first file of this writer already holds text (an earlier run, maybe ended by a crash): a newline (it ends a
        //last line cut by a crash) and a separator line mark where the messages of this run start
        if (!m_hasOpenedFile && m_LogFile.size() > 0) {
            const QByteArray separator = (logLineTerminator() + QString(80, QChar('=')) + logLineTerminator()).toUtf8();
            if (writeBytesToLogFile(separator) != separator.size()) {
                ULDBG << "could not write the separator into " << i_filename;
            }
        }
        if (!m_writeFailing) {
            LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "Opened logfile " + i_filename + " for writing", LogMessage::getCurrentTstampString());
            m_logMessageList.append(lm);
        }
        m_hasOpenedFile = true;
    }


    if (!m_lastUsedFilenames.contains(i_filename)) {
        m_lastUsedFilenames.enqueue(i_filename);
        ULDBG << "appended newest logfile " << i_filename << " to last used filenames that now is " << m_lastUsedFilenames ;
    }
    else {
        ULDBG << m_lastUsedFilenames << " already contains " << i_filename;
    }
}


/*!
 * \brief FileWriter::getCurrentLogFilename
 * \return the name of the file we're currently logging on
 */
QString FileWriter::getCurrentLogFilename() const
{ return m_LogFile.fileName(); }


/*!
  \brief sets the base name that will be used for the log files
  \param i_Filename the basename of the log files
  */
void
FileWriter::setOutputFile(const QString& i_Filename)
{
    QMutexLocker writeLock(&m_writeMutex);
    m_logfileBaseName = i_Filename;
    m_rotationCurFileNumber = 0;

    m_LogfileInfo = calculateLogFilePattern(m_logfileBaseName);
    ULDBG << "Calculated logfileinfo: path=" << m_LogfileInfo.path << " - basename=" << m_LogfileInfo.basename;
    QString fname = calculateNextLogFileName();
    ULDBG << "Calculated filename: " << fname;
    changeOutputFile(fname);

    //look for possible leftovers
    removeLeftoversFromPreviousRun();
}
 

/*!
  \brief writes the messages in the queue on the current log file, then rotates the files if needed
  \note it runs on the writer thread (timer) and on every thread that calls flush(): one call at a time, so that a rotation
  is done once and no thread writes while another renames or compresses the files. It does nothing when the writer is
  dormant (see deactivateWriter()): the file stays closed and the messages stay queued until activateWriter().
  */
void
FileWriter::writeToDevice()
{
    QMutexLocker writeLock(&m_writeMutex);
    if (m_isDormant) {
        ULDBG << "Not writing since the filewriter is dormant";
        return;
    }
    priv_writeLocked();
}


/*!
  \brief writes the queued messages and rotates the files if needed; m_writeMutex must be held by the caller
  */
void
FileWriter::priv_writeLocked()
{
    ULDBG << "Writing to file " << m_LogFile.fileName();
    int writtenbytes = 0;

    mutex.lock();
    if (m_logMessageList.isEmpty()) {
        mutex.unlock();
        return;
    }
    mutex.unlock();

    if (!m_LogFile.isOpen()) {
        ULDBG << "Stream to file is not open";
        // Reopen the active log file via changeOutputFile(calculateNextLogFileName())
        // instead of setOutputFile(m_LogFile.fileName()), because setOutputFile() would
        // overwrite m_logfileBaseName with an already-rotated filename, reset
        // m_rotationCurFileNumber to 0, and re-run removeLeftoversFromPreviousRun().
        changeOutputFile(calculateNextLogFileName());
    }


    //the file was removed or renamed by another process (Linux, macOS): our handle points to a file nobody reads
    if (m_LogFile.isOpen() && logFileWasReplaced()) {
        const QString name = m_LogFile.fileName();
        {
            QMutexLocker ml(&mutex);
            m_logMessageList.append(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "Log file " + name + " was removed or replaced: opening it again", LogMessage::getCurrentTstampString()));
        }
        m_LogFile.close();
        changeOutputFile(calculateNextLogFileName());
    }

    bool writeFailed = false;
    mutex.lock();
    //a full queue (WriterConfig::maxMessageNum) means appendMessage() drops the oldest messages: reported in the log
    //after the next complete write, once per series
    if (m_Config.maxMessageNum > 0 && m_logMessageList.count() >= m_Config.maxMessageNum)
        m_queueReachedLimit = true;

    if (m_LogFile.isOpen()) //it could not be opened (see changeOutputFile()): the messages stay queued
    {
        const QString terminator = logLineTerminator();
        //one batch with every queued message, and where each message ends in it: one write keeps the batch contiguous
        //when two writers share the file
        QByteArray batch;
        QList<qsizetype> endOffsets;
        const QList<LogMessage> &queued = m_logMessageList; // const: no detach (std::as_const needs C++17, not set for Qt 5)
        for (const LogMessage &lm : queued) {
            batch.append((lm.message() + terminator).toUtf8());
            endOffsets.append(batch.size());
        }
        const qint64 written = writeBytesToLogFile(batch);
        if (written == batch.size()) {
            m_logMessageList.clear();
            if (m_writeFailing) {
                m_writeFailing = false;
                m_logMessageList.append(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "Writing to logfile " + m_LogFile.fileName() + " again", LogMessage::getCurrentTstampString()));
            }
            if (m_queueReachedLimit) {
                m_queueReachedLimit = false;
                m_logMessageList.append(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_WARNING,
                    QString("The queue of messages to write reached its limit of %1 (WriterConfig::maxMessageNum): "
                            "when it is full, the oldest messages are dropped").arg(m_Config.maxMessageNum),
                    LogMessage::getCurrentTstampString()));
            }
            writtenbytes = int(written);
        }
        else {
            //the messages written whole leave the queue, the others stay in order; a message written in part is written
            //again whole when the file can be written again (its first part stays in the file)
            const qint64 ok = qMax<qint64>(written, 0);
            int done = 0;
            while (done < endOffsets.size() && endOffsets.at(done) <= ok)
                ++done;
            m_logMessageList.erase(m_logMessageList.begin(), m_logMessageList.begin() + done);
            writtenbytes = int(ok);
            writeFailed = true;
            const QString name = m_LogFile.fileName();
            if (!m_writeFailing) {
                m_writeFailing = true;
                QString reason = m_LogFile.errorString();
                if (reason.isEmpty() || m_LogFile.error() == QFileDevice::NoError)
                    reason = "write failed";
                m_logMessageList.append(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_CRITICAL, "Cannot write to logfile " + name + ": " + reason + "; messages are kept and written when the file can be written again", LogMessage::getCurrentTstampString()));
            }
            //the next call reopens the file
            m_LogFile.close();
        }
    }
    if (!writeFailed)
        m_LogFile.flush();
    mutex.unlock();

    ULDBG << "wrote " << writtenbytes << " on " << m_LogFile.fileName();

    if (writeFailed)
        return; //no rotation after a failed write: the file is closed and the messages are queued

    rotateFilesIfNeeded();
}


/*!
 * \brief FileWriter::isCompressionActive
 * \return a boolean indicating whether we should compress old log files
 */
bool FileWriter::isCompressionActive() const
{
    if ( ( m_Config.compressionAlgo > 0 ) && ( m_Config.maxFileNum > 1) )
        return true;

    return false;
}


/*!
 * \brief FileWriter::rotationSecondsForTimePolicy utility function that return the amount of seconds that surely trigger a time rotation for the specified policy
 * \param timerotPolicy
 * \return the amount of seconds that should have elapsed to certainly trigger a time-rotation
 */
int FileWriter::rotationSecondsForTimePolicy(UNQL::FileRotationTimePolicyType timerotPolicy)
{
    int rotation_seconds = 60;
    if (timerotPolicy == UNQL::HourlyRotation)
        rotation_seconds = 3600;
    if (timerotPolicy == UNQL::DailyRotation)
        rotation_seconds = 3600 * 24;
    if (timerotPolicy == UNQL::NoTimeRotation)
        rotation_seconds = 0;
    return rotation_seconds;
}


namespace {

//a leftover found in the log folder, with what is needed to sort it by age
struct LeftoverFile
{
    QString name;
    QDateTime date;
    int index; //the numbering index of the name, 0 when there is none
};

}


/*!
 * \brief FileWriter::removeLeftoversFromPreviousRun
 * If the application using UniqLogger stops / crashes for any reason and then is restarted there might
 * be leftover logfiles from previous runs if we're using time-based rotation i.e. log-SOMEDAY_IN_THE_PAST.txt
 * So we look for those files (comparing against current configuration) and see if enough time has passed to remove
 * them
 * Leftovers compressed by a previous run are found as well (gzip keeps the name, zip replaces the ':' of the time with '_'
 * on Linux and macOS). The whole file name must match: the base name and the extension of the logfile literally, then
 * nothing but the extension of a compressed file.
 * The rotation keeps maxFileNum files, so the leftovers are kept to that number: with maxFileNum 0 (keep every file)
 * no leftover is removed. Otherwise the leftovers are sorted from the newest to the oldest (by the date of the name,
 * then by the numbering index: with StrictRotation the lower index is the newer, with HigherNumbersNewer the higher),
 * the newest maxFileNum - 1 are kept (the current file is the remaining one) and each other leftover is removed when
 * it is older than one rotation period. A leftover that is too recent is kept and reported with the INFO level.
 * A leftover whose date is in the future (the clock went back since it was written) is kept, reported with the WARNING
 * level, and takes none of the maxFileNum - 1 places: its age is unknown. It is checked again at the next start.
 * \note the current log file is never a candidate. The leftovers that are kept (except the ones dated in the future)
 * become the oldest files of the rotation of this run (m_lastUsedFilenames, oldest first): each new file of the
 * rotation removes the oldest ones down to maxFileNum files.
 */
void FileWriter::removeLeftoversFromPreviousRun()
{
    //the removal of leftovers makes sense only for time rotation
    if (m_Config.timeRotationPolicy == UNQL::NoTimeRotation)
        return;

    //the rotation keeps every file: there is nothing to remove
    if (m_Config.maxFileNum == 0) {
        ULDBG << "maxFileNum is 0, leftovers from a possible previous run are kept";
        return;
    }

    ULDBG << "Removing leftovers from a possible previous run...";
    LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_INFO, "Removing leftovers from a possible previous run...", LogMessage::getCurrentTstampString());
    m_logMessageList.append(lm);

    QStringList filelist = QDir(m_LogfileInfo.path).entryList(QDir::Files);
    ULDBG << "Files found in logpath: " << filelist;

    //never touch the current logfile (entryList gives bare names, fileName() the full path)
    const QString currentName = QFileInfo(m_LogFile.fileName()).fileName();
    if (filelist.removeAll(currentName) > 0) {
        ULDBG << "the current logfile " << currentName << " is not a leftover";
    }

    //we try to match the default pattern for the logfiles that is different on windows and linux since we cannot use ":" on windows
    //Note: if the user has changed the default pattern this will not work (see
#ifdef WIN32
    QString re_string = "-(\\d{4}-\\d{2}-\\d{2}T\\d{2}_\\d{2}_\\d{2})(-\\d+){0,1}";
#else
    //zip archives have the ':' of the time replaced by '_' in their names (see NrFileCompressor::getCompressedFilename)
    QString re_string = "-(\\d{4}-\\d{2}-\\d{2}T\\d{2}[:_]\\d{2}[:_]\\d{2})(-\\d+){0,1}";
#endif
    //the whole name must match (another base name that ends with ours is not a leftover of this writer); the base name
    //and the extension are literal text, not part of the expression; a log file without extension has none
    QString ext_string = m_LogfileInfo.extension.isEmpty() ? QString() : "\\." + QRegularExpression::escape(m_LogfileInfo.extension);
    QRegularExpression re("^" + QRegularExpression::escape(m_LogfileInfo.basename) + re_string + ext_string + "(\\.gz|\\.zip)?$");
    //qDebug() << "RE string: " << re_string << re.pattern();
    //qDebug() << "RE isvalid: " << re.isValid();
    QString remove_msg = "Removing leftover logfile %1 since %2 secs passed and timerotation policy is %3 meaning we should rotate every %4 seconds.";
    QString leave_msg = "leftover file %1 is deemed too recent to be removed";
    QString future_msg = "leftover file %1 has a date in the future (now is %2): it is kept, the clock may have gone back";
    const QDateTime now = getCurrentDateTime();

    QList<LeftoverFile> leftovers;
    for (const QString &f : filelist) {
        QRegularExpressionMatch match = re.match(f);
        if (!match.hasMatch())
            continue;
        QString datestring = match.captured(1);
#ifndef WIN32
        datestring.replace('_', ':'); //the name of a zip archive
#endif
        LeftoverFile lf;
        lf.name = f;
        lf.date = QDateTime::fromString(datestring, DEF_UNQL_TIME_ROTATION_FMT);
        //the index has the form "-N": none (an empty capture) is 0
        lf.index = match.captured(2).mid(1).toInt();
        if (lf.date.isValid() && lf.date > now) {
            //its age is unknown: never removed, and not ranked with the others
            const QString futuremsg = future_msg.arg(lf.name, now.toString(DEF_UNQL_TIME_ROTATION_FMT));
            ULDBG << futuremsg;
            m_logMessageList.append(LogMessage(DEF_UNQL_LOG_STR, UNQL::LOG_WARNING, futuremsg, LogMessage::getCurrentTstampString()));
            continue;
        }
        leftovers.append(lf);
    }

    //newest first: by date, then by index (which one is the newer depends on the naming policy)
    const bool lowerIndexIsNewer = (m_Config.rotationPolicy == UNQL::StrictRotation);
    std::stable_sort(leftovers.begin(), leftovers.end(), [lowerIndexIsNewer](const LeftoverFile &a, const LeftoverFile &b) {
        if (a.date != b.date)
            return a.date > b.date;
        return lowerIndexIsNewer ? a.index < b.index : a.index > b.index;
    });

    //the rotation keeps maxFileNum files: the current one and the newest maxFileNum - 1 leftovers
    const int keepNum = m_Config.maxFileNum - 1;
    int position = 0;
    QStringList kept; //newest first
    for (const LeftoverFile &lf : leftovers) {
        if (position++ < keepNum) {
            ULDBG << "leftover file " << lf.name << " is within the files to keep";
            kept << m_LogfileInfo.path + "/" + lf.name;
            continue;
        }
        QString leftovermsg;
        UNQL::LogMessagePriorityType level = UNQL::LOG_WARNING;
        const qint64 seconds_between_dtimes = lf.date.secsTo(now); //not negative: the future ones are not in the list
        int should_rotate_every_n_secs = rotationSecondsForTimePolicy(m_Config.timeRotationPolicy);
        if (seconds_between_dtimes > should_rotate_every_n_secs) {
            QString filefullpath = m_LogfileInfo.path + "/" + lf.name;
            leftovermsg = remove_msg.arg(filefullpath).arg(seconds_between_dtimes).arg(m_Config.timeRotationPolicy).arg(should_rotate_every_n_secs);
            bool b = QFile::remove(filefullpath);
            if (!b) {
                ULDBG << "ERROR ERROR - Could not delete file " << lf.name;
                LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_WARNING, "Could not remove leftover file " + filefullpath, LogMessage::getCurrentTstampString());
                m_logMessageList.append(lm);
            }
        } else {
            leftovermsg = leave_msg.arg(lf.name);
            level = UNQL::LOG_INFO;
            kept << m_LogfileInfo.path + "/" + lf.name;
        }
        ULDBG << leftovermsg;
        LogMessage lm(DEF_UNQL_LOG_STR, level, leftovermsg, LogMessage::getCurrentTstampString());
        m_logMessageList.append(lm);
    }

    //the kept leftovers are the oldest files of this run's rotation: removeOldestFiles() removes them first, as new
    //files are created (the current file is already in the list, as its newest entry)
    for (const QString &f : kept) {
        if (!m_lastUsedFilenames.contains(f))
            m_lastUsedFilenames.prepend(f);
    }
    ULDBG << "last used filenames with the kept leftovers: " << m_lastUsedFilenames;
}


/*!
 * \brief FileWriter::removeOldestFile removes the files that should no longer be used for logging
 * This will scan the last used files queue and remove oldest files that exceed the maximum defined queue length
 * \note when compression is active the compressed file is removed; a file whose compression failed is still there
 * uncompressed and is removed as well
 */
void FileWriter::removeOldestFiles()
{
    ULDBG << "Checking whether there are some old logfiles to be removed";
    if (m_Config.maxFileNum == 0) {
        ULDBG << "There is no rotation, ignoring";
        return;
    }

    ULDBG << "Last used file names is currently: " << m_lastUsedFilenames;
    while (m_lastUsedFilenames.size() > m_Config.maxFileNum) {
        QString lastfile = m_lastUsedFilenames.dequeue();
        if (isCompressionActive()) {
            ULDBG << "Compression is active, adding compressed extension to " << lastfile;
            QString compressedfile = m_LogfileInfo.path + NrFileCompressor::getCompressedFilename(removeLogPath(lastfile), static_cast<NrFileCompressor::compressedFileFormatEnum>(m_Config.compressionAlgo));
            //if the compression of this file failed it is still there uncompressed and it must be removed as well
            if (compressedfile != lastfile && QFileInfo(lastfile).isFile() && QFileInfo(compressedfile).isFile()) {
                ULDBG << "both the compressed and the uncompressed file exist, removing the uncompressed one: " << lastfile;
                if (!QFile::remove(lastfile)) {
                    LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_WARNING, "Could not remove old logfile " + lastfile, LogMessage::getCurrentTstampString());
                    appendMessage(lm); // rotation runs without the writer mutex
                }
            }
            if (QFileInfo(compressedfile).isFile() || !QFileInfo(lastfile).isFile())
                lastfile = compressedfile;
        }
        if (QFile::exists(lastfile)) {
            ULDBG << "about to remove old logfile: " << lastfile;
            QFile f(lastfile);
            bool b = f.remove();
            if (!b) {
                ULDBG << "ERROR ERROR - Could not delete file " << lastfile << f.errorString();
                LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_WARNING, "Could not remove old logfile " + lastfile, LogMessage::getCurrentTstampString());
                appendMessage(lm); // rotation runs without the writer mutex
            }
        } else {
            ULDBG << lastfile << " does not seem to exist, cannot delete it ";
        }
    }

    ULDBG << "Last used file names is NOW: " << m_lastUsedFilenames;
}


/*!
 * \brief FileWriter::stopLogging Flushes and closes the active log file.
 * \note it does not make the writer dormant: a later write reopens the file (see deactivateWriter())
 */
void FileWriter::stopLogging()
{
    QMutexLocker writeLock(&m_writeMutex);
    priv_closeFile();
}

/*!
 * \brief FileWriter::priv_closeFile Flushes and closes the log file; m_writeMutex must be held by the caller
 */
void FileWriter::priv_closeFile()
{
    QMutexLocker ml(&mutex);
    //Close current logfile
    m_LogFile.flush();
    m_LogFile.close();
}

/*!
 * \brief FileWriter::activateWriter Re-activates a dormant FileWriter when a Logger is
 *        attached to it (refcount transitions from 1 to 2).
 *        Reopens the current active log file in append mode while preserving all rotation
 *        state (m_rotationCurFileNumber, m_lastUsedFilenames, m_lastWrittenDateTime) and
 *        restarts the periodic flush timer on the worker thread.
 */
void FileWriter::activateWriter()
{
    {
        QMutexLocker writeLock(&m_writeMutex);
        m_isDormant = false;
        if (!m_LogFile.isOpen()) {
            changeOutputFile(calculateNextLogFileName());
        }
    }
    LogWriter::activateWriter();
}

/*!
 * \brief FileWriter::deactivateWriter Puts the FileWriter into dormant state when its last
 *        attached Logger is removed/destroyed (refcount transitions from 2 to 1).
 *        Synchronously writes the queued messages (and those queued by a rotation done by these writes, up to
 *        three passes), closes the underlying QFile handle so no file descriptor stays open while idle and stops the
 *        periodic flush timer. The writer stays dormant, its file closed, until activateWriter(): a timer tick or a
 *        flush that arrives later does not reopen it.
 */
void FileWriter::deactivateWriter()
{
    {
        QMutexLocker writeLock(&m_writeMutex);
        compressMessages();
        for (int pass = 0; pass < 3; ++pass) {
            priv_writeLocked();
            //a rotation done by a write queues the "Closing/Opened logfile" messages: write them too
            QMutexLocker ml(&mutex);
            if (m_logMessageList.isEmpty())
                break;
        }
        priv_closeFile();
        m_isDormant = true;
    }
    QMetaObject::invokeMethod(this, "priv_stopLogTimer");
}

/*!
 * \brief FileWriter::removeLogPath removes (if present at the beginning) the logpath from the string passed as parameter
 * \param filefullpath the string to be modified
 * \return a modified string where the logparh specified in m_LogInfo if present at the beginning of the passed string is removed
 */
QString FileWriter::removeLogPath(const QString &filefullpath)
{
    QString s = filefullpath;
    if (s.startsWith(m_LogfileInfo.path))
        return s.replace(m_LogfileInfo.path, "");

    return s;
}


/*!
 * \brief FileWriter::renameOldLogFilesForStrictRotation
 * In case of strict rotation this method will rename all involved files accordingly
 * (i.e. log-2 -> log-3, log-1 -> log-2 and log -> log-1)
 * \note this will rename only files that have the same basename, so if we changed basename (i.e. we manualy changed the
 * logfile basename OR time rotation is involved) the previous file will not be renamed (as they should have their correct naming)
 * \note when compression is active a file is renamed with its compressed name if that file exists, else with its
 * uncompressed one (its compression failed). A file that is missing is reported in the writer messages and skipped.
 */
void FileWriter::renameOldLogFilesForStrictRotation()
{
    ULDBG << "last used files Q has " << m_lastUsedFilenames.size() << " elements to rename:" << m_lastUsedFilenames;

    //now we shall rename each file
    for (int i = m_rotationCurFileNumber; i > 0; i--)
    {
        //qDebug() << "Processing renaming cycle " << i ;
        QString olderfile = calculatePreviousLogFileName(i);
        QString newerfile = calculatePreviousLogFileName(i-1);

        // We do not calculate the compressed filenames when i==1 because i=0 is the base logfilename and we already compressed
        // from (i.e.) log.txt to log-1.txt.gz in rotateFileForStrictRotation()
        if ( isCompressionActive() && i != 1) {
            QString olderCompressed = m_LogfileInfo.path + NrFileCompressor::getCompressedFilename(removeLogPath(olderfile), static_cast<NrFileCompressor::compressedFileFormatEnum>(m_Config.compressionAlgo));
            QString newerCompressed = m_LogfileInfo.path + NrFileCompressor::getCompressedFilename(removeLogPath(newerfile), static_cast<NrFileCompressor::compressedFileFormatEnum>(m_Config.compressionAlgo));
            //a file whose compression failed is still there uncompressed: it keeps its name and takes its place in the rotation
            if (QFileInfo(newerCompressed).isFile()) {
                //the uncompressed older file, if any, is replaced as well
                if (QFileInfo(olderfile).isFile() && !QFile::remove(olderfile)) {
                    ULDBG << "error removing file: " << olderfile;
                }
                olderfile = olderCompressed;
                newerfile = newerCompressed;
            } else {
                //the compressed older file, if any, is replaced as well
                if (QFileInfo(olderCompressed).isFile() && !QFile::remove(olderCompressed)) {
                    ULDBG << "error removing file: " << olderCompressed;
                }
            }
        }
        else if ( isCompressionActive() ) {
            //i==1: log.txt becomes log-1.txt and is compressed afterwards, an old archive of that name must not outlive it
            QString olderCompressed = m_LogfileInfo.path + NrFileCompressor::getCompressedFilename(removeLogPath(olderfile), static_cast<NrFileCompressor::compressedFileFormatEnum>(m_Config.compressionAlgo));
            if (QFileInfo(olderCompressed).isFile() && !QFile::remove(olderCompressed)) {
                ULDBG << "error removing file: " << olderCompressed;
            }
        }

        ULDBG << "renaming " << newerfile << " into " << olderfile;
        QFile newer(newerfile);
        QFile older(olderfile);
        if (!QFileInfo(newerfile).isFile()) {
            ULDBG << "file " << newerfile << " does not exist, cannot rename it";
            LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_WARNING, "Cannot rotate logfile " + newerfile + ": it does not exist", LogMessage::getCurrentTstampString());
            appendMessage(lm); // rotation runs without the writer mutex
            continue;
        }
        if (older.exists()) {
            ULDBG << "target file " << olderfile << " exists, removing it before renaming";
            if (!older.remove()) {
                ULDBG << "error renaming file: " << older.errorString();
            }
        }

        bool b = newer.rename(olderfile);
        if (!b) {
            ULDBG << "error renaming file: " << newer.errorString();
            LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_WARNING, "Could not rotate logfile " + newerfile + " into " + olderfile + ": " + newer.errorString(), LogMessage::getCurrentTstampString());
            appendMessage(lm); // rotation runs without the writer mutex
        }
    }
    ULDBG << "finished renaming files";
    ULDBG << "last used files Q has AFTER renaming" << m_lastUsedFilenames.size() << " elements to rename:" << m_lastUsedFilenames;
}


/*!
 * \brief FileWriter::rotateFileForIncrementalNumbers
 * This will log into a file with a higher number, previous will be zipped (if enabled) and the oldest eventually deleted
 * i.e. log.txt will be deleted, log-1.txt will be zipped (if needed) and new messages will go into log-2.txt (newly created)
 */
void FileWriter::rotateFileForIncrementalNumbers()
{
    QString previousFile = m_LogFile.fileName();
    m_rotationCurFileNumber++;
    QString currFileName = calculateNextLogFileName();
    changeOutputFile( currFileName );

    if ( isCompressionActive() )
    {
        ULDBG << "Compressing " << previousFile << " for incrementalnumbers rotation";
        previousFile = compressIfNeeded( previousFile );
    }

    removeOldestFiles();
}


/*!
 * \brief FileWriter::rotateFileForStrictRotation will perform a logrotate-style of rotation
 * Rotate logfiles when we're logging always in the same set of files (i.e. log-1.txt -> log-2.txt and log.txt -> log-1.txt)
 * the file without suffix contains always the newest logs
 */
void FileWriter::rotateFileForStrictRotation()
{
    ULDBG << "Rotating files for STRICT rotation...";
    //Close current logfile (m_writeMutex is held by the write that rotates)
    priv_closeFile();

    //increment the rotation number and calculate the max rotation filename
    if (m_rotationCurFileNumber < m_Config.maxFileNum - 1) {
        //ULDBG << "Incrementing m_rotationCurFileNumber from " << m_rotationCurFileNumber << " to " << m_rotationCurFileNumber + 1;
        m_rotationCurFileNumber++;
    }

    QString renamedlogfile = calculatePreviousLogFileName(m_rotationCurFileNumber);
    //we insert the name the current file will be renamed to at the beginning of last used file Q to be rotated
    ULDBG << "INSERTING " << renamedlogfile << " to lastUsedFilenames";
    if (!m_lastUsedFilenames.contains(renamedlogfile)) {
        QString previousFile = calculatePreviousLogFileName(m_rotationCurFileNumber - 1);
        //ULDBG << "Calculating the file that contains log before this: " << previousFile;
        int pos = m_lastUsedFilenames.indexOf(previousFile);
        //ULDBG << "found " << m_LogFile.fileName() << " in " << m_lastUsedFilenames << " at pos " << pos;
        m_lastUsedFilenames.insert(pos, renamedlogfile);
    } else {
        ULDBG << "NOT INSERTING since it's already there";
    }
    //ULDBG << "now last Q is: " << m_lastUsedFilenames;

    //check if there are any file to remove
    removeOldestFiles();

    //now move the other files starting from the one b4 last
    renameOldLogFilesForStrictRotation(); /* loop to rename old rotated files */

    if ( isCompressionActive() )
    {
        //we always need to compress the first file (i.e. log-1.txt) after rotation of ex-current mainfile (i.e. log.txt)
        QString previousFile = calculatePreviousLogFileName(1);
        ULDBG << "Compressing " << previousFile << " after strict rotation...";
        compressIfNeeded( previousFile );
    }

    //Set the same logfile to restart logging.
    changeOutputFile( m_LogFile.fileName() );
}


/*!
 * \brief FileWriter::rotateFileForTimePolicy will rotate the log files following the selected time policy
 * If the user selected "log.txt" as log file then we will write to log-yyyy-MM-ddTHH:mm:ss.txt log file and rotate
 * (if enabled) by size using the usual policies (HigherNumbersNewer, StrictRotation)
 */
void FileWriter::rotateFileForTimePolicy()
{
    QString newlogfilename;
    int secsPassedSinceLastWrittenLog = secsPassedSinceTimeRotationWasNeeded();

    ULDBG << "Seconds passed since rotation is needed (current time is " << getCurrentDateTime()
             << "): " << secsPassedSinceLastWrittenLog;

    if (secsPassedSinceLastWrittenLog > 0) {
        ULDBG << "File rotation for TIME policy IS needed";
        QString previousFile = m_LogFile.fileName();
        //we need to reset the rotation index before calculating the new logfile name
        m_rotationCurFileNumber = 0;
        ULDBG << "Currently logging to " << previousFile;
        //we need to update the written date time before calculating the new logfile name
        m_lastWrittenDateTime = getCurrentDateTime();
        newlogfilename = calculateNextLogFileName();
        //qDebug() << "time passed and new name should be: " << newlogfilename;
        changeOutputFile(newlogfilename);
        ULDBG << "Current last used files: " << m_lastUsedFilenames;

        if ( isCompressionActive() )
        {
            ULDBG << "Compressing " << previousFile << " for time rotation";
            previousFile = compressIfNeeded( previousFile );
        }

        removeOldestFiles();
    } else {
        ULDBG << "File rotation for TIME policy was NOT needed";
    }
    ULDBG << "Current last used files: " << m_lastUsedFilenames;
}


/*!
 * \brief FileWriter::rotateFilesIfNeeded
 * check whether the current log file needs to be rotated (i.e. size or time) and rotates all log files involved
 */
void
FileWriter::rotateFilesIfNeeded()
{
    ULDBG << "Checking if file " << m_LogFile.fileName() << " needs to be rotated";
    //first we check if we need to change the file due to time rotation
    if (m_Config.timeRotationPolicy != UNQL::NoTimeRotation) {
        ULDBG << "Checking if File rotation is needed due to TIME policy...";
        rotateFileForTimePolicy();
    }
    //check if we need to change file for its size, NOTE: if we rotated the file for time above its size will be 0 at first run
    ULDBG << "Checking if File rotation is needed due to SIZE policy...";
    if ( (m_Config.maxFileSize > 0) && ( (m_LogFile.size() / 1E6) > m_Config.maxFileSize) )
    {
        ULDBG << "File rotation needed due to SIZE policy";
        switch (m_Config.rotationPolicy)
        {
        case UNQL::HigherNumbersNewer:
            rotateFileForIncrementalNumbers();
            break;
        case UNQL::StrictRotation:
            rotateFileForStrictRotation();
            break;
        } /* switch( rotation policy ) */
    } else {
        if (m_Config.maxFileSize == 0) {
            ULDBG << "Filesize checking is disabled... ignoring";
        } else {
            ULDBG << "File rotation due to SIZE NOT needed: accepted size is " << m_Config.maxFileSize << "MB and file "
                  << m_LogFile.fileName() << " is big " << m_LogFile.size() << " bytes ("<<  (m_LogFile.size() / 1E6) << "MB)";
        }
    }
}


/*!
 * \brief FileWriter::compressIfNeeded if the passed file is not already compressed (checks the filename extension) and compression algorithm is set then compresses the file
 * \param i_fileToBeCompressed the filename with full path that possibly will be compressed
 * \return name of compressed file with fullpath (the file does not exist if the compression failed: the original file is
 * then kept uncompressed and the failure is reported in the writer messages)
 */
QString
FileWriter::compressIfNeeded( const QString& i_fileToBeCompressed )
{
    if ( m_Config.compressionAlgo > 0 &&
         !i_fileToBeCompressed.endsWith(".gz") &&
         !i_fileToBeCompressed.endsWith(".zip") )
    {
        QString file2compress = removeLogPath(i_fileToBeCompressed);

        QString compressedfileName = m_LogfileInfo.path + NrFileCompressor::getCompressedFilename(file2compress, static_cast<NrFileCompressor::compressedFileFormatEnum>(m_Config.compressionAlgo));
        ULDBG << "uncompressed filename: " << i_fileToBeCompressed;
        ULDBG << "compressed   filename: " << compressedfileName;
        ULDBG << "working dir: " << m_LogfileInfo.path << " file: " << file2compress;
        QList<LogMessage> failures; //appended after the lock is released (appendMessage takes it)
        {
            QMutexLocker ml(&mutex);
            int ret = NrFileCompressor::fileCompress(file2compress,
                                                     m_LogfileInfo.path,
                                                     m_LogfileInfo.path,
                                         static_cast<NrFileCompressor::compressedFileFormatEnum>(m_Config.compressionAlgo),
                                         m_Config.compressionLevel);
            if (ret != 0) {
                //the uncompressed file stays where it is and takes part in the rotation as such
                ULDBG << "Error compressing file: " << i_fileToBeCompressed << " (error code " << ret << ")";
                LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_ERROR, "Error compressing file " + i_fileToBeCompressed + " (error code " + QString::number(ret) + "), it is kept uncompressed", LogMessage::getCurrentTstampString());
                failures.append(lm);
            }
            else {
                /* remove original (uncompressed) file */
                QFile toRemove(i_fileToBeCompressed);
                bool removed = toRemove.remove();
                if (!removed) {
                    ULDBG << "Error removing file to compress: " << i_fileToBeCompressed;
                    LogMessage lm(DEF_UNQL_LOG_STR, UNQL::LOG_ERROR, "Error removing file to compress " + i_fileToBeCompressed + ": " + toRemove.errorString(), LogMessage::getCurrentTstampString());
                    failures.append(lm);
                }
                else {
                    ULDBG << "Removing file to compress (already compressed): " << i_fileToBeCompressed;
                }
            }
        }
        const QList<LogMessage> &constFailures = failures; // const: no detach (std::as_const needs C++17, not set for Qt 5)
        for (const LogMessage &lm : constFailures)
            appendMessage(lm);
        return compressedfileName;
    }

    //return unmodified filename
    return i_fileToBeCompressed;
}
