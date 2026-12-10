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
    m_pReconnectionTimer->setSingleShot(true); // started only when an attempt fails or the connection is lost
    m_pConnectTimeoutTimer = new QTimer(this);
    m_pConnectTimeoutTimer->setSingleShot(true);
    m_connState = Idle;
    m_pAttemptSocket = nullptr;
    m_finalFlushDone = false;
}


/*!
  \brief In the class dtor we want to flush whatever we might have got that is not written
  \note A subclass that formats or frames the messages (getMessage, frameMessage) calls finalFlush() in its own
        destructor, because here its overrides are no longer reachable.
  */
RemoteWriter::~RemoteWriter()
{
    finalFlush();
}

/*!
  \brief writes what is still queued before the writer is destroyed; only the first call does something
  If a connection attempt is in progress (on the writer's own thread, as UniqLogger::purgeUnusedWriters() does
  through deleteLater()), it waits for the attempt to end, at most 2 seconds (and never beyond the 10 seconds
  connection timeout), so that the queued messages are sent if the server answers in time. Callers of
  purgeUnusedWriters() do not wait for it, but the other writers sharing the writer's thread do (their flush() and
  UniqLogger::flushAllWriters() wait behind it): this bounded wait is the one exception to "never block the writer
  thread", chosen over losing the queued messages. Nothing waits when no message is queued.
  \note The sockets are flushed once, without waiting: what the system does not accept at once (a large backlog on a
        slow connection) is lost when the socket is destroyed.
  */
void
RemoteWriter::finalFlush()
{
    if (m_finalFlushDone)
        return;
    m_finalFlushDone = true;

    if (m_connState == Connecting && m_pAttemptSocket && QThread::currentThread() == this->thread()) {
        mutex.lock();
        const bool hasMessages = !m_logMessageList.isEmpty();
        mutex.unlock();

        const int remaining = qMin(m_pConnectTimeoutTimer->remainingTime(), 2000);
        if (hasMessages && remaining > 0) {
            if (m_pAttemptSocket == m_pSslSocket)
                m_pSslSocket->waitForEncrypted(remaining);
            else
                m_pTcpSocket->waitForConnected(remaining);
        }
    }

    // from now on the signals of the sockets and timers must not reach a writer being destroyed
    m_pConnectTimeoutTimer->stop();
    m_pReconnectionTimer->stop();
    m_pTcpSocket->disconnect(this);
    m_pSslSocket->disconnect(this);
    m_pConnectTimeoutTimer->disconnect(this);
    m_pReconnectionTimer->disconnect(this);

    //on exit, write all we've got
    this->flush();

    // write() only buffers: hand the bytes to the system before the sockets are destroyed (they would be dropped)
    if (QThread::currentThread() == this->thread()) {
        m_pTcpSocket->flush();
        m_pSslSocket->flush();
    }
}

/*!
 * \brief Forces writing queued messages on the socket. If called from another thread,
 *        dispatches to the socket's owning thread via BlockingQueuedConnection to prevent
 *        cross-thread socket notifier errors.
 * \note The call returns as soon as the writer thread has processed it: it does not wait for a connection
 *       attempt to the server. If the connection is not established yet the messages stay queued and are
 *       written as soon as it is (also when the writer is dormant), they are not written by this call.
 */
