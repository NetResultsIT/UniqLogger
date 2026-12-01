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
    QString m_serverAddress;    // the IP address used to connect (resolved from the host name given)
    QString m_serverHostName;   // the host name as given: the TLS certificate is checked against it
    quint16 m_serverPort;

protected:
    virtual QString getMessage();
    virtual QByteArray frameMessage(const QString &msg) const;

protected slots:
    void writeToDevice();
    void onConnectionToServer();
    void onDisconnectionFromServer();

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
