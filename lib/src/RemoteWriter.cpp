/*******************************************************************************
 *  Copyright (C) 2010-2026 by Kalliope S.r.l. ( https://www.kalliope.com )    *
 *  Author(s):                                                                 *
 *              Francesco Lamonica   <f.lamonica@netresults.it>                *
 *******************************************************************************/

#include "RemoteWriter.h"

#include <QTime>
#include <QHostAddress>
#include <QHostInfo>

RemoteWriter::RemoteWriter(const QString &aServerAddress, quint16 aServerPort, const WriterConfig &wconf)
    : LogWriter(wconf)
{
    //ensure we're using an IP address instead of an alphanumeric one
    m_serverAddress = aServerAddress;
    m_serverHostName = aServerAddress;
    if (QHostAddress(m_serverAddress).isNull()) {
        QHostInfo info = QHostInfo::fromName(m_serverAddress);
        if (!info.addresses().isEmpty()) {
            m_serverAddress = info.addresses().first().toString();
            // use the first IP address
        } else {
            LogMessage msg("Remote Logwriter", UNQL::LOG_ERROR,
                           "DNS failed to give an IP address for " + m_serverAddress,
                           LogMessage::getCurrentTstampString());
            appendMessage(msg);
        }
    }

    m_serverPort = aServerPort;

    m_pTcpSocket = new QTcpSocket(this);
    m_pUdpSocket = new QUdpSocket(this);
    m_pSslSocket = new QSslSocket(this);
    m_pReconnectionTimer = new QTimer(this);
}


/*!
  \brief In the class dtor we want to flush whatever we might have got that is not written
  */
RemoteWriter::~RemoteWriter()
{
    //on exit, write all we've got
    this->flush();
}

/*!
 * \brief Forces writing queued messages on the socket. If called from another thread,
 *        dispatches to the socket's owning thread via BlockingQueuedConnection to prevent
 *        cross-thread socket notifier errors.
 */
void RemoteWriter::flush()
{
    if (m_Config.compressMessages)
        compressMessages();

    if (this->thread() && this->thread()->isRunning() && QThread::currentThread() != this->thread()) {
        QMetaObject::invokeMethod(this, "writeToDevice", Qt::BlockingQueuedConnection);
    } else {
        this->writeToDevice();
    }
}

/*!
 * \brief RemoteWriter::getMessage composes and returns the next message string to be printed by this writer
 * This is an internal method that is supposed to be called within the mutex.lock()
 * \return the composed message string
 */
QString
RemoteWriter::getMessage()
{
    return m_logMessageList.takeFirst().message();
}

/*!
  \brief the bytes sent for one message: UTF-8 followed by CRLF (the syslog writer overrides it)
  */
QByteArray
RemoteWriter::frameMessage(const QString &msg) const
{
    return msg.toUtf8() + "\r\n";
}

/*!
  \brief writes the messages in the queue on the socket if logger is not paused
  */
void
RemoteWriter::writeToDevice()
{
    ULDBG << Q_FUNC_INFO << "executed in thread" << QThread::currentThread();

    mutex.lock();

    if (m_Config.netProtocol == UNQL::UDP) {
        int msgcount = m_logMessageList.count();
        for (int i=0; i<msgcount; i++) {
            QString s = this->getMessage();
            int wb = m_pUdpSocket->writeDatagram(frameMessage(s), QHostAddress(m_serverAddress), m_serverPort);
        }
    } else if (m_Config.netProtocol == UNQL::TLS &&
               m_pSslSocket->state() == QAbstractSocket::ConnectedState &&
               m_pSslSocket->isEncrypted()) {
        int msgcount = m_logMessageList.count();
        for (int i=0; i<msgcount; i++) {
            QString s = this->getMessage();
            m_pSslSocket->write(frameMessage(s));
        }
    } else if (m_pTcpSocket->state() == QAbstractSocket::ConnectedState) {
        int msgcount = m_logMessageList.count();
        for (int i=0; i<msgcount; i++) {
            QString s = this->getMessage();
            m_pTcpSocket->write(frameMessage(s));
        }
    }

    mutex.unlock();
}


