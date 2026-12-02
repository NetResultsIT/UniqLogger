/*******************************************************************************
 *  Copyright (C) 2010-2026 by Kalliope S.r.l. ( https://www.kalliope.com )    *
 *  Author(s):                                                                 *
 *              Francesco Lamonica   <f.lamonica@netresults.it>                *
 *******************************************************************************/

#ifndef UNQL_REMOTE_LOGGER_INCS
#define UNQL_REMOTE_LOGGER_INCS

#include "LogWriter.h"

#include <QTcpSocket>
#include <QUdpSocket>
#include <QSslSocket>
#include <QHostAddress>
#include <QTimer>

class RemoteWriter: public LogWriter
{
    Q_OBJECT

protected:
    QTcpSocket *m_pTcpSocket;
    QUdpSocket *m_pUdpSocket;
    QSslSocket *m_pSslSocket;
    QTimer *m_pReconnectionTimer;
    QTimer *m_pConnectTimeoutTimer;
    QString m_serverAddress;    // the IP address used to connect (resolved from the host name given)
    QString m_serverHostName;   // the host name as given: the TLS certificate is checked against it
    quint16 m_serverPort;

    /*! Connection state, accessed only on the writer's thread (the writer's destructor included) */
    enum ConnectionState { Idle, Connecting, Connected };
    ConnectionState m_connState;
    QAbstractSocket *m_pAttemptSocket; // the socket the current attempt (or connection) was started on
    bool m_finalFlushDone;

protected:
    virtual QString getMessage();
    virtual QByteArray frameMessage(const QString &msg) const;

    void failConnectionAttempt();
    void finalFlush();

protected Q_SLOTS:
    void writeToDevice();
    void onConnectionToServer();
    void onDisconnectionFromServer();
    void onSocketError();
    void onConnectTimeout();

    int connectToServer(); // <-- BEWARE, this is also called via invokeMethod, do NOT change its name

public:
    explicit RemoteWriter(const QString &aServerAddress, quint16 aServerPort, const WriterConfig &wconf);
    virtual ~RemoteWriter();

    virtual void run();
    virtual void flush() override;

    const QString getHost() const   { return m_serverAddress;   }
    int getPort() const             { return m_serverPort;      }
};
#endif
