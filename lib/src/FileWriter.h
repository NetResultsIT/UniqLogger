/********************************************************************************
 *   Copyright (C) 2010-2026 by Kalliope S.r.l. ( https://www.kalliope.com )    *
 *   Author(s):                                                                 *
 *              Francesco Lamonica      <f.lamonica@netresults.it>              *
 ********************************************************************************/

#ifndef UNQL_FILE_LOGGER_INCS
#define UNQL_FILE_LOGGER_INCS

#include "LogWriter.h"
#include <QFile>
#include <QMutex>
#include <QDateTime>
#include <QQueue>

class LogFileInfo
{
public:
    QString path;
    QString basename;
    QString extension;
    QString pattern;
};

class FileWriter: public LogWriter
{
    Q_OBJECT

private:
    int m_rotationCurFileNumber;
    QFile m_LogFile;
    LogFileInfo m_LogfileInfo;
    QString m_logfileBaseName;

    QDateTime m_lastWrittenDateTime;
    QDateTime m_currentDateTimeUsedForTest;

    /*! Guards the log file (m_LogFile), the rotation state (m_rotationCurFileNumber, m_lastUsedFilenames,
        m_lastWrittenDateTime, m_LogfileInfo) and m_isDormant. The public entry points (writeToDevice(), stopLogging(),
        setOutputFile(), activateWriter(), deactivateWriter()) take it: they run on the writer thread and on every thread
        that calls flush() or (de)activates the writer, one at a time, so that a rotation is done once and no thread writes
        while another renames or compresses the files. What they call (priv_writeLocked(), priv_closeFile(),
        changeOutputFile(), the rotation) assumes it is held and never takes it: it is not recursive.
        Lock order: this one first, then the writer's mutex (never taken while holding the writer's mutex). */
    QMutex m_writeMutex;

    /*! True from deactivateWriter() to the next activateWriter(): the writer is dormant, its file is closed and
        writeToDevice() does nothing, so that a timer tick or a flush cannot reopen it. Guarded by m_writeMutex. */
    bool m_isDormant;

    /*! True from the first failed open or write of a series to the first complete write after it: the failure is
        reported once and the "Cannot open logfile" / "Opened logfile" lines of the reopen retries are not queued again.
        Guarded by m_writeMutex. */
    bool m_writeFailing;

    /*! True when a flush found the queue at its limit (WriterConfig::maxMessageNum): appendMessage() drops the oldest
        messages. Reported with one line after the next complete write. Guarded by m_writeMutex. */
    bool m_queueReachedLimit;

    /*! True after this writer opened a log file the first time. The first open of a file that already holds text (an
        earlier run, maybe ended by a crash) writes a newline and a separator line before the messages of this run.
        Guarded by m_writeMutex. */
    bool m_hasOpenedFile;

protected:
    //Testing functions
    QQueue<QString> m_lastUsedFilenames;
    void overrideCurrentRotationNumber(int idx);
    void overrideLastWrittenDateTime(QDateTime dt);
    void setTestingCurrentDateTime(QDateTime dt);
    void resetLastUsedFilenames();
    QDateTime adjustDateTimeForFileSuffix(QDateTime);
    /*! \brief Returns whether the log file is open (for tests). */
    bool isLogFileOpen() const { return m_LogFile.isOpen(); }

    //normal usage functions
private:
    QString calculateLogFileNameForIndex(int index);
    QString calculateNextLogFileName();
    QString calculatePreviousLogFileName(int index);
    QDateTime getCurrentDateTime() const;
    void changeOutputFile(const QString&);
    bool logFileWasReplaced() const;
    int secsPassedSinceTimeRotationWasNeeded();
    QString compressIfNeeded( const QString& i_toCompressFilename );
    QString removeLogPath(const QString &);
    void priv_writeLocked();
    void priv_closeFile();

protected:
    /*! \brief Writes one batch of messages (all the queued ones) on the log file with one call; returns the number of bytes
        written, -1 on error. Virtual so that a test can make the write fail. */
    virtual qint64 writeBytesToLogFile(const QByteArray &i_data);
    /*! \brief Writes the queued messages on the log file, then rotates the files if needed; it does nothing on a dormant writer. */
    void writeToDevice();
    LogFileInfo calculateLogFilePattern(const QString &filename);
    int rotationSecondsForTimePolicy(UNQL::FileRotationTimePolicyType);
    void removeOldestFiles();
    void removeLeftoversFromPreviousRun();
    void rotateFileForIncrementalNumbers();
    void rotateFileForStrictRotation();
    void rotateFileForTimePolicy();
    void rotateFilesIfNeeded();

    void renameOldLogFilesForStrictRotation();
    bool isCompressionActive() const;

public:
    explicit FileWriter(const WriterConfig &);
    virtual ~FileWriter();

    QString getCurrentLogFilename() const;
    void setOutputFile(const QString& filename);
    void setLogfileMaxSize(int filesize);
    void setLogfileRotationRange(int maxfilenum);
    /*! \brief Sets a new configuration (see LogWriter::setWriterConfig()); the assignment holds m_writeMutex, then the
        writer's mutex. */
    virtual void setWriterConfig(const WriterConfig &wconf) override;
    /*! \brief Flushes and closes the active log file (the next write reopens it unless the writer is dormant). */
    void stopLogging();
    /*! \brief Ends the dormant state: reopens the log file in append mode and restarts the periodic flush timer. */
    virtual void activateWriter() override;
    /*! \brief Writes the queued messages (also those of a rotation done by the last write), closes the log file, stops
        the periodic flush timer and keeps the file closed until activateWriter(). */
    virtual void deactivateWriter() override;
    QString getBaseName() const { return m_logfileBaseName; }
    /*! \brief Returns the naming policy of the rotated files. \note it reads the configuration without a lock: a caller
        outside the library races with a concurrent setWriterConfig(). */
    UNQL::FileRotationNamingPolicyType getRotationPolicy() const { return m_Config.rotationPolicy; }
};

#endif

