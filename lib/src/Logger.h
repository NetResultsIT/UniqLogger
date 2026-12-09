/********************************************************************************
 *   Copyright (C) 2010-2026 by Kalliope S.r.l. ( https://www.kalliope.com )    *
 *   Author(s):                                                                 *
 *              Francesco Lamonica      <f.lamonica@netresults.it>              *
 ********************************************************************************/

#ifndef UNQL_LOGGER_INCS
#define UNQL_LOGGER_INCS

#include "unqlog_common.h"

#include <QStringList>
#include <QObject>
#include <QMutex>
#include <QMap>
#include <QVariant>
#include <QStringView>
#include <QByteArray>
#include <cstddef>
#include <string>

// std::string_view needs C++17 in the consumer; the library with Qt 5 may be built with an older standard
#if __cplusplus >= 201703L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201703L)
#include <string_view>
#define UNQL_HAS_STRING_VIEW
#endif

#include "LogMessage.h"
#include "bufferofstrings.h"

#define UNQL_ERRMSG_SIZE 5000

class UniqLogger;
class Logger;
class LogWriter;

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    #ifndef OPAQUE_LogWriter
    #define OPAQUE_LogWriter
    //To avoid Qt6 error: Type argument of Q_PROPERTY must be fully defined
    //cf https://www.qt.io/blog/whats-new-in-qmetatype-qvariant
    Q_DECLARE_OPAQUE_POINTER(LogWriter*)
    #endif //OPAQUE_LogWriter
#endif

/*!
 * \brief The Logger class is the base class that gives user the API for logging
 *
 * Streaming (operator<<): the parts are collected per calling thread and the message is written to the writers when
 * it ends (eom, fls or a change of level). A part streamed while the level of its message is not enabled
 * (isLevelEnabled()) and the console is off (printToStdOut(), printToQDebug()) is dropped when it is streamed, a later
 * change of the accepted level or of the console flags does not bring it back. Messages streamed by different threads
 * of one logger may reach the writers in a different order than the order of their end. The printToStdOut() lines are
 * printed one at a time (a process wide mutex); qDebug() is called without a lock of the library held.
 */
class ULOG_LIB_API Logger: public QObject
{
    Q_OBJECT

    int m_logVerbosityAcceptedLevel, m_logVerbosityDefaultLevel;
    bool m_printToStdOut, m_printToQDebug, m_printThreadID, m_printInstanceTag;
    QString m_moduleName, m_errorPrefix, m_timeStampFormat, m_spacingString, m_instanceTag;
    QMap<QThread*, BufferOfStrings> m_bufferedStreamMessages;
    QChar m_startEncasingChar, m_endEncasingChar;

    mutable QList<LogWriter*> m_logDeviceList;
    QMap<QString, bool>* m_varMonitorMap;
    QMutex *muxMonitorVar;
    mutable QMutex muxMessages;
    QMutex muxDevices;

    void dispatchMessage(const LogMessage &);
    void dispatchBufferedMessages();
    void priv_log(int loglevel, const QString& message);
    void priv_appendToStream(const QString &i_text);
    bool priv_isStreamPartUsed();
    UNQL::LogMessagePriorityType selectCorrectLogLevel(int chosenPriority) const;
    QString prependInstanceTagIfRequired(const QString &message) const;

    //we define UniqLogger to be friend so it can:
    //* set the map and its mutex
    //* access ctor and addLogDevice() and removeLogDevice()
    friend class UniqLogger;

    void setInstanceTag(const QString &instanceTag);

    void printAlsoToConsoleIfRequired(const QString &message);
    
Q_SIGNALS:
    void writersToDelete(const QList<LogWriter*>);

protected:
    Logger();
    int addLogDevice    ( LogWriter * );
    int removeLogDevice ( LogWriter * );

public:
    virtual ~Logger();

    //SETTERS
    void setVerbosityAcceptedLevel  ( const int&        );
    void setVerbosityDefaultLevel   ( const int&        );
    void setModuleName              ( const QString&    );
    void setTimeStampFormat         ( const QString&    );
    void setSpacingString           ( const QString &   );
    void setEncasingChars           ( const QChar&, const QChar& );
    void printToStdOut(bool enable);
    void printToQDebug(bool enable);
    void printThreadID(bool enable);
    void printTag(bool enable);