void RemoteWriter::flush()
{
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
    } else if (m_connState != Connected) {
        // TCP or TLS not connected (yet): the messages stay queued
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
  \brief starts connecting the logwriter to the specified server, it does not wait for the result
  \return 0 when a connection attempt has been started or is already in progress or the writer is connected
  This call does not block the writer's thread. The attempt ends when the socket connects (TCP) or completes the
  TLS handshake, when the socket reports an error, or after 10 secs. A failed attempt is reported by a warning
  message ("Connection fail to server ...") and retried after WriterConfig::reconnectionSecs seconds. The messages
  logged in the meantime stay queued and are written when the connection is up.
  */
int
RemoteWriter::connectToServer()
{
    ULDBG << Q_FUNC_INFO << QDateTime::currentDateTime().toString("hh.mm.ss.zzz")
          << "executed in thread" << QThread::currentThread();

    if (m_connState != Idle)
        return 0; // an attempt is in progress or we are connected

    QAbstractSocket *sock = (m_Config.netProtocol == UNQL::TLS) ? static_cast<QAbstractSocket*>(m_pSslSocket)
                                                                : static_cast<QAbstractSocket*>(m_pTcpSocket);
    if (sock->state() != QAbstractSocket::UnconnectedState)
        sock->abort(); // a socket left over by a previous attempt would refuse the new one

    // state and timeout first: Qt can report an error synchronously from connectToHost*()
    m_connState = Connecting;
    m_pAttemptSocket = sock;
    m_pConnectTimeoutTimer->start(10000);

    if (m_Config.netProtocol == UNQL::TLS)
        // connect to the resolved address, but check the certificate against the host name given (RFC 5425 5.2)
        m_pSslSocket->connectToHostEncrypted(m_serverAddress, m_serverPort, m_serverHostName);
    else
        m_pTcpSocket->connectToHost(m_serverAddress, m_serverPort);

    return 0;
}


/*!
 \brief ends the current connection attempt as failed: one warning message, then the reconnection timer is started
 */
void
RemoteWriter::failConnectionAttempt()
{
    m_connState = Idle; // first: the signals emitted while the socket closes must not end the attempt twice
    m_pConnectTimeoutTimer->stop();

    LogMessage msg("Remote Logwriter", UNQL::LOG_WARNING,
                   "Connection fail to server " + m_serverAddress + ":" + QString::number(m_serverPort),
                   LogMessage::getCurrentTstampString());
    appendMessage(msg);

    //now we restart the connection timer
    m_pReconnectionTimer->start(m_Config.reconnectionSecs * 1000);
}


/*!
 \brief this slot is invoked when the connection attempt did not end within the connection timeout
 */
void
RemoteWriter::onConnectTimeout()
{
    if (m_connState != Connecting)
        return;

    QAbstractSocket *sock = m_pAttemptSocket;
    m_connState = Idle; // first: abort() emits disconnected() synchronously
    if (sock)
        sock->abort();
    failConnectionAttempt();
}


/*!
 \brief this slot is invoked when a socket reports an error, it ends the connection attempt in progress (if any)
 An error after a successful connection is handled by onDisconnectionFromServer()
 */
void
RemoteWriter::onSocketError()
{
    if (m_connState != Connecting || sender() != m_pAttemptSocket)
        return;

    // no abort() here: Qt closes the socket itself after an error
    failConnectionAttempt();
}


/*!
 \brief this slot is invoked whenever the RemoteWriter connects to the logging server
 Upon connection it stops the reconnection timer and writes the messages queued in the meantime
 */
void
RemoteWriter::onConnectionToServer()
{
    ULDBG << Q_FUNC_INFO << "executed in thread" << QThread::currentThread();

    if (m_connState != Connecting || sender() != m_pAttemptSocket)
        return;

    // a refused connection can emit connected() before the error: a connected socket has a peer
    if (m_pAttemptSocket->peerAddress().isNull())
        return;

    ULDBG << "Connected to server " << m_serverAddress << " : " << m_serverPort;

    m_connState = Connected;
    m_pConnectTimeoutTimer->stop();

    LogMessage msg("Remote Logwriter", UNQL::LOG_INFO,
                   "Connected to server " + m_serverAddress + ":" + QString::number(m_serverPort),
                   LogMessage::getCurrentTstampString());
    appendMessage(msg);
    m_pReconnectionTimer->stop();

    // messages flushed (or the writer deactivated) before the connection was up are sent now
    QMetaObject::invokeMethod(this, "writeToDevice", Qt::QueuedConnection);
}


/*!
 \brief this slot is invoked whenever the RemoteWriter loses connection to the logging server
 It starts a timer that will keep trying to reconnect to the server.
 A disconnection that ends a connection attempt is a failed attempt, not a lost connection.
 */
void
RemoteWriter::onDisconnectionFromServer()
{
    ULDBG << Q_FUNC_INFO << "executed in thread" << QThread::currentThread();

    if (sender() != m_pAttemptSocket)
        return;

    if (m_connState == Connecting) {
        failConnectionAttempt();
        return;
    }
    if (m_connState != Connected)
        return;

    m_connState = Idle;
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
    connect (m_pConnectTimeoutTimer, SIGNAL(timeout()), this, SLOT(onConnectTimeout()));
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect (m_pTcpSocket, &QAbstractSocket::errorOccurred, this, &RemoteWriter::onSocketError);
    connect (m_pSslSocket, &QAbstractSocket::errorOccurred, this, &RemoteWriter::onSocketError);
#else
    connect (m_pTcpSocket, qOverload<QAbstractSocket::SocketError>(&QAbstractSocket::error), this, &RemoteWriter::onSocketError);
    connect (m_pSslSocket, qOverload<QAbstractSocket::SocketError>(&QAbstractSocket::error), this, &RemoteWriter::onSocketError);
#endif

    mutex.lock();
    const UNQL::NetworkProtocolType netProtocol = m_Config.netProtocol;
    mutex.unlock();
    if (netProtocol != UNQL::UDP) {
        QMetaObject::invokeMethod(this, "connectToServer");
    } else {
        qDebug() << "NOT CONNECTING since we're using UDP";
    }
}