/*!
  \brief connects the logwriter to the specified server
  \return a negative code if the connection fails, 0 otherwise
  This call is blocking (for this thread) and waits 10 secs to see if the connection can be established or not
  */
int
RemoteWriter::connectToServer()
{
    ULDBG << Q_FUNC_INFO << QDateTime::currentDateTime().toString("hh.mm.ss.zzz")
          << "executed in thread" << QThread::currentThread();

    bool b = false;
    if (m_Config.netProtocol == UNQL::TLS) {
        // connect to the resolved address, but check the certificate against the host name given (RFC 5425 5.2)
        m_pSslSocket->connectToHostEncrypted(m_serverAddress, m_serverPort, m_serverHostName);
        b = m_pSslSocket->waitForEncrypted(10000);
    }
    else {
        m_pTcpSocket->connectToHost(m_serverAddress, m_serverPort);
        b = m_pTcpSocket->waitForConnected(10000);
    }

    if (b)
        return 0;

    LogMessage msg("Remote Logwriter", UNQL::LOG_WARNING,
                   "Connection fail to server " + m_serverAddress + ":" + QString::number(m_serverPort),
                   LogMessage::getCurrentTstampString());
    appendMessage(msg);

    //now we restart the connection timer
    m_pReconnectionTimer->start(m_Config.reconnectionSecs * 1000);

    return -1;
}


/*!
 \brief this slot is invoked whenever the RemoteWriter connects to the logging server
 Upon connection it stops the reconnection timer
 */
void
RemoteWriter::onConnectionToServer()
{
    ULDBG << Q_FUNC_INFO << "executed in thread" << QThread::currentThread();
    ULDBG << "Connected to server " << m_serverAddress << " : " << m_serverPort;

    LogMessage msg("Remote Logwriter", UNQL::LOG_INFO,
                   "Connected to server " + m_serverAddress + ":" + QString::number(m_serverPort),
                   LogMessage::getCurrentTstampString());
    appendMessage(msg);
    m_pReconnectionTimer->stop();
}


/*!
 \brief this slot is invoked whenever the RemoteWriter loses connection to the logging server
 It starts a timer that will keep trying to reconnect to the server
 */
void
RemoteWriter::onDisconnectionFromServer()
{
    ULDBG << Q_FUNC_INFO << "executed in thread" << QThread::currentThread();
    ULDBG << "Disconnected from server " << m_serverAddress << " : " << m_serverPort;

    LogMessage msg("Remote Logwriter", UNQL::LOG_WARNING,
                   "Disconnected from server " + m_serverAddress + ":" + QString::number(m_serverPort),
                   LogMessage::getCurrentTstampString());
    appendMessage(msg);
    m_pReconnectionTimer->start(m_Config.reconnectionSecs * 1000);
}


//FIXME - protect from multiple calls
void
RemoteWriter::run()
{
    ULDBG << Q_FUNC_INFO;
    LogWriter::run();

    connect (m_pReconnectionTimer, SIGNAL(timeout()), this, SLOT(connectToServer()));
    connect (m_pTcpSocket, SIGNAL(disconnected()), this, SLOT(onDisconnectionFromServer()));
    connect (m_pTcpSocket, SIGNAL(connected()), this, SLOT(onConnectionToServer()));
    connect (m_pSslSocket, SIGNAL(disconnected()), this, SLOT(onDisconnectionFromServer()));
    connect (m_pSslSocket, SIGNAL(encrypted()), this, SLOT(onConnectionToServer()));

    if (m_Config.netProtocol != UNQL::UDP) {
        QMetaObject::invokeMethod(this, "connectToServer");
    } else {
        qDebug() << "NOT CONNECTING since we're using UDP";
    }
}
