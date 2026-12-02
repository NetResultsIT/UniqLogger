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
    /*! Name of the open log file, kept here because on Windows the QFile is opened from a handle and has no file
        name; guarded by m_writeMutex like the file. */
    QString m_currentLogFilename;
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
    int secsPassedSinceTimeRotationWasNeeded();
    QString compressIfNeeded( const QString& i_toCompressFilename );
    QString removeLogPath(const QString &);
    void priv_writeLocked();
    void priv_closeFile();

protected:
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
    /*! \brief Flushes and closes the active log file (the next write reopens it unless the writer is dormant). */
    void stopLogging();
    /*! \brief Ends the dormant state: reopens the log file in append mode and restarts the periodic flush timer. */
    virtual void activateWriter() override;
    /*! \brief Writes the queued messages (also those of a rotation done by the last write), closes the log file, stops
        the periodic flush timer and keeps the file closed until activateWriter(). */
    virtual void deactivateWriter() override;
    QString getBaseName() const { return m_logfileBaseName; }
    UNQL::FileRotationNamingPolicyType getRotationPolicy() const { return m_Config.rotationPolicy; }
};

#endif