    //GETTERS
    int getVerbosityLevel() const;
    int getVerbosityAcceptedLevel() const;
    int getVerbosityDefaultLevel() const;
    bool isLevelEnabled(int level) const;
    QString getModuleName() const       { return m_moduleName;      }
    QString getTStampFmtString() const  { return m_timeStampFormat; }
    QString getSpacingString() const    { return m_spacingString;   }
    bool printToStdOut() const          { return m_printToStdOut;   }
    bool printToQDebug() const          { return m_printToQDebug;   }
    bool printThreadID() const          { return m_printThreadID;   }
    bool tagPrintingEnabled() const     { return m_printInstanceTag; }

    //LOGGING
    void log( int, const char*, ... );
    void log( const char*, ...      );
    void flush();
    void monitor( const QVariant &data, const QString &key, const QString &desc="");

    Logger& operator<< ( const UNQL::LogMessagePriorityType& d      );
    Logger& operator<< ( const UNQL::LogStreamManipType& d          );
    Logger& operator<< ( const QStringList& sl          );
    Logger& operator<< ( const QVariant& v              );
    Logger& operator<< ( unsigned long                  );
    Logger& operator<< ( signed long                    );
    Logger& operator<< ( unsigned int                   );
    Logger& operator<< ( signed int                     );
    Logger& operator<< ( quint64                        );
    Logger& operator<< ( qint64                         );
    Logger& operator<< ( double                         );
    Logger& operator<< ( bool                           );
    Logger& operator<< ( const char *                   );
    Logger& operator<< ( char                           );
    Logger& operator<< ( const QString &                );
    Logger& operator<< ( QStringView                    );
    Logger& operator<< ( QLatin1String                  );
    Logger& operator<< ( QChar                          );
    Logger& operator<< ( char16_t                       );
    Logger& operator<< ( const char16_t *               );
    Logger& operator<< ( const QByteArray &             );
    Logger& operator<< ( const void *                   );
    Logger& operator<< ( std::nullptr_t                 );
    Logger& operator<< ( float                          );

    //Template functions for containers
    template <typename T>
    Logger& operator<<(const QList<T> &x)  {
        for (const T &v : x) {
            *this << v;
        }
        return *this;
    }

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    template <typename T>
       Logger& operator<<(const QVector<T> &x)  {
           for (const T &v : x) {
               *this << v;
           }
           return *this;
       }
#endif

    template <typename T>
    Logger& operator<<(const QSet<T> &x)  {
        for (const T &v : x) {
            *this << v;
        }
        return *this;
    }

    template <typename K, typename V>
    Logger& operator<<(const QMap<K, V> &m)  {
        *this << "[";
        for (auto it = m.cbegin(); it != m.cend(); ++it) {
            *this << "(" << it.key() << "->" << it.value() << ")";
        }
        return *this << "]";
    }

    template <typename K, typename V>
    Logger& operator<<(const QHash<K, V> &m)  {
        *this << "[";
        for (auto it = m.cbegin(); it != m.cend(); ++it) {
            *this << "(" << it.key() << "->" << it.value() << ")";
        }
        return *this << "]";
    }



    /* VS2010 does not allow a default template argument for non-template classes
    // Use SFINAE with second default template param to validate numeric types
    template <typename T, typename std::enable_if< std::is_arithmetic<T>::value, int>::type = 0>
    Logger& operator<<(T x){
        return (*this << QString::number(x));
    };
    */

private:
    QString priv_addThreadPointer(const QString &i_msg);
};

/*!
 * \brief appends UTF-8 text from a std::string to the stream of a logger
 * Inline and not a member: nothing is exported for it, so it works whatever C++ standard the library was built with.
 * \version 1.4.0
 */
inline Logger& operator<<(Logger &logger, const std::string &text)
{
    return logger << QByteArray::fromStdString(text);
}

#ifdef UNQL_HAS_STRING_VIEW
/*!
 * \brief appends UTF-8 text from a std::string_view to the stream of a logger (consumers built with C++17 or later)
 * \version 1.4.0
 */
inline Logger& operator<<(Logger &logger, std::string_view text)
{
    return logger << QByteArray(text.data(), static_cast<int>(text.size()));
}
#endif

#endif
