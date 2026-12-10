// the installed headers must compile for consumers that build with QT_NO_KEYWORDS and QT_NO_FOREACH
#define QT_NO_KEYWORDS
#define QT_NO_FOREACH

#if defined(__aarch64__) && __has_include(<arm_acle.h>)
#include <arm_acle.h>
#endif
#include <QtTest>

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QSemaphore>
#include <QString>
#include <QThread>

#include <atomic>
#include <chrono>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif

#ifndef Q_OS_WIN
#include <fcntl.h>
#include <unistd.h>
#endif

#include <FileWriter.h>
#include <Logger.h>
#include <LogWriter.h>
#include <UniqLogger.h>
#include <WriterConfig.h>

#ifdef ENABLE_UNQL_NETLOG
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
#include <QSslServer>
#endif
#include <QSslSocket>
#include <QTcpServer>
#include <QHostInfo>
#include <QElapsedTimer>
#include <QMutexLocker>
#include <QTcpSocket>
#include <QUdpSocket>
#include <RemoteWriter.h>
#include <RSyslogWriter.h>
#include <SysLogMessageFactory.h>
#endif

#ifdef ENABLE_UNQL_DBLOG
#include <QSqlDatabase>
#include <QSqlQuery>
#include <DbWriter.h>
#endif

namespace {
// "e-grave euro sign, two CJK characters, smiling face emoji" as UTF-8 bytes.
// Literals are split after each escape run: C++ hex escapes are greedy.
QByteArray sampleUtf8()
{
    return QByteArray("\xC3\xA8" " " "\xE2\x82\xAC" " " "\xE6\x97\xA5\xE6\x9C\xAC" " " "\xF0\x9F\x99\x82");
}

#if defined(ENABLE_UNQL_NETLOG) && QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
// Test-only TLS material: a throwaway RSA key and two self-signed certificates for "localhost" (A also for
// IP 127.0.0.1, B only for the DNS name). They protect nothing and are trusted only inside this test process.
// extendedKeyUsage=serverAuth and notBefore 2019-01-01 (valid until 2118-12-31) are needed on macOS: Secure
// Transport rejects server certificates without serverAuth, and those issued after 2019-07-01 with a validity
// over 825 days. Regenerate with (LibreSSL/OpenSSL; ca.cnf: a minimal `openssl ca` config whose extension
// sections set subjectAltName, extendedKeyUsage=serverAuth, basicConstraints=critical,CA:FALSE,
// keyUsage=critical,digitalSignature,keyEncipherment):
//   openssl genrsa -out key.pem 2048
//   openssl req -new -key key.pem -subj "/CN=localhost" -out ss.csr
//   openssl ca -batch -config ca.cnf -selfsign -keyfile key.pem -in ss.csr \
//       -startdate 20190101000000Z -enddate 21181231235959Z -extensions <section> -out cert.pem
const char kTestTlsKeyPem[] = R"(-----BEGIN RSA PRIVATE KEY-----
MIIEpgIBAAKCAQEA0ouCVHxxU4PZl4oz4ylAQk0WU+o4ohcDWAP3AwHrPiLc1DLc
Jf3mCt8ifA74zWvFOCTzTGDpgxTK9obsTzuV7582JOMe6FM9fk3PuUJne8Syh60m
7TpSlLcKJa2DZL4iQjCNdIzjGLLYAB+J3b8ZoDzC+TmkUQLErXj0N+Uo/8txthBC
/CttnMY2TLQCwSQJlap8sJ/pzeCYAw26Lw7/Yi+TbpWF+e5EyGxnWv8jkueFe6Ui
hTCvcMgpVP222ZulFdAxpzys7jSgX4JBipeGItUDZ+/R9AIgpqLYriP+uVYcZJ3S
OkTnBNYHwZsaweNMk73bAS0PyQnPvuk/uc51hwIDAQABAoIBAQDLsHI/IEFXBaj9
5ZN7Qg5L1l4ygteVYOQ4Q2W2gCXA8GNp22aGTtM+U07+bFGiEpAzV/QVQXDIAta0
mCWIJeJRd1sfZqchJl7IkajT1v1cjRgXEJonSZRZEZf8iZgjX5qvJF/FkQOngmZc
ACcV42p8TixmhrCEO0RhezHx3X7Dr6IS0OToMwhJrq/KGd5L0IBxYPzLuV6133e+
QRCE0hzadCh1vudxEkJnHhKxcJ8/8Z8CI07lnUL1TzG/WKG+YtJtw6IJ90Vy/BP+
gAKcI4bOXVqB2/KXDMM5mFz8G5DHoGpd+to1uC80mb5wmYn3qWA0o5NgdayiHtbR
q5znwLEpAoGBAPTX3dvqt984Z1QW6sVxt6HdLqn5JJ6Ioz7S+9AGZZz+wR/x1Xo3
OggrJHRSir/bV+7EpnHvojJ3eyhGbtwLi1+zIoZmBmIiZefF0DNw20l06pMEF3dj
QEn+O2i3UwU+Z5TzqqltV70jeevzVJ03Y2Xkef4IptjCdGH9dhqCERpzAoGBANwj
jEUfhuUIjeRqX77vys4A0yQTqjOsYpTMA264R2AZzfqC3qu9sMMxNgftBYAYcfXm
Ua4GTsaLu/BPfHVwdtUdqIehzcmleMeNtSrswEqDSRUW6edXuD95YQkKy+ZPAE2K
HZ9qqxRXGjGPLtLHgeBF05BFbOgP3D/l2gPAiY+dAoGBALoGPOE2z2cA0rj4BH3p
LY0EoMyxp5nv1KAJ6xqdkZybjh34PqrxxNyp8rOSdyrXu1KFBLUyTXisgN0TzmzP
NKCMWOHmKFltKyHSkKJUz7da5lK23CFwPks5puejyacFR+vKylKZ6fyhNKQJp7Mf
fxzOX8WbyzCLZaOB0LbJNbdzAoGBAMfdKmQznHhizNidz3H+KeXgj9IIXJXvo80u
cMtcWckhhIY1vU61uT9udXy6sCy9hPHZez0BkxHmGeqzb+77/Ze+Bp2lxL2YE1Ey
ElL3ghnkmjygghq85JYUcIoSGE9wWHkNtZlf8hVUg36NXdiWtA7Xtp4cuiTzCWem
GssfSoVtAoGBAJLyHvGOH0SkpIX2+eJ8S7PlBTNOfyVSWyFx6syzTR9p0Vu7zhsb
NwVYhd6JVWYe928xvzD4fdI8wEJCbJY3zLNSnzESL8OzPm/A2gQXOFNEHbUy9biJ
E71UhCERXcKG2UJwtILG58Z7QSJcOLF9WQS4sX25bH4fphTZfbTM8gqS
-----END RSA PRIVATE KEY-----
)";

// Certificate A: SAN DNS:localhost and IP:127.0.0.1.
const char kTestTlsCertIpAndDnsPem[] = R"(-----BEGIN CERTIFICATE-----
MIIC9zCCAd+gAwIBAgICEAAwDQYJKoZIhvcNAQELBQAwFDESMBAGA1UEAwwJbG9j
YWxob3N0MCAXDTE5MDEwMTAwMDAwMFoYDzIxMTgxMjMxMjM1OTU5WjAUMRIwEAYD
VQQDDAlsb2NhbGhvc3QwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQDS
i4JUfHFTg9mXijPjKUBCTRZT6jiiFwNYA/cDAes+ItzUMtwl/eYK3yJ8DvjNa8U4
JPNMYOmDFMr2huxPO5XvnzYk4x7oUz1+Tc+5Qmd7xLKHrSbtOlKUtwolrYNkviJC
MI10jOMYstgAH4ndvxmgPML5OaRRAsStePQ35Sj/y3G2EEL8K22cxjZMtALBJAmV
qnywn+nN4JgDDbovDv9iL5NulYX57kTIbGda/yOS54V7pSKFMK9wyClU/bbZm6UV
0DGnPKzuNKBfgkGKl4Yi1QNn79H0AiCmotiuI/65VhxkndI6ROcE1gfBmxrB40yT
vdsBLQ/JCc++6T+5znWHAgMBAAGjUTBPMBoGA1UdEQQTMBGCCWxvY2FsaG9zdIcE
fwAAATATBgNVHSUEDDAKBggrBgEFBQcDATAMBgNVHRMBAf8EAjAAMA4GA1UdDwEB
/wQEAwIFoDANBgkqhkiG9w0BAQsFAAOCAQEAel3H5z4sEYY7cbJAYpGTE2Q0/U5b
SQ7v0Zv4NngihgSA8Gj1TKlcwlu2xaAF2Pv1rUguC0/fVG30M5Z4SBszYkmdLeUx
bzp78j8M5wJd7TnUIeKHFlrevpMaq2HE5Y6U217NXKg5mVbB5SRHLBdXNJlhpzjF
XgScpOVIWXoQqsKWxnulA3t/B2mzBO3cOqRFkrH/LYAW4O2LeN/ceM1Yr296+Xsw
OpVTRH2betUTk3fWxIhgnw6Y7P9qhbizxxjvtxLzp1vXuuAfluFli0m0VUU4wHP+
RL6VoYtwO4/kJDUJOs0mlGuEpNf3qtLKulQXE31GDtJdUbvGH0+/UriZHg==
-----END CERTIFICATE-----
)";

// Certificate B: SAN DNS:localhost only (for tests of host name verification).
const char kTestTlsCertDnsOnlyPem[] = R"(-----BEGIN CERTIFICATE-----
MIIC8TCCAdmgAwIBAgICEAEwDQYJKoZIhvcNAQELBQAwFDESMBAGA1UEAwwJbG9j
YWxob3N0MCAXDTE5MDEwMTAwMDAwMFoYDzIxMTgxMjMxMjM1OTU5WjAUMRIwEAYD
VQQDDAlsb2NhbGhvc3QwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQDS
i4JUfHFTg9mXijPjKUBCTRZT6jiiFwNYA/cDAes+ItzUMtwl/eYK3yJ8DvjNa8U4
JPNMYOmDFMr2huxPO5XvnzYk4x7oUz1+Tc+5Qmd7xLKHrSbtOlKUtwolrYNkviJC
MI10jOMYstgAH4ndvxmgPML5OaRRAsStePQ35Sj/y3G2EEL8K22cxjZMtALBJAmV
qnywn+nN4JgDDbovDv9iL5NulYX57kTIbGda/yOS54V7pSKFMK9wyClU/bbZm6UV
0DGnPKzuNKBfgkGKl4Yi1QNn79H0AiCmotiuI/65VhxkndI6ROcE1gfBmxrB40yT
vdsBLQ/JCc++6T+5znWHAgMBAAGjSzBJMBQGA1UdEQQNMAuCCWxvY2FsaG9zdDAT
BgNVHSUEDDAKBggrBgEFBQcDATAMBgNVHRMBAf8EAjAAMA4GA1UdDwEB/wQEAwIF
oDANBgkqhkiG9w0BAQsFAAOCAQEAYf0/ele664z5N0jQKaKGxMzIMOWCFq21ucgn
zoRh1/Dd1H5bY7mXC5Gpw+2sDZaOcPpii2KT3SYSy+LJgqriwCN7bVVuAYyahaTX
rZSkqPK4aDQXE5EZ1qOPZhbGy/jRQ5Ldjr/JIkPkoO1kl5tXMYYVsDw1r/VLDKhY
qo1YZBFFWZtMSdqvXuF9mAXc7zSA/9X5qco6g0kfpdNN18EcIpBbmOf1JQrxO3+U
gWP3ga3XEAW1fo+My4jMAZcRyLN+R8ZIABoABHt/+EwFQiD1z7aFbsj7vSOJzhVV
WvDojRAvUP4spkaYC02HF+HzAu4+SLc3x2nVBBeWFOfVZeamog==
-----END CERTIFICATE-----
)";

// The writer's QSslSocket copies the default configuration when it is created: the default is process-wide,
// so a test restores it.
struct DefaultSslConfigGuard
{
    QSslConfiguration m_saved;
    DefaultSslConfigGuard() : m_saved(QSslConfiguration::defaultConfiguration()) {}
    ~DefaultSslConfigGuard() { QSslConfiguration::setDefaultConfiguration(m_saved); }
};

void trustCertificate(const QSslCertificate &cert)
{
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.addCaCertificate(cert);
    QSslConfiguration::setDefaultConfiguration(cfg);
}

bool listenWithCertificate(QSslServer &server, const char *certPem, const QHostAddress &address = QHostAddress::LocalHost)
{
    const QList<QSslCertificate> chain = QSslCertificate::fromData(QByteArray(certPem), QSsl::Pem);
    const QSslKey key(QByteArray(kTestTlsKeyPem), QSsl::Rsa, QSsl::Pem);
    if (chain.isEmpty() || key.isNull())
        return false;
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setLocalCertificate(chain.first());
    cfg.setPrivateKey(key);
    cfg.setPeerVerifyMode(QSslSocket::VerifyNone);
    server.setSslConfiguration(cfg);
    return server.listen(address, 0);
}

// Schannel (Windows) does not use the CA certificates that the application sets, so the writer cannot trust the test
// certificate there: the TLS tests do not run on it (not verified on Windows).
bool tlsTestsUnsupported(QString &reason)
{
    if (!QSslSocket::supportsSsl()) {
        reason = "No TLS backend available";
        return true;
    }
    if (QSslSocket::activeBackend() == QLatin1String("schannel")) {
        reason = "Schannel ignores the CA certificates set by the application: TLS tests not run";
        return true;
    }
    return false;
}
#endif

#ifdef ENABLE_UNQL_NETLOG
// Octet counting (RFC 5425 4.3, RFC 6587 3.4.1): "<length> SP <message>", repeated. Returns false on a malformed
// frame, a missing byte or leftover bytes.
bool parseOctetFrames(const QByteArray &stream, QList<QByteArray> &frames)
{
    frames.clear();
    int pos = 0;
    while (pos < stream.size()) {
        int digits = 0;
        qint64 len = 0;
        while (pos < stream.size() && stream.at(pos) >= '0' && stream.at(pos) <= '9') {
            if (digits == 0 && stream.at(pos) == '0')
                return false;
            len = len * 10 + (stream.at(pos) - '0');
            if (len > 1000000)
                return false;
            ++digits;
            ++pos;
        }
        if (digits == 0 || pos >= stream.size() || stream.at(pos) != ' ')
            return false;
        ++pos;
        if (pos + len > stream.size())
            return false;
        frames.append(stream.mid(pos, int(len)));
        pos += int(len);
    }
    return true;
}

const char *const kRfc5424TimestampRe = "\\d{4}-\\d\\d-\\d\\dT\\d\\d:\\d\\d:\\d\\d(\\.\\d{1,6})?(Z|[+-]\\d\\d:\\d\\d)";

// Restores the application name when the test ends, also when a check fails.
struct AppNameGuard
{
    QString m_saved;
    AppNameGuard() : m_saved(QCoreApplication::applicationName()) {}
    ~AppNameGuard() { QCoreApplication::setApplicationName(m_saved); }
};

// Reads datagrams until one contains the text; "all" gets every datagram read.
QByteArray receiveDatagramContaining(QUdpSocket &receiver, const QByteArray &text, QList<QByteArray> &all)
{
    for (int attempts = 0; attempts < 20; ++attempts) {
        while (receiver.hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(receiver.pendingDatagramSize());
            receiver.readDatagram(datagram.data(), datagram.size());
            all.append(datagram);
            if (datagram.contains(text))
                return datagram;
        }
        receiver.waitForReadyRead(300);
    }
    return QByteArray();
}

// Checks a TCP or TLS stream of a syslog logger; returns an empty string when it is right.
QString checkSyslogOctetStream(const QByteArray &stream)
{
    QList<QByteArray> frames;
    if (!parseOctetFrames(stream, frames))
        return "not a valid octet counted stream: " + QString::fromLatin1(stream.left(300));
    int multiline = 0;
    bool openedWithConfig = false;
    const QList<QByteArray> &constFrames = frames; // no std::as_const: C++17 is not set for Qt 5
    for (const QByteArray &f : constFrames) {
        if (!f.startsWith('<'))
            return "frame does not start with '<': " + QString::fromUtf8(f);
        if (f.contains("line1\nline2"))
            ++multiline;
        if (f.contains("Opened with WriterConfig:")) {
            if (!f.contains("Transport Protocol"))
                return "internal multi-line message split: " + QString::fromUtf8(f);
            openedWithConfig = true;
        }
    }
    if (multiline != 1)
        return QString("frames with the multi-line message: %1").arg(multiline);
    if (!openedWithConfig)
        return "no frame with 'Opened with WriterConfig:'";
    return QString();
}
#endif

QByteArray readRaw(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "Failed opening" << path << ":" << f.errorString();
        return QByteArray();
    }
    return f.readAll();
}

struct CerrRedirect
{
    std::streambuf *m_old;
    explicit CerrRedirect(std::streambuf *b) : m_old(std::cerr.rdbuf(b)) {}
    ~CerrRedirect() { std::cerr.rdbuf(m_old); }
};
}

#ifdef ENABLE_UNQL_NETLOG
// A TCP server on 127.0.0.1 used as the far end of the network writers.
//  Keep:           accepts, keeps the sockets, never answers (a TLS client stalls in its handshake)
//  CloseAtOnce:    closes every accepted socket right away
//  CloseAfterText: closes the first accepted socket as soon as the received bytes contain closeText
class FakeServer : public QObject
{
public:
    enum Mode { Keep, CloseAtOnce, CloseAfterText };

    QTcpServer server;
    int accepted = 0;
    int peerClosed = 0;
    QByteArray data;
    QByteArray closeText;

    explicit FakeServer(Mode mode = Keep) : m_mode(mode) {}

    bool listenOn(quint16 port = 0)
    {
        connect(&server, &QTcpServer::newConnection, this, [this]() {
            while (server.hasPendingConnections()) {
                QTcpSocket *s = server.nextPendingConnection();
                s->setParent(this);
                ++accepted;
                connect(s, &QTcpSocket::disconnected, this, [this]() { ++peerClosed; });
                connect(s, &QTcpSocket::readyRead, this, [this, s]() {
                    data += s->readAll();
                    if (m_mode == CloseAfterText && !m_closedFirst && data.contains(closeText)) {
                        m_closedFirst = true;
                        s->close();
                    }
                });
                if (m_mode == CloseAtOnce)
                    s->close();
            }
        });
        return server.listen(QHostAddress::LocalHost, port);
    }

    quint16 port() const { return server.serverPort(); }

private:
    Mode m_mode;
    bool m_closedFirst = false;
};

// Gives the tests access to the queue of the writer (the "Connection fail" messages)
class ProbeWriter : public RemoteWriter
{
public:
    using RemoteWriter::RemoteWriter;

    QStringList queuedTexts()
    {
        QMutexLocker ml(&mutex);
        QStringList l;
        for (const LogMessage &m : m_logMessageList)
            l << m.message();
        return l;
    }
};
#endif

class TestRegressionCoverage : public QObject
{
    Q_OBJECT

private:
    QString uniqueName(const QString &prefix) const;
    QString readFile(const QString &path) const;
    void removeIfExists(const QString &path) const;

private Q_SLOTS:
    void initTestCase();
    void test_defaultOverloadPreservesPercentSigns();
    void test_streamPriorityChangeDoesNotRepeatEarlierParts();
    void test_forcedAndMonitorLevelsAreNamed();
    void test_printfMessageCutOnUtf8CharacterBoundary_data();
    void test_printfMessageCutOnUtf8CharacterBoundary();
    void test_streamOperatorsFormatEachType();
    void test_streamOtherTypesUnchanged();
    void test_streamPointersPrintAddresses();
    void test_streamDoublePrecision();
    void test_streamStringTypes();
    void test_isLevelEnabled();
    void test_defaultInstanceNameIsUnql();
    void test_instanceTagCanBeEnabledAndDisabled();
    void test_defaultTagOnlyAffectsNewLoggers();
    void test_twoInstancesKeepDistinctTagsOnSameOutput();
    void test_twoInstancesAlternatingWritesKeepEveryLine();
    void test_threadPoolThreadNamesUseInstanceTag();
    void test_writerConfigEqualityIncludesCompressionAlgo();
    void test_fileWriterWithoutExtensionDoesNotAppendDot();
    void test_priorityOverloadFormatsConsoleOutput();
    void test_refCountUnderflowOnUnattachedWriter();
    void test_removeUnattachedWriterDoesNotDestroyActiveWriter();
    void test_recreateFileLoggerBeforeDeleteLaterCompletes();
    void test_fileRotationStatePreservedAcrossTemporaryLoggers();
    void test_fileWriterWritesUtf8();
    void test_fileWriterKeepsMessagesWhenFileSizeLimitHit();
    void test_fileWriterReopensRemovedLogFile();
    void test_fileWriterReopensRenamedLogFile_data();
    void test_fileWriterReopensRenamedLogFile();
    void test_fileWriterAfterTruncateInPlace();
    void test_fileWriterMarksRestartWithSeparator_data();
    void test_fileWriterMarksRestartWithSeparator();
    void test_setModuleNameKeepsNonAsciiName();
    void test_consoleWriterWritesLocal8Bit();
    void test_getWriterIsNotReservedUntilAttached();
    void test_concurrentCreateFileLoggerSameFileDifferentConfig();
    void test_purgeWhileCreatingFileLoggers();
    void test_streamPartNotBlockedByConsoleOfAnotherThread();
    void test_streamPartAtDisabledLevelIsDropped_data();
    void test_streamPartAtDisabledLevelIsDropped();
    void test_streamDisabledVariantNotConverted();
    void test_streamLevelGuards();
    void test_levelRuleSameForHelperLogAndStream_data();
    void test_levelRuleSameForHelperLogAndStream();
    void test_streamFromThreadsWholeMessagesInOrder();
    void test_consoleLinesWholeFromThreads();
    void test_purgeWhileStreamingToSharedWriter();
    void test_messageHandlerLogsToConsoleLogger();
    void test_getVerbosityLevelWhileOtherThreadsStream();
    void test_writerSettersWhileLoggingAndFlushing();
    void test_setSleepingMilliSecsChangesRunningTimer();
    void test_subSecondIntervalNeverSpins();
    void test_instanceDefaultsChangedWhileCreatingLoggers();
#ifdef ENABLE_UNQL_NETLOG
    void test_tlsWritersUseSslSockets();
    void test_syslogMessageFactoryFormatting();
    void test_rsyslogSeverityMapping();
    void test_rsyslogWriterTransmitsOverUdp();
    void test_rsyslogWriterDormantLifecycleAndPurge();
    void test_rsyslogWriterTransmitsUtf8OverUdp();
    void test_networkWriterTransmitsUtf8OverTcp();
    void test_rsyslogUdpDatagramIsRfc5424();
    void test_rsyslogCustomTimestampFormatStillHasTimestamp();
    void test_rsyslogTimestampIsTimeOfEvent();
    void test_rsyslogTcpUsesOctetCounting();
    void test_rsyslogInvalidFacilityIsReported();
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
    void test_networkWriterTransmitsUtf8OverTls();
    void test_rsyslogTlsUsesOctetCounting();
    void test_tlsWriterChecksConfiguredHostName();
    void test_tlsWriterRejectsHostNameMismatch();
#endif
    void test_tcpDeleteLoggerWithPurgeDeliversQueuedMessage();
    void test_tcpDeleteLoggerDormantDeliversQueuedMessage();
    void test_flushDoesNotWaitForTlsHandshake();
    void test_flushAllWritersDoesNotWaitForTlsHandshake();
    void test_deleteLoggerDoesNotWaitForTlsHandshake();
    void test_fileWriterFlushesWhileTlsHandshakeStalls();
    void test_tlsConnectTimesOutAndRetries();
    void test_tcpWriterConnectsWhenServerStartsLater();
#ifndef Q_OS_WIN
    void test_failedTlsAttemptsAreCountedOnce();
#endif
    void test_tcpWriterReconnectsAfterServerClosed();
    void test_rsyslogTcpDeleteLoggerKeepsSyslogFormat();
#endif
#ifdef ENABLE_UNQL_DBLOG
    void test_dbWriterCreatesTableAndLogsEvents();
    void test_dbWriterDormantLifecycleAndPurge();
    void test_dbWriterMaxSizeSetterWhileLogging();
#endif
};

void TestRegressionCoverage::initTestCase()
{
    // On macOS, Qt's Secure Transport backend imports a TLS server's certificate and private key into the user's
    // login keychain, and every rebuilt test binary must then be allowed to use the key (a system dialog). With this
    // variable Qt uses a temporary keychain instead. It must be set before the first TLS server starts.
    qputenv("QT_SSL_USE_TEMPORARY_KEYCHAIN", "1");
}

QString TestRegressionCoverage::uniqueName(const QString &prefix) const
{
    return QString("%1_%2").arg(prefix).arg(QDateTime::currentMSecsSinceEpoch());
}

QString TestRegressionCoverage::readFile(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Failed opening" << path << ":" << f.errorString();
        return QString();
    }
    return QString::fromUtf8(f.readAll());
}

void TestRegressionCoverage::removeIfExists(const QString &path) const
{
    if (QFile::exists(path)) {
        QVERIFY2(QFile::remove(path), qPrintable(QString("Failed removing %1").arg(path)));
    }
}

void TestRegressionCoverage::test_defaultOverloadPreservesPercentSigns()
{
    const QString fileName = uniqueName("regression_percent") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_percent"), 1);
    Logger *logger = ul->createFileLogger("PercentLogger", fileName, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log("%s", "80%% complete");
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    QVERIFY2(contents.contains("80%% complete"), qPrintable(contents));
    QVERIFY(!contents.contains("80% complete"));

    delete logger;
    removeIfExists(fileName);
}

namespace {
// The messages ("[level] text" after the module name) that a logger with module name i_module wrote, in order.
QStringList messagesOfModule(const QString &i_contents, const QString &i_module)
{
    QStringList result;
    const QRegularExpression re("^\\[[^\\]]*\\] \\[" + QRegularExpression::escape(i_module) + "\\] (\\[[^\\]]*\\] .*)$");
    const QStringList lines = i_contents.split('\n');
    for (const QString &line : lines) {
        const QRegularExpressionMatch m = re.match(line);
        if (m.hasMatch())
            result << m.captured(1);
    }
    return result;
}
}

void TestRegressionCoverage::test_streamPriorityChangeDoesNotRepeatEarlierParts()
{
    const QString fileName = uniqueName("regression_streamprio") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_streamprio"), 1);
    Logger *logger = ul->createFileLogger("StreamPrio", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->setVerbosityAcceptedLevel(UNQL::LOG_DBG_ALL);

    *logger << "alpha" << UNQL::LOG_CRITICAL << "beta" << UNQL::LOG_FATAL << "gamma" << UNQL::eom;
    *logger << UNQL::LOG_WARNING << "w1" << UNQL::LOG_WARNING << "w2" << UNQL::eom;
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "StreamPrio");
    QVERIFY2(messages == (QStringList() << "[INFO] alpha" << "[CRITICAL] beta" << "[FATAL] gamma" << "[WARNING] w1 w2"),
             qPrintable(messages.join(" | ") + "\n" + contents));
    QCOMPARE(contents.count("alpha"), 1);
    QCOMPARE(contents.count("beta"), 1);

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_forcedAndMonitorLevelsAreNamed()
{
    const QString fileName = uniqueName("regression_forced") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_forced"), 1);
    Logger *logger = ul->createFileLogger("ForcedLevels", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->setVerbosityAcceptedLevel(UNQL::LOG_INFO);
    logger->log(UNQL::LOG_FORCED, "f1 %d", 1);
    logger->log(UNQL::LOG_MONITOR, "m1");
    *logger << UNQL::LOG_FORCED << "f2" << UNQL::eom;

    logger->setVerbosityAcceptedLevel(UNQL::LOG_OFF);
    logger->log(UNQL::LOG_INFO, "hidden1");
    *logger << UNQL::LOG_INFO << "hidden2" << UNQL::eom;
    logger->log(UNQL::LOG_FORCED, "f3");
    *logger << UNQL::LOG_FORCED << "f4" << UNQL::eom;

    logger->setVerbosityAcceptedLevel(-1000);
    logger->log(UNQL::LOG_FORCED, "f5");
    *logger << UNQL::LOG_FORCED << "f6" << UNQL::eom;

    logger->setVerbosityAcceptedLevel(UNQL::LOG_INFO);
    logger->setVerbosityDefaultLevel(UNQL::LOG_FORCED);
    logger->log("f7");
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "ForcedLevels");
    const QStringList expected = QStringList() << "[FORCED] f1 1" << "[MONITOR] m1" << "[FORCED] f2" << "[FORCED] f3"
                                               << "[FORCED] f4" << "[FORCED] f5" << "[FORCED] f6" << "[FORCED] f7";
    QVERIFY2(messages == expected, qPrintable(messages.join(" | ") + "\n" + contents));
    QVERIFY(!contents.contains("UNKNOWN"));
    QVERIFY(!contents.contains("hidden"));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_printfMessageCutOnUtf8CharacterBoundary_data()
{
    QTest::addColumn<QByteArray>("character");
    QTest::addColumn<int>("kept");

    const QByteArray e2("\xC3\xA9");
    const QByteArray e3("\xE2\x82\xAC");
    const QByteArray e4("\xF0\x9F\x98\x80");
    const QList<QPair<const char *, QByteArray> > chars = { {"2 bytes", e2}, {"3 bytes", e3}, {"4 bytes", e4} };
    for (const auto &c : chars) {
        // kept == length: the character ends exactly at the limit and is kept whole
        for (int kept = 1; kept <= c.second.size(); ++kept) {
            QTest::newRow(qPrintable(QString("%1, %2 kept").arg(c.first).arg(kept))) << c.second << kept;
        }
    }
}

void TestRegressionCoverage::test_printfMessageCutOnUtf8CharacterBoundary()
{
    QFETCH(QByteArray, character);
    QFETCH(int, kept);

    // log() keeps at most UNQL_ERRMSG_SIZE-2 bytes of the formatted text
    const int limit = UNQL_ERRMSG_SIZE - 2;
    const QByteArray payload = QByteArray(limit - kept, 'a') + character;
    const QString expected = (kept == character.size()) ? QString::fromUtf8(payload)
                                                        : QString(limit - kept, QChar('a'));

    // the rows run within the same millisecond: the row's own numbers keep file and instance names apart
    const QString rowTag = QString("%1_%2").arg(character.size()).arg(kept);
    const QString fileName = uniqueName("regression_utf8cut_" + rowTag) + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_utf8cut_" + rowTag), 1);
    Logger *logger = ul->createFileLogger("Utf8Cut", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", payload.constData());
    logger->log("%s", payload.constData());
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "Utf8Cut");
    QCOMPARE(messages.size(), 2);
    QVERIFY(!contents.contains(QChar(0xFFFD)));
    QVERIFY2(messages.at(0) == "[INFO] " + expected, "log(int, ...) result differs");
    QVERIFY2(messages.at(1) == "[INFO] " + expected, "log(...) result differs");

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamOperatorsFormatEachType()
{
    const QString fileName = uniqueName("regression_streamtypes") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_streamtypes"), 1);
    Logger *logger = ul->createFileLogger("StreamTypes", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    *logger << int(-1) << 2u << -3L << 4UL << qint64(-5) << quint64(6) << 1.5 << true << false << "txt" << 'c'
            << QStringList{"x", "y"} << QVariant(7) << UNQL::eom;
    *logger << QList<int>{1, 2} << UNQL::eom;
    *logger << QSet<int>{3} << UNQL::eom;
    *logger << QMap<QString, int>{{"a", 1}, {"b", 2}} << UNQL::eom;
    *logger << QHash<QString, int>{{"k", 9}} << UNQL::eom;
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "StreamTypes");
    const QStringList expected = QStringList()
        << "[INFO] -1 2 -3 4 -5 6 1.5 true false txt c x y 7"
        << "[INFO] 1 2"
        << "[INFO] 3"
        << "[INFO] [ ( a -> 1 ) ( b -> 2 ) ]"
        << "[INFO] [ ( k -> 9 ) ]";
    QVERIFY2(messages == expected, qPrintable(messages.join(" | ") + "\n" + contents));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamOtherTypesUnchanged()
{
    const QString fileName = uniqueName("regression_streamother") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_streamother"), 1);
    Logger *logger = ul->createFileLogger("StreamOther", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QDateTime dt = QDateTime::fromSecsSinceEpoch(1577934245);
    *logger << dt << UNQL::eom;
    *logger << QStringList{"x"} << UNQL::eom;
    *logger << QList<QString>{"l1", "l2"} << UNQL::eom;
    *logger << QMap<QString, QString>{{"k", "v"}} << UNQL::eom;
    *logger << "literal" << UNQL::eom;
    *logger << QVariant(QString("var")) << UNQL::eom;
    *logger << true << UNQL::eom;
    *logger << 'z' << UNQL::eom;
    *logger << static_cast<unsigned char>(65) << UNQL::eom;
    *logger << short(-7) << UNQL::eom;
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "StreamOther");
    const QStringList expected = QStringList()
        << "[INFO] " + QVariant(dt).toString()
        << "[INFO] x"
        << "[INFO] l1 l2"
        << "[INFO] [ ( k -> v ) ]"
        << "[INFO] literal"
        << "[INFO] var"
        << "[INFO] true"
        << "[INFO] z"
        << "[INFO] 65"
        << "[INFO] -7";
    QVERIFY2(messages == expected, qPrintable(messages.join(" | ") + "\n" + contents));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamPointersPrintAddresses()
{
    const QString fileName = uniqueName("regression_streamptr") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_streamptr"), 1);
    Logger *logger = ul->createFileLogger("StreamPtr", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    int x = 0;
    void *p = &x;
    QObject object;
    const QObject *o = &object;
    const uchar *u = reinterpret_cast<const uchar *>(&x);
    char buf[] = "chars";
    *logger << p << o << u << static_cast<void *>(nullptr) << buf << UNQL::eom;
    *logger << nullptr << UNQL::eom;
    ul->flushAllWriters();

    auto hex = [](const void *v) { return QString::number(reinterpret_cast<quintptr>(v), 16); };
    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "StreamPtr");
    const QStringList expected = QStringList()
        << "[INFO] 0x" + hex(p) + " 0x" + hex(o) + " 0x" + hex(u) + " 0x0 chars"
        << "[INFO] 0x0";
    QVERIFY2(messages == expected, qPrintable(messages.join(" | ") + "\n" + contents));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamDoublePrecision()
{
    const QString fileName = uniqueName("regression_streamdouble") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_streamdouble"), 1);
    Logger *logger = ul->createFileLogger("StreamDouble", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    volatile double a = 0.1;
    volatile double b = 0.2;
    *logger << 1234567.0 << UNQL::eom;
    *logger << 3.14159265 << UNQL::eom;
    *logger << (a + b) << UNQL::eom;
    *logger << 1e20 << UNQL::eom;
    *logger << 1.5 << UNQL::eom;
    *logger << 0.1f << UNQL::eom;
    *logger << 16777216.0f << UNQL::eom;
    *logger << qQNaN() << UNQL::eom;
    *logger << qInf() << UNQL::eom;
    *logger << -2.5 << UNQL::eom;
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "StreamDouble");
    const QStringList expected = QStringList()
        << "[INFO] 1234567" << "[INFO] 3.14159265" << "[INFO] 0.3" << "[INFO] 1e+20" << "[INFO] 1.5"
        << "[INFO] 0.1" << "[INFO] 1.67772e+07" << "[INFO] nan" << "[INFO] inf" << "[INFO] -2.5";
    QVERIFY2(messages == expected, qPrintable(messages.join(" | ") + "\n" + contents));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamStringTypes()
{
    const QString fileName = uniqueName("regression_streamstrings") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_streamstrings"), 1);
    Logger *logger = ul->createFileLogger("StreamStrings", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    // non-ASCII characters are written as escapes: the test source stays ASCII
    *logger << QString("q") << QStringView(u"sv") << QLatin1String("l1") << QChar('c')
            << QByteArray("ba\xC3\xA9") << std::string("ss\xC3\xA9") << std::string_view("sv2")
            << u"u16\u00e9" << QStringLiteral("lit") << (QString("a") + "b") << u'\u00e9' << UNQL::eom;
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "StreamStrings");
    const QString e = QString::fromUtf8("\xC3\xA9");
    const QStringList expected = QStringList()
        << "[INFO] q sv l1 c ba" + e + " ss" + e + " sv2 u16" + e + " lit ab " + e;
    QVERIFY2(messages == expected, qPrintable(messages.join(" | ") + "\n" + contents));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_isLevelEnabled()
{
    const QString fileName = uniqueName("regression_islevel") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_islevel"), 1);
    Logger *logger = ul->createFileLogger("IsLevel", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->setVerbosityAcceptedLevel(UNQL::LOG_INFO);
    QVERIFY(logger->isLevelEnabled(UNQL::LOG_INFO));
    QVERIFY(logger->isLevelEnabled(UNQL::LOG_ERROR));
    QVERIFY(logger->isLevelEnabled(UNQL::LOG_FATAL));
    QVERIFY(logger->isLevelEnabled(UNQL::LOG_FORCED));
    QVERIFY(logger->isLevelEnabled(UNQL::LOG_MONITOR));
    QVERIFY(!logger->isLevelEnabled(UNQL::LOG_DBG));
    QVERIFY(!logger->isLevelEnabled(UNQL::LOG_OFF));

    logger->setVerbosityAcceptedLevel(UNQL::LOG_OFF);
    QVERIFY(!logger->isLevelEnabled(UNQL::LOG_INFO));
    QVERIFY(logger->isLevelEnabled(UNQL::LOG_FORCED));
    QVERIFY(logger->isLevelEnabled(UNQL::LOG_MONITOR));

    logger->setVerbosityAcceptedLevel(-1000);
    QVERIFY(logger->isLevelEnabled(UNQL::LOG_FORCED));
    QVERIFY(!logger->isLevelEnabled(UNQL::LOG_MONITOR));
    QVERIFY(!logger->isLevelEnabled(UNQL::LOG_INFO));

    // a streamed message is in the file exactly when isLevelEnabled() says so
    logger->setVerbosityAcceptedLevel(UNQL::LOG_INFO);
    const int levels[] = { UNQL::LOG_DBG, UNQL::LOG_INFO, UNQL::LOG_FORCED, UNQL::LOG_MONITOR };
    const char *names[] = { "DEBUG", "INFO", "FORCED", "MONITOR" };
    QStringList expected;
    for (int i = 0; i < 4; ++i) {
        *logger << static_cast<UNQL::LogMessagePriorityType>(levels[i]) << "m" << UNQL::eom;
        if (logger->isLevelEnabled(levels[i]))
            expected << QString("[%1] m").arg(names[i]);
    }
    QCOMPARE(expected.size(), 3);
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "IsLevel");
    QVERIFY2(messages == expected, qPrintable(messages.join(" | ") + "\n" + contents));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_priorityOverloadFormatsConsoleOutput()
{
    // Logger::log(int priority, const char*, ...) must apply printf-style
    // formatting before echoing the message to stdout, exactly like the
    // Logger::log(const char*, ...) overload already does. Regression test
    // for a bug where the raw, unformatted format string (still containing
    // e.g. "%d") was sent to the console while the file writer correctly
    // received the formatted text.
    const QString fileName = uniqueName("regression_console_format") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_consolefmt"), 1);
    Logger *logger = ul->createFileLogger("ConsoleFmtLogger", fileName, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->setVerbosityAcceptedLevel(UNQL::LOG_DBG);
    logger->printToStdOut(true);

    std::ostringstream captured;
    std::streambuf *oldBuf = std::cout.rdbuf(captured.rdbuf());
    logger->log(UNQL::LOG_INFO, "SIP call on line %d is now in terminated state", 42);
    std::cout.rdbuf(oldBuf);

    const QString consoleOutput = QString::fromStdString(captured.str());
    QVERIFY2(consoleOutput.contains("SIP call on line 42 is now in terminated state"), qPrintable(consoleOutput));
    QVERIFY2(!consoleOutput.contains("%d"), qPrintable(consoleOutput));

    ul->flushAllWriters();
    const QString fileContents = readFile(fileName);
    QVERIFY2(fileContents.contains("SIP call on line 42 is now in terminated state"), qPrintable(fileContents));

    delete logger;
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_writerConfigEqualityIncludesCompressionAlgo()
{
    WriterConfig wc1;
    WriterConfig wc2;

    wc2.compressionAlgo = 1;

    QVERIFY(wc1 != wc2);

    wc1.compressionAlgo = wc2.compressionAlgo;
    QVERIFY(wc1 == wc2);
}

void TestRegressionCoverage::test_defaultInstanceNameIsUnql()
{
    UniqLogger *ul = UniqLogger::instance();
    QCOMPARE(ul->instanceName(), QString(DEF_UNQL_INSTANCE_NAME));
}

void TestRegressionCoverage::test_instanceTagCanBeEnabledAndDisabled()
{
    const QString fileName = uniqueName("regression_tag_toggle") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    UniqLogger *ul = UniqLogger::instance();
    ul->setDefaultPrintTag(false);

    int ok = UNQL::UnqlErrorNoError;
    Logger *logger = ul->createFileLogger("TaggedLogger", fileName, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "without tag");
    logger->printTag(true);
    logger->log(UNQL::LOG_INFO, "with tag");
    logger->printTag(false);
    logger->log(UNQL::LOG_INFO, "without tag again");
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    QVERIFY2(contents.contains("[UNQL] ["), qPrintable(contents));
    QVERIFY2(contents.contains("with tag"), qPrintable(contents));
    QVERIFY2(contents.contains("without tag"), qPrintable(contents));
    QVERIFY2(contents.contains("without tag again"), qPrintable(contents));
    QVERIFY2(contents.indexOf("[UNQL] [") < contents.indexOf("with tag"), qPrintable(contents));

    const QStringList lines = contents.split('\n', Qt::SkipEmptyParts);
    QVERIFY(lines.count() >= 3);
    QVERIFY2(!lines.at(lines.count() - 3).startsWith("[UNQL] "), qPrintable(lines.at(lines.count() - 3)));
    QVERIFY2(lines.at(lines.count() - 2).startsWith("[UNQL] "), qPrintable(lines.at(lines.count() - 2)));
    QVERIFY2(!lines.at(lines.count() - 1).startsWith("[UNQL] "), qPrintable(lines.at(lines.count() - 1)));

    delete logger;
    ul->setDefaultPrintTag(false);
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_defaultTagOnlyAffectsNewLoggers()
{
    const QString fileName1 = uniqueName("regression_default_tag_old") + ".log";
    const QString fileName2 = uniqueName("regression_default_tag_new") + ".log";
    removeIfExists(fileName1);
    removeIfExists(fileName2);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_default_tag"), 1);
    ul->setDefaultPrintTag(false);

    int ok1 = UNQL::UnqlErrorNoError;
    Logger *logger1 = ul->createFileLogger("LoggerOne", fileName1, wc, ok1);
    QCOMPARE(ok1, UNQL::UnqlErrorNoError);
    QVERIFY(!logger1->tagPrintingEnabled());

    ul->setDefaultPrintTag(true);

    int ok2 = UNQL::UnqlErrorNoError;
    Logger *logger2 = ul->createFileLogger("LoggerTwo", fileName2, wc, ok2);
    QCOMPARE(ok2, UNQL::UnqlErrorNoError);
    QVERIFY(logger2->tagPrintingEnabled());
    QVERIFY(!logger1->tagPrintingEnabled());

    logger1->log(UNQL::LOG_INFO, "old logger");
    logger2->log(UNQL::LOG_INFO, "new logger");
    ul->flushAllWriters();

    const QString contents1 = readFile(fileName1);
    const QString contents2 = readFile(fileName2);
    QVERIFY2(!contents1.contains("[UL_default_tag"), qPrintable(contents1));
    QVERIFY2(contents2.contains("[UL_default_tag"), qPrintable(contents2));

    delete logger1;
    delete logger2;
    ul->setDefaultPrintTag(false);
    removeIfExists(fileName1);
    removeIfExists(fileName2);
}

void TestRegressionCoverage::test_twoInstancesKeepDistinctTagsOnSameOutput()
{
    const QString fileName = uniqueName("regression_two_instance_tags") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    const QString instanceName1 = uniqueName("UL_alpha");
    const QString instanceName2 = uniqueName("UL_beta");

    UniqLogger *ul1 = UniqLogger::instance(instanceName1, 1);
    UniqLogger *ul2 = UniqLogger::instance(instanceName2, 1);
    ul1->setDefaultPrintTag(true);
    ul2->setDefaultPrintTag(true);

    int ok1 = UNQL::UnqlErrorNoError;
    int ok2 = UNQL::UnqlErrorNoError;
    Logger *logger1 = ul1->createFileLogger("LoggerAlpha", fileName, wc, ok1);
    Logger *logger2 = ul2->createFileLogger("LoggerBeta", fileName, wc, ok2);

    QCOMPARE(ok1, UNQL::UnqlErrorNoError);
    QCOMPARE(ok2, UNQL::UnqlErrorNoError);
    QVERIFY(logger1->tagPrintingEnabled());
    QVERIFY(logger2->tagPrintingEnabled());

    logger1->log(UNQL::LOG_INFO, "message from alpha");
    logger2->log(UNQL::LOG_INFO, "message from beta");
    ul1->flushAllWriters();
    ul2->flushAllWriters();

    const QString contents = readFile(fileName);
    const QString expectedAlpha = "[" + instanceName1 + "] [";
    const QString expectedBeta = "[" + instanceName2 + "] [";

    QVERIFY2(contents.contains(expectedAlpha), qPrintable(contents));
    QVERIFY2(contents.contains(expectedBeta), qPrintable(contents));
    QVERIFY2(contents.contains("message from alpha"), qPrintable(contents));
    QVERIFY2(contents.contains("message from beta"), qPrintable(contents));

    const QStringList lines = contents.split('\n', Qt::SkipEmptyParts);
    bool foundAlpha = false;
    bool foundBeta = false;
    for (const QString &line : lines) {
        if (line.contains("message from alpha")) {
            QVERIFY2(line.startsWith("[" + instanceName1 + "] "), qPrintable(line));
            foundAlpha = true;
        }
        if (line.contains("message from beta")) {
            QVERIFY2(line.startsWith("[" + instanceName2 + "] "), qPrintable(line));
            foundBeta = true;
        }
    }

    QVERIFY2(foundAlpha, qPrintable(contents));
    QVERIFY2(foundBeta, qPrintable(contents));

    delete logger1;
    delete logger2;
    ul1->setDefaultPrintTag(false);
    ul2->setDefaultPrintTag(false);
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_twoInstancesAlternatingWritesKeepEveryLine()
{
    // On Windows, Qt's Append moves to the end only when the file is opened, so two writers on one file
    // overwrite each other unless each write goes to the end of the file.
    const QString fileName = uniqueName("regression_two_instance_append") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    UniqLogger *ulA = UniqLogger::instance(uniqueName("UL_append_a"), 1);
    UniqLogger *ulB = UniqLogger::instance(uniqueName("UL_append_b"), 1);

    int okA = UNQL::UnqlErrorNoError;
    int okB = UNQL::UnqlErrorNoError;
    Logger *loggerA = ulA->createFileLogger("AppendA", fileName, wc, okA);
    Logger *loggerB = ulB->createFileLogger("AppendB", fileName, wc, okB);
    QCOMPARE(okA, UNQL::UnqlErrorNoError);
    QCOMPARE(okB, UNQL::UnqlErrorNoError);

    for (int i = 0; i < 50; ++i) {
        loggerA->log(UNQL::LOG_INFO, "alpha line %03d end", i);
        ulA->flushAllWriters();
        loggerB->log(UNQL::LOG_INFO, "beta line %03d end", i);
        ulB->flushAllWriters();
    }

    QFile file(fileName);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray raw = file.readAll();
    file.close();

    for (int i = 0; i < 50; ++i) {
        const QByteArray alpha = QString("alpha line %1 end").arg(i, 3, 10, QChar('0')).toUtf8();
        const QByteArray beta = QString("beta line %1 end").arg(i, 3, 10, QChar('0')).toUtf8();
        QVERIFY2(raw.count(alpha) == 1, qPrintable(QString("missing or repeated '%1' in:\n%2")
                                                        .arg(QString::fromUtf8(alpha), QString::fromUtf8(raw))));
        QVERIFY2(raw.count(beta) == 1, qPrintable(QString("missing or repeated '%1' in:\n%2")
                                                       .arg(QString::fromUtf8(beta), QString::fromUtf8(raw))));
    }

    const QRegularExpression lineRe("\\[INFO\\] (alpha|beta) line \\d{3} end$");
    const QList<QByteArray> lines = raw.split('\n');
    // each message ends with "\r\n" on Windows and "\n" elsewhere (the library's own multi-line messages, such as the
    // writer configuration, have bare "\n" inside them, so only the lines of this test are checked)
#ifdef Q_OS_WIN
    const bool expectCr = true;
#else
    const bool expectCr = false;
#endif
    for (QByteArray line : lines) {
        const bool hasCr = line.endsWith('\r');
        if (hasCr)
            line.chop(1);
        if (line.contains(" line ") && (line.contains("alpha") || line.contains("beta"))) {
            QVERIFY2(lineRe.match(QString::fromUtf8(line)).hasMatch(), line.constData());
            QVERIFY2(hasCr == expectCr, line.constData());
        }
    }
    QVERIFY(!raw.contains("\r\r"));

    delete loggerA;
    delete loggerB;
    ulA->purgeUnusedWriters();
    ulB->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_threadPoolThreadNamesUseInstanceTag()
{
    const QString instanceName = uniqueName("UL_threads");
    UniqLogger *ul = UniqLogger::instance(instanceName, 2);

    const auto threads = ul->findChildren<QThread*>();
    QCOMPARE(threads.count(), 2);

    QSet<QString> names;
    for (QThread *thread : threads) {
        names.insert(thread->objectName());
    }

    const QSet<QString> expectedNames = {
        instanceName + "_LOGW T_0",
        instanceName + "_LOGW T_1"
    };

    QCOMPARE(names, expectedNames);
}

void TestRegressionCoverage::test_fileWriterWithoutExtensionDoesNotAppendDot()
{
    const QString fileName = uniqueName("regression_no_extension");
    const QString dottedFileName = fileName + ".";

    removeIfExists(fileName);
    removeIfExists(dottedFileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_noext"), 1);
    Logger *logger = ul->createFileLogger("NoExtensionLogger", fileName, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "message");
    ul->flushAllWriters();

    QVERIFY2(QFileInfo::exists(fileName), qPrintable(QString("Expected file missing: %1").arg(fileName)));
#ifdef Q_OS_WIN
    // Windows drops a trailing dot from a file name when a file is opened or looked up, so "name." and "name" are the same
    // file there and QFileInfo::exists(dottedFileName) finds the correct file "name". The folder listing gives the names
    // the files really have.
    const QStringList files = QDir::current().entryList(QDir::Files | QDir::Hidden);
    QVERIFY2(files.contains(fileName), qPrintable(QString("Expected file not listed: %1").arg(fileName)));
    QVERIFY2(!files.contains(dottedFileName), qPrintable(QString("Unexpected dotted file listed: %1").arg(dottedFileName)));
#else
    QVERIFY2(!QFileInfo::exists(dottedFileName), qPrintable(QString("Unexpected dotted file exists: %1").arg(dottedFileName)));
#endif
    // The writer logs the name it computed, before the file system sees it: this catches an added dot on every platform,
    // also on Windows, where the dot would be dropped when the file is created.
    const QString contents = readFile(fileName);
    const QRegularExpressionMatch opened = QRegularExpression("Opened logfile (.*) for writing").match(contents);
    QVERIFY2(opened.hasMatch(), qPrintable(QString("No \"Opened logfile\" line in: %1").arg(contents)));
    const QString openedName = opened.captured(1);
    QVERIFY2(openedName == fileName || openedName.endsWith("/" + fileName),
             qPrintable(QString("The writer opened %1 instead of %2").arg(openedName, fileName)));

    delete logger;
    removeIfExists(fileName);
    removeIfExists(dottedFileName);
}

void TestRegressionCoverage::test_refCountUnderflowOnUnattachedWriter()
{
    const QString fileName = uniqueName("regression_refcount_underflow") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_underflow"), 1);

    // 1. getFileWriter registers fw in m_DevicesMap with refcount = 0
    LogWriter &fw = ul->getFileWriter(fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> fwGuard(&fw);

    Logger *unattached = ul->createDummyLogger("Unattached", wc);
    Logger *logger1 = ul->createDummyLogger("Logger1", wc);
    Logger *logger2 = ul->createDummyLogger("Logger2", wc);

    // 2. Removing fw from a logger it was never attached to returns -1,
    //    and must NOT decrement refcount from 0 to -1.
    QCOMPARE(ul->removeWriterFromLogger(unattached, fw), -1);

    // 3. Attach fw to two active loggers (logger1 and logger2).
    //    True refcount must be 2 (not 1 due to earlier underflow to -1).
    QCOMPARE(ul->addWriterToLogger(logger1, fw), 0);
    QCOMPARE(ul->addWriterToLogger(logger2, fw), 0);

    // 4. Delete only logger2; logger1 is STILL attached to fw (refcount == 2).
    delete logger2;
    ul->purgeUnusedWriters(); // Must NOT purge fw because logger1 is still attached (refcount == 2)
    QTest::qWait(100);

    const bool writerSurvivedWhileLogger1Active = !fwGuard.isNull();
    bool logger1StillWritesToFile = false;
    bool writerPurgedWhenDormant = false;
    if (writerSurvivedWhileLogger1Active) {
        logger1->log(UNQL::LOG_INFO, "logger1 still active after logger2 deleted");
        logger1->flush();
        logger1StillWritesToFile = readFile(fileName).contains("logger1 still active after logger2 deleted");
        delete logger1; // fw transitions to dormant (refcount == 1)
        ul->purgeUnusedWriters();
        QTest::qWait(100);
        writerPurgedWhenDormant = fwGuard.isNull();
    }
    delete unattached;
    QTest::qWait(100);
    removeIfExists(fileName);

    QVERIFY2(writerSurvivedWhileLogger1Active,
             "FileWriter was prematurely destroyed while logger1 was still attached because refcount underflowed");
    QVERIFY2(logger1StillWritesToFile,
             "FileWriter stopped logging for active logger1 after logger2 was deleted");
    QVERIFY2(writerPurgedWhenDormant,
             "Dormant FileWriter (refcount == 1) was not destroyed by purgeUnusedWriters()");
}

void TestRegressionCoverage::test_removeUnattachedWriterDoesNotDestroyActiveWriter()
{
    const QString fileName = uniqueName("regression_remove_unattached") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rem_unattached"), 1);

    Logger *logger1 = ul->createFileLogger("ActiveOwner", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    LogWriter &fw = ul->getFileWriter(fileName, wc, ok);
    QPointer<LogWriter> fwGuard(&fw);

    Logger *logger2 = ul->createDummyLogger("UnrelatedLogger", wc);

    // fw is NOT attached to logger2: removeWriterFromLogger must fail with -1
    // and must NOT unregister/deactivate fw (which is still owned by logger1 with refcount == 2).
    const int res = ul->removeWriterFromLogger(logger2, fw);
    QCOMPARE(res, -1);

    ul->purgeUnusedWriters(); // If refcount had been decremented to 1, purgeUnusedWriters() would destroy fw!
    QTest::qWait(100);

    const bool writerStillAlive = !fwGuard.isNull();
    bool logger1StillWritesToFile = false;
    if (writerStillAlive) {
        logger1->log(UNQL::LOG_INFO, "still logging safely on logger1");
        logger1->flush();
        logger1StillWritesToFile = readFile(fileName).contains("still logging safely on logger1");
        delete logger1;
    }
    delete logger2;
    QTest::qWait(100);
    removeIfExists(fileName);

    QVERIFY2(writerStillAlive,
             "Failed removeWriterFromLogger(logger2, fw) destroyed FileWriter still in use by logger1");
    QVERIFY2(logger1StillWritesToFile,
             "Failed removeWriterFromLogger(logger2, fw) broke logging for active owner logger1");
}

void TestRegressionCoverage::test_recreateFileLoggerBeforeDeleteLaterCompletes()
{
    const QString fileName = uniqueName("regression_deletelater_race") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_race"), 1);

    Logger *logger1 = ul->createFileLogger("TempLogger1", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger1->log(UNQL::LOG_INFO, "message from TempLogger1");

    LogWriter &fw1 = ul->getFileWriter(fileName, wc, ok);
    QPointer<LogWriter> fw1Guard(&fw1);

    // Deterministically hold the worker thread event loop so that DeferredDelete
    // from deleteLater() is still pending when TempLogger2 opens the same file.
    QSemaphore workerEntered;
    QSemaphore allowWorkerToProceed;
    QMetaObject::invokeMethod(&fw1, [&]() {
        workerEntered.release();
        allowWorkerToProceed.tryAcquire(1, 1000);
    }, Qt::QueuedConnection);

    QVERIFY(workerEntered.tryAcquire(1, 1000));

    // Destroy the last logger on fileName and immediately create a new one on the same file
    delete logger1;
    Logger *logger2 = ul->createFileLogger("TempLogger2", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger2->log(UNQL::LOG_INFO, "message from TempLogger2");

    LogWriter &fw2 = ul->getFileWriter(fileName, wc, ok);
    const bool twoDistinctWritersAliveOnSameFile = (!fw1Guard.isNull() && (&fw1 != &fw2));

    allowWorkerToProceed.release();
    QTest::qWait(100);

    logger2->flush();
    delete logger2;
    QTest::qWait(100);
    removeIfExists(fileName);

    QVERIFY2(!twoDistinctWritersAliveOnSameFile,
             "Two distinct FileWriter instances were simultaneously alive on the same file due to deleteLater() race");
}

void TestRegressionCoverage::test_fileRotationStatePreservedAcrossTemporaryLoggers()
{
    const QString baseName = uniqueName("regression_rot_state");
    const QString file0 = baseName + ".log";
    const QString file1 = baseName + "-1.log";
    const QString file2 = baseName + "-2.log";
    removeIfExists(file0);
    removeIfExists(file1);
    removeIfExists(file2);

    WriterConfig wc;
    wc.writerFlushSecs = 60;
    wc.maxFileSize = 1; // 1 MB
    wc.maxFileNum = 2;  // Keep at most 2 files
    wc.rotationPolicy = UNQL::HigherNumbersNewer;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rot_state"), 1);

    const QByteArray chunk(1000, 'A'); // 1 KB per log line

    // 1. First temporary logger writes > 1 MB and rotates from file0 to file1
    Logger *logger1 = ul->createFileLogger("RTP_Call1", file0, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    for (int i = 0; i < 1100; ++i) {
        logger1->log(UNQL::LOG_INFO, "%s", chunk.constData());
    }
    logger1->flush();

    QVERIFY2(QFileInfo::exists(file0), qPrintable(file0));
    QVERIFY2(QFileInfo::exists(file1), qPrintable(file1));

    // Destroy the temporary logger (e.g. end of Call 1)
    delete logger1;
    QTest::qWait(100);

    // 2. Second temporary logger opens the same base file (e.g. Call 2)
    Logger *logger2 = ul->createFileLogger("RTP_Call2", file0, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger2->log(UNQL::LOG_INFO, "CALL2_MARKER_LINE");
    for (int i = 0; i < 1100; ++i) {
        logger2->log(UNQL::LOG_INFO, "%s", chunk.constData());
    }
    logger2->flush();

    const QString file1Contents = readFile(file1);
    const bool call2WroteToFile1 = file1Contents.contains("CALL2_MARKER_LINE");
    const bool file2Created = QFileInfo::exists(file2);
    const bool oldestFile0Removed = !QFileInfo::exists(file0);

    delete logger2;
    QTest::qWait(100);
    removeIfExists(file0);
    removeIfExists(file1);
    removeIfExists(file2);

    QVERIFY2(call2WroteToFile1,
             "Temporary logger recreation lost m_rotationCurFileNumber and reset output back to file 0 instead of file -1");
    QVERIFY2(file2Created,
             "Second rotation did not advance to file -2");
    QVERIFY2(oldestFile0Removed,
             "Temporary logger recreation lost m_lastUsedFilenames and failed to remove oldest rotated file0");
}

void TestRegressionCoverage::test_fileWriterWritesUtf8()
{
    const QString fileName = uniqueName("regression_utf8_file") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_utf8_file"), 1);
    Logger *logger = ul->createFileLogger("Utf8Logger", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QByteArray sample = sampleUtf8();
    logger->log(UNQL::LOG_INFO, "%s", sample.constData());
    *logger << UNQL::LOG_INFO << "stream: " << QString::fromUtf8(sample) << UNQL::EOM;
    logger->log(UNQL::LOG_INFO, "ascii only line 123");
    ul->flushAllWriters();

    const QByteArray raw = readRaw(fileName);
    QVERIFY2(raw.contains(sample), raw.toHex(' ').constData());
    QVERIFY2(raw.contains(QByteArray("stream: ")), raw.toHex(' ').constData());
    QVERIFY2(raw.count(sample) >= 2, raw.toHex(' ').constData());
    QVERIFY2(!raw.startsWith("\xEF\xBB\xBF"), "unexpected BOM");
    QVERIFY(raw.contains(QByteArray("ascii only line 123")));
    QVERIFY2(!raw.contains(QByteArray("\xE8" " ")), "Latin-1 encoded e-grave found");

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

#ifdef Q_OS_UNIX
// Restores the soft file size limit and the SIGXFSZ disposition, also when a check of the test fails
struct FileSizeLimitGuard
{
    struct rlimit m_old;
    void (*m_oldHandler)(int);
    bool m_active;
    FileSizeLimitGuard() : m_oldHandler(SIG_DFL), m_active(false) { m_old.rlim_cur = 0; m_old.rlim_max = 0; }
    bool limit(rlim_t i_bytes)
    {
        if (!m_active) {
            if (getrlimit(RLIMIT_FSIZE, &m_old) != 0)
                return false;
            m_oldHandler = std::signal(SIGXFSZ, SIG_IGN);
            m_active = true;
        }
        struct rlimit rl = m_old;
        rl.rlim_cur = i_bytes;
        return setrlimit(RLIMIT_FSIZE, &rl) == 0;
    }
    void restore()
    {
        if (!m_active)
            return;
        setrlimit(RLIMIT_FSIZE, &m_old);
        std::signal(SIGXFSZ, m_oldHandler);
        m_active = false;
    }
    ~FileSizeLimitGuard() { restore(); }
};
#endif

void TestRegressionCoverage::test_fileWriterKeepsMessagesWhenFileSizeLimitHit()
{
#ifndef Q_OS_UNIX
    QSKIP("needs setrlimit(RLIMIT_FSIZE)");
#else
    const QString fileName = uniqueName("regression_fsize") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_fsize"), 1);
    Logger *logger = ul->createFileLogger("FsizeLogger", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "first");
    ul->flushAllWriters();
    QVERIFY(readFile(fileName).contains("first"));

    const QString longLine = QString(100, QChar('Z'));
    {
        FileSizeLimitGuard guard;
        QVERIFY(guard.limit(QFileInfo(fileName).size() + 10));
        logger->log(UNQL::LOG_INFO, "%s", qPrintable(longLine));
        ul->flushAllWriters();
        QVERIFY2(!readFile(fileName).contains(longLine), "the line is in the file although the limit was hit");
        guard.restore();
    }
    ul->flushAllWriters();
    const QString content = readFile(fileName);
    QCOMPARE(content.count(longLine), 1);
    QVERIFY(content.contains("first"));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
#endif
}

void TestRegressionCoverage::test_fileWriterReopensRemovedLogFile()
{
#ifndef Q_OS_UNIX
    QSKIP("a file open on Windows cannot be removed");
#else
    const QString fileName = uniqueName("regression_removed") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_removed"), 1);
    Logger *logger = ul->createFileLogger("RemovedLogger", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "before");
    ul->flushAllWriters();
    QVERIFY(QFile::remove(fileName));
    logger->log(UNQL::LOG_INFO, "after");
    ul->flushAllWriters();
    QVERIFY2(QFile::exists(fileName), "the removed log file was not created again");
    QVERIFY(readFile(fileName).contains("after"));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
#endif
}

void TestRegressionCoverage::test_fileWriterReopensRenamedLogFile_data()
{
    QTest::addColumn<bool>("createNew");
    QTest::newRow("renamed, no new file") << false;
    QTest::newRow("renamed, new empty file (logrotate create)") << true;
}

void TestRegressionCoverage::test_fileWriterReopensRenamedLogFile()
{
#ifndef Q_OS_UNIX
    QSKIP("a file open on Windows cannot be renamed");
#else
    QFETCH(bool, createNew);
    const QString fileName = uniqueName(createNew ? "regression_renamed_new" : "regression_renamed") + ".log";
    const QString rotated = fileName + ".1";
    removeIfExists(fileName);
    removeIfExists(rotated);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName(createNew ? "UL_renamed_new" : "UL_renamed"), 1);
    Logger *logger = ul->createFileLogger("RenamedLogger", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "before");
    ul->flushAllWriters();
    QVERIFY(QFile::rename(fileName, rotated));
    if (createNew) {
        QFile f(fileName);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
    }
    logger->log(UNQL::LOG_INFO, "after");
    ul->flushAllWriters();
    QVERIFY(QFile::exists(fileName));
    QVERIFY2(readFile(fileName).contains("after"), "the line is not in the file at the name");
    QVERIFY2(!readFile(rotated).contains("after"), "the line went to the renamed file");

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
    removeIfExists(rotated);
#endif
}

void TestRegressionCoverage::test_fileWriterMarksRestartWithSeparator_data()
{
    QTest::addColumn<bool>("exists");
    QTest::addColumn<QByteArray>("before"); // the content of the file before the writer opens it
    QTest::newRow("last line ended") << true << QByteArray("earlier run line\n");
    QTest::newRow("last line cut by a crash") << true << QByteArray("earlier run line cut");
    QTest::newRow("empty file") << true << QByteArray();
    QTest::newRow("new file") << false << QByteArray();
}

void TestRegressionCoverage::test_fileWriterMarksRestartWithSeparator()
{
    // A file writer that opens a log file holding text the first time writes a newline and a separator line before
    // the messages of this run. A second logger on the same writer, or the writer woken up after its last logger was
    // deleted, does not write it again; a new writer for the file (after purgeUnusedWriters()) does.
    QFETCH(bool, exists);
    QFETCH(QByteArray, before);
#ifdef Q_OS_WIN
    const QByteArray eol("\r\n");
#else
    const QByteArray eol("\n");
#endif
    const QByteArray separator = QByteArray(80, '=');
    const QString fileName = uniqueName("regression_restart_separator") + ".log";
    removeIfExists(fileName);
    if (exists) {
        QFile f(fileName);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(before);
        f.close();
    }
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_restart_separator"), 1);
    Logger *first = ul->createFileLogger("Restart", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    *first << "message of this run" << UNQL::eom;
    Logger *second = ul->createFileLogger("Restart2", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    *second << "message of a second logger" << UNQL::eom;
    first->flush();
    delete first;
    delete second; // the writer is dormant
    Logger *again = ul->createFileLogger("Restart", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    *again << "message after the writer woke up" << UNQL::eom;
    again->flush();

    QFile f(fileName);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray content = f.readAll();
    f.close();
    QVERIFY(content.contains("message after the writer woke up"));
    if (before.isEmpty()) {
        QVERIFY2(!content.contains(separator), content.constData());
    } else {
        QVERIFY2(content.startsWith(before + eol + separator + eol), content.constData());
        QCOMPARE(content.count(separator), 1);
    }

    // a new writer for the file: the file holds text now
    delete again;
    ul->purgeUnusedWriters();
    Logger *next = ul->createFileLogger("Restart", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    *next << "message of a new writer" << UNQL::eom;
    next->flush();
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray after = f.readAll();
    f.close();
    QCOMPARE(after.count(separator), before.isEmpty() ? 1 : 2);
    QVERIFY(after.indexOf(separator, content.size()) >= 0);
    QVERIFY(after.indexOf("message of a new writer") > after.lastIndexOf(separator));

    delete next;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_fileWriterAfterTruncateInPlace()
{
    const QString fileName = uniqueName("regression_truncate") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_truncate"), 1);
    Logger *logger = ul->createFileLogger("TruncateLogger", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "before");
    ul->flushAllWriters();
    QVERIFY(QFile::resize(fileName, 0));
    logger->log(UNQL::LOG_INFO, "after");
    ul->flushAllWriters();

    const QByteArray raw = readRaw(fileName);
    QVERIFY2(!raw.contains('\0'), "NUL bytes in the file");
    QVERIFY(!raw.contains("before"));
    const QList<QByteArray> lines = raw.split('\n');
    QVERIFY(!lines.isEmpty());
    QVERIFY2(lines.first().contains("after"), raw.constData());

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_setModuleNameKeepsNonAsciiName()
{
    const QString fileName = uniqueName("regression_utf8_rename") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_utf8_rename"), 1);
    Logger *logger = ul->createFileLogger("OldName", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QByteArray newName("Caff" "\xC3\xA8");
    logger->setModuleName(QString::fromUtf8(newName));
    logger->log(UNQL::LOG_INFO, "after rename");
    ul->flushAllWriters();

    const QByteArray raw = readRaw(fileName);
    QVERIFY2(raw.contains("Changing logger name from OldName to " + newName), raw.toHex(' ').constData());
    QVERIFY2(!raw.contains(QByteArray("\xEF\xBF\xBD")), "U+FFFD found");

    bool lineHasNewName = false;
    const QList<QByteArray> lines = raw.split('\n');
    for (const QByteArray &line : lines) {
        if (line.contains("after rename") && line.contains(newName)) lineHasNewName = true;
    }
    QVERIFY2(lineHasNewName, raw.toHex(' ').constData());

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_consoleWriterWritesLocal8Bit()
{
    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_utf8_console"), 1);
    Logger *logger = ul->createConsoleLogger(uniqueName("Utf8Console"), UNQL::ConsoleColorScheme(), wc);
    QVERIFY(logger != nullptr);

    const QByteArray sample = sampleUtf8();
    logger->log(UNQL::LOG_INFO, "%s", sample.constData());

    std::ostringstream captured;
    {
        CerrRedirect guard(captured.rdbuf());
        ul->flushAllWriters();
    }

    const QByteArray out = QByteArray::fromStdString(captured.str());
    const QByteArray expected = QString::fromUtf8(sample).toLocal8Bit();
    QVERIFY2(out.contains(expected), out.toHex(' ').constData());

    delete logger;
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_getWriterIsNotReservedUntilAttached()
{
    // Documents the public window that stays: getFileWriter() returns a writer that nothing uses yet, so purgeUnusedWriters()
    // may delete it (createFileLogger() has no such window).
    const QString fileName = uniqueName("regression_not_reserved") + ".log";
    removeIfExists(fileName);

    WriterConfig wc;
    wc.writerFlushSecs = 60;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_not_reserved"), 1);

    LogWriter &w = ul->getFileWriter(fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> p(&w);
    ul->purgeUnusedWriters();
    QTRY_VERIFY(p.isNull());
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_concurrentCreateFileLoggerSameFileDifferentConfig()
{
    // Two threads create a logger on the same file with two different configurations at the same time: exactly one of
    // them must get the file with its configuration, the other must be told that the configurations are incompatible.
    const int iterations = 100;
    WriterConfig cfgA;
    cfgA.writerFlushSecs = 5;
    WriterConfig cfgB;
    cfgB.writerFlushSecs = 7;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_same_file"), 2);

    const QString prefix = uniqueName("regression_same_file");
    int bad = 0;
    QString firstBad;
    QStringList files;
    for (int i = 0; i < iterations; ++i) {
        const QString fileName = QString("%1_%2.log").arg(prefix).arg(i);
        files << fileName;
        removeIfExists(fileName);

        std::atomic<int> arrived(0);
        int okA = UNQL::UnqlErrorNoError;
        int okB = UNQL::UnqlErrorNoError;
        Logger *loggerA = nullptr;
        Logger *loggerB = nullptr;
        std::thread tA([&]() {
            ++arrived;
            while (arrived.load() < 2) {}
            loggerA = ul->createFileLogger("A", fileName, cfgA, okA);
        });
        std::thread tB([&]() {
            ++arrived;
            while (arrived.load() < 2) {}
            loggerB = ul->createFileLogger("B", fileName, cfgB, okB);
        });
        tA.join();
        tB.join();

        const bool aWon = (okA == UNQL::UnqlErrorNoError);
        const bool bWon = (okB == UNQL::UnqlErrorNoError);
        bool good = (aWon != bWon);
        if (aWon && okB != UNQL::UnqlErrorWriterConfigIncompatible)
            good = false;
        if (bWon && okA != UNQL::UnqlErrorWriterConfigIncompatible)
            good = false;
        if (good) {
            int ok = UNQL::UnqlErrorNoError;
            const WriterConfig &winner = aWon ? cfgA : cfgB;
            // the refcount is 2 or more: this call does not change the configuration
            LogWriter &w = ul->getFileWriter(fileName, winner, ok);
            if (!(w.getWriterConfig() == winner))
                good = false;
        }
        if (!good) {
            ++bad;
            if (firstBad.isEmpty())
                firstBad = QString("iteration %1: okA=%2 okB=%3").arg(i).arg(okA).arg(okB);
        }
        delete loggerA;
        delete loggerB;
    }
    ul->purgeUnusedWriters();
    qInfo() << "iterations with a wrong outcome:" << bad << firstBad;
    for (const QString &f : files)
        QFile::remove(f);
    QVERIFY2(bad == 0, qPrintable(QString("%1 of %2 iterations: %3").arg(bad).arg(iterations).arg(firstBad)));
}

void TestRegressionCoverage::test_purgeWhileCreatingFileLoggers()
{
    // One thread creates, uses and deletes loggers on new files while another one purges the dormant writers all the time:
    // no writer may be deleted under the thread that is creating a logger (a workload for AddressSanitizer), and the line
    // logged on each file must be written before its writer is purged.
    const int iterations = 200;
    WriterConfig wc;
    wc.writerFlushSecs = 60;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_purge_race"), 2);

    const QString prefix = uniqueName("regression_purge_race");
    QStringList files;
    for (int i = 0; i < iterations; ++i)
        files << QString("%1_%2.log").arg(prefix).arg(i);
    for (const QString &f : files)
        removeIfExists(f);

    std::atomic<bool> done(false);
    std::atomic<int> failures(0);
    std::thread creator([&]() {
        for (int i = 0; i < iterations; ++i) {
            int ok = UNQL::UnqlErrorNoError;
            Logger *l = ul->createFileLogger("P", files.at(i), wc, ok);
            if (!l) {
                ++failures;
                continue;
            }
            l->log(UNQL::LOG_INFO, "line %d", i);
            delete l;
        }
        done = true;
    });
    std::thread purger([&]() {
        while (!done.load()) {
            ul->purgeUnusedWriters();
            std::this_thread::yield();
        }
    });
    creator.join();
    purger.join();
    ul->purgeUnusedWriters();
    QTest::qWait(200); // the deleteLater() of the purged writers

    QCOMPARE(failures.load(), 0);
    int missing = 0;
    QString firstMissing;
    for (int i = 0; i < iterations; ++i) {
        const QString expected = QString("line %1").arg(i);
        if (!readFile(files.at(i)).contains(expected)) {
            ++missing;
            if (firstMissing.isEmpty())
                firstMissing = files.at(i);
        }
    }
    for (const QString &f : files)
        QFile::remove(f);
    QVERIFY2(missing == 0, qPrintable(QString("%1 files without their line, first: %2").arg(missing).arg(firstMissing)));
}

// A type that QVariant converts to a string through a registered converter that counts its calls
struct UnqlCountedConversion
{
    int value = 0;
};
Q_DECLARE_METATYPE(UnqlCountedConversion)

namespace {
std::atomic<int> g_conversionCalls(0);

// Installs a Qt message handler for its lifetime and restores the previous one. It keeps the messages it saw and,
// for a message that contains the blocking token, signals g_printing and waits on g_release (up to 10 s).
class MessageCapture
{
public:
    explicit MessageCapture(const QString &i_blockToken = QString(), QSemaphore *i_printing = nullptr,
                            QSemaphore *i_release = nullptr)
    {
        s_blockToken = i_blockToken;
        s_printing = i_printing;
        s_release = i_release;
        s_messages.clear();
        m_previous = qInstallMessageHandler(&MessageCapture::handler);
    }
    ~MessageCapture()
    {
        qInstallMessageHandler(m_previous);
        s_printing = nullptr;
        s_release = nullptr;
    }
    QStringList messages() const
    {
        QMutexLocker lock(&s_mutex);
        return s_messages;
    }
    bool contains(const QString &i_text) const
    {
        return messages().join('\n').contains(i_text);
    }

private:
    static void handler(QtMsgType, const QMessageLogContext &, const QString &i_msg)
    {
        {
            QMutexLocker lock(&s_mutex);
            s_messages << i_msg;
        }
        if (!s_blockToken.isEmpty() && i_msg.contains(s_blockToken) && s_printing && s_release) {
            s_printing->release();
            s_release->tryAcquire(1, 10000);
        }
    }

    QtMessageHandler m_previous;
    static QMutex s_mutex;
    static QStringList s_messages;
    static QString s_blockToken;
    static QSemaphore *s_printing;
    static QSemaphore *s_release;
};
QMutex MessageCapture::s_mutex;
QStringList MessageCapture::s_messages;
QString MessageCapture::s_blockToken;
QSemaphore *MessageCapture::s_printing = nullptr;
QSemaphore *MessageCapture::s_release = nullptr;

// Streams one value of the type named by i_row into i_logger
void streamValueOfRow(Logger &i_logger, const QString &i_row)
{
    if (i_row == "int") i_logger << int(-11);
    else if (i_row == "unsigned") i_logger << 12u;
    else if (i_row == "long") i_logger << -13L;
    else if (i_row == "unsigned long") i_logger << 14UL;
    else if (i_row == "qint64") i_logger << qint64(-15);
    else if (i_row == "quint64") i_logger << quint64(16);
    else if (i_row == "double") i_logger << 17.5;
    else if (i_row == "float") i_logger << 18.5f;
    else if (i_row == "bool") i_logger << true;
    else if (i_row == "char") i_logger << 'c';
    else if (i_row == "const char*") i_logger << "constchar";
    else if (i_row == "QString") i_logger << QString("qstring");
    else if (i_row == "QStringView") i_logger << QStringView(QStringLiteral("qstringview"));
    else if (i_row == "QLatin1String") i_logger << QLatin1String("latin1");
    else if (i_row == "QChar") i_logger << QChar('q');
    else if (i_row == "char16_t") i_logger << char16_t(u'w');
    else if (i_row == "const char16_t*") i_logger << u"utf16text";
    else if (i_row == "QByteArray") i_logger << QByteArray("bytearray");
    else if (i_row == "const void*") i_logger << reinterpret_cast<const void *>(0x1234);
    else if (i_row == "nullptr") i_logger << nullptr;
    else if (i_row == "QVariant") i_logger << QVariant(QStringLiteral("variant"));
    else if (i_row == "QStringList") i_logger << QStringList{"listA", "listB"};
    else if (i_row == "std::string") i_logger << std::string("stdstring");
    else if (i_row == "QList<int>") i_logger << QList<int>{21, 22};
    else if (i_row == "QMap<QString,int>") i_logger << QMap<QString, int>{{"mapkey", 23}};
}

#ifndef Q_OS_WIN
// Redirects file descriptor 1 to a file for its lifetime
class StdoutToFile
{
public:
    explicit StdoutToFile(const QString &i_path)
    {
        fflush(stdout);
        std::cout.flush();
        m_saved = ::dup(1);
        const int fd = ::open(i_path.toLocal8Bit().constData(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) {
            ::dup2(fd, 1);
            ::close(fd);
            m_ok = true;
        }
    }
    ~StdoutToFile() { restore(); }
    bool ok() const { return m_ok && m_saved >= 0; }
    void restore()
    {
        if (m_saved < 0)
            return;
        fflush(stdout);
        std::cout.flush();
        ::dup2(m_saved, 1);
        ::close(m_saved);
        m_saved = -1;
    }

private:
    int m_saved = -1;
    bool m_ok = false;
};
#endif
}

void TestRegressionCoverage::test_streamPartNotBlockedByConsoleOfAnotherThread()
{
    // Thread A finishes a message while the Qt message handler (called by qDebug) is busy. Thread B streaming a part
    // of its own message to the same logger must not wait for it.
    const QString fileName = uniqueName("regression_console_block") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_console_block"), 1);
    Logger *logger = ul->createFileLogger("ConsoleBlock", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->printToQDebug(true);

    QSemaphore aPrinting, releaseA, bDone, bFinish;
    bool bArrived = false;
    {
        MessageCapture capture(QStringLiteral("BLOCK-A"), &aPrinting, &releaseA);
        std::thread a([&]() {
            *logger << "BLOCK-A" << UNQL::eom;
        });
        const bool aIsPrinting = aPrinting.tryAcquire(1, 10000);
        std::thread b;
        if (aIsPrinting) {
            b = std::thread([&]() {
                *logger << UNQL::LOG_INFO << "b";
                bDone.release();
                bFinish.tryAcquire(1, 10000);
                *logger << UNQL::eom;
            });
            bArrived = bDone.tryAcquire(1, 2000);
        }
        releaseA.release();
        bFinish.release();
        a.join();
        if (b.joinable())
            b.join();
        QVERIFY2(aIsPrinting, "thread A never reached the message handler");
    }
    QVERIFY2(bArrived, "streaming a part blocked while another thread printed to the console");

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamPartAtDisabledLevelIsDropped_data()
{
    QTest::addColumn<QString>("row");
    QTest::addColumn<QString>("text");
    QTest::newRow("int") << "int" << "-11";
    QTest::newRow("unsigned") << "unsigned" << "12";
    QTest::newRow("long") << "long" << "-13";
    QTest::newRow("unsigned long") << "unsigned long" << "14";
    QTest::newRow("qint64") << "qint64" << "-15";
    QTest::newRow("quint64") << "quint64" << "16";
    QTest::newRow("double") << "double" << "17.5";
    QTest::newRow("float") << "float" << "18.5";
    QTest::newRow("bool") << "bool" << "true";
    QTest::newRow("char") << "char" << "c";
    QTest::newRow("const char*") << "const char*" << "constchar";
    QTest::newRow("QString") << "QString" << "qstring";
    QTest::newRow("QStringView") << "QStringView" << "qstringview";
    QTest::newRow("QLatin1String") << "QLatin1String" << "latin1";
    QTest::newRow("QChar") << "QChar" << "q";
    QTest::newRow("char16_t") << "char16_t" << "w";
    QTest::newRow("const char16_t*") << "const char16_t*" << "utf16text";
    QTest::newRow("QByteArray") << "QByteArray" << "bytearray";
    QTest::newRow("const void*") << "const void*" << "0x1234";
    QTest::newRow("nullptr") << "nullptr" << "0x0";
    QTest::newRow("QVariant") << "QVariant" << "variant";
    QTest::newRow("QStringList") << "QStringList" << "listA listB";
    QTest::newRow("std::string") << "std::string" << "stdstring";
    QTest::newRow("QList<int>") << "QList<int>" << "21 22";
    QTest::newRow("QMap<QString,int>") << "QMap<QString,int>" << "mapkey";
}

void TestRegressionCoverage::test_streamPartAtDisabledLevelIsDropped()
{
    // A part streamed while its level is not enabled (and the console is off) is dropped when it is streamed: raising
    // the accepted level afterwards does not bring it back, only the parts streamed later are written.
    QFETCH(QString, row);
    QFETCH(QString, text);
    const QString fileName = uniqueName("regression_dropped_part") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_dropped_part"), 1);
    Logger *logger = ul->createFileLogger("DroppedPart", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->setVerbosityAcceptedLevel(UNQL::LOG_INFO);

    *logger << UNQL::LOG_DBG;
    streamValueOfRow(*logger, row);
    logger->setVerbosityAcceptedLevel(UNQL::LOG_DBG);
    *logger << "tail" << UNQL::eom;
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "DroppedPart");
    QVERIFY2(messages == QStringList{"[DEBUG] tail"}, qPrintable(text + ": " + messages.join(" | ") + "\n" + contents));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamDisabledVariantNotConverted()
{
    static bool registered = QMetaType::registerConverter<UnqlCountedConversion, QString>(
        [](const UnqlCountedConversion &i_value) {
            ++g_conversionCalls;
            return QStringLiteral("converted%1").arg(i_value.value);
        });
    QVERIFY(registered);
    UnqlCountedConversion custom;
    custom.value = 5;

    const QString fileName = uniqueName("regression_variant_conv") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 60;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_variant_conv"), 1);
    Logger *logger = ul->createFileLogger("VariantConv", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->setVerbosityAcceptedLevel(UNQL::LOG_INFO);

    // disabled level, console off: not converted, not written
    g_conversionCalls = 0;
    *logger << UNQL::LOG_DBG << QVariant::fromValue(custom) << UNQL::eom;
    QCOMPARE(g_conversionCalls.load(), 0);

    // disabled level, console on: converted and printed, not written
    {
        MessageCapture capture;
        logger->printToQDebug(true);
        g_conversionCalls = 0;
        *logger << UNQL::LOG_DBG << QVariant::fromValue(custom) << UNQL::eom;
        logger->printToQDebug(false);
        QCOMPARE(g_conversionCalls.load(), 1);
        QVERIFY2(capture.contains("converted5"), qPrintable(capture.messages().join(" | ")));
    }

    // enabled level: converted and written
    logger->setVerbosityAcceptedLevel(UNQL::LOG_DBG);
    g_conversionCalls = 0;
    *logger << UNQL::LOG_DBG << QVariant::fromValue(custom) << UNQL::eom;
    QCOMPARE(g_conversionCalls.load(), 1);
    ul->flushAllWriters();
    const QStringList messages = messagesOfModule(readFile(fileName), "VariantConv");
    QVERIFY2(messages == QStringList{"[DEBUG] converted5"}, qPrintable(messages.join(" | ")));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamLevelGuards()
{
    const QString fileName = uniqueName("regression_level_guards") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 60;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_level_guards"), 1);
    Logger *logger = ul->createFileLogger("LevelGuards", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->setVerbosityAcceptedLevel(UNQL::LOG_INFO);

    // a stream without a level is INFO whatever the default level of log() is; the level goes back to INFO after eom
    logger->setVerbosityDefaultLevel(UNQL::LOG_DBG);
    *logger << "x1" << UNQL::eom;
    *logger << UNQL::LOG_DBG << "d1" << UNQL::eom;
    *logger << "x2" << UNQL::eom;
    QCOMPARE(logger->getVerbosityLevel(), static_cast<int>(UNQL::LOG_DBG)); // no buffer: the default level
    *logger << UNQL::LOG_DBG << "d2" << UNQL::fls; // nothing written, no hang
    *logger << "x3" << UNQL::eom;

    // log(): LOG_MONITOR is written, LOG_OFF and a disabled level are not (LOG_OFF since 1.4.0), FORCED always is
    logger->log(UNQL::LOG_MONITOR, "monitor line");
    logger->log(UNQL::LOG_OFF, "off line");
    logger->log(UNQL::LOG_DBG, "dbg disabled");
    logger->log("default disabled"); // default level DBG, disabled
    logger->log(UNQL::LOG_FORCED, "forced line");
    logger->setVerbosityAcceptedLevel(UNQL::LOG_DBG);
    logger->log(UNQL::LOG_DBG, "dbg enabled");
    logger->log("default enabled");
    logger->setVerbosityDefaultLevel(UNQL::LOG_FORCED);
    logger->setVerbosityAcceptedLevel(UNQL::LOG_INFO);
    logger->log("default forced");
    logger->setVerbosityDefaultLevel(UNQL::LOG_INFO);

    // console on: LOG_OFF streamed and a disabled default level of log() are printed, not written
    {
        MessageCapture capture;
        logger->printToQDebug(true);
        *logger << UNQL::LOG_OFF << "streamoff" << UNQL::eom;
        logger->setVerbosityDefaultLevel(UNQL::LOG_DBG);
        logger->log("printed default %d", 1);
        logger->log(UNQL::LOG_DBG, "printed priority %d", 2);
        logger->printToQDebug(false);
        const QString all = capture.messages().join('\n');
        QVERIFY2(all.contains("streamoff"), qPrintable(all));
        QVERIFY2(all.contains("printed default 1"), qPrintable(all));
        QVERIFY2(all.contains("printed priority 2"), qPrintable(all));
    }
    ul->flushAllWriters();

    const QString contents = readFile(fileName);
    const QStringList messages = messagesOfModule(contents, "LevelGuards");
    const QStringList expectedStart = QStringList()
        << "[INFO] x1" << "[INFO] x2" << "[INFO] x3"
        << "[MONITOR] monitor line";
    QVERIFY2(messages.mid(0, 4) == expectedStart, qPrintable(messages.join(" | ")));
    QVERIFY2(!contents.contains("d1") && !contents.contains("d2"), qPrintable(contents));
    QVERIFY2(!contents.contains("streamoff"), qPrintable(contents));
    QVERIFY2(!contents.contains("printed"), qPrintable(contents));
    QVERIFY2(!contents.contains("dbg disabled") && !contents.contains("default disabled"), qPrintable(contents));
    QVERIFY2(!contents.contains("off line"), qPrintable(contents));
    QVERIFY2(contents.contains("forced line"), qPrintable(contents));
    QVERIFY2(contents.contains("dbg enabled"), qPrintable(contents));
    QVERIFY2(contents.contains("default enabled"), qPrintable(contents));
    QVERIFY2(contents.contains("default forced"), qPrintable(contents));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_streamFromThreadsWholeMessagesInOrder()
{
    const int threads = 8;
    const int perThread = 2000;
    const QString fileName = uniqueName("regression_stream_threads") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_stream_threads"), 1);
    Logger *logger = ul->createFileLogger("StreamThreads", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([logger, t, perThread]() {
            for (int i = 0; i < perThread; ++i)
                *logger << QString("thr%1").arg(t) << "msg" << i << "end" << UNQL::eom;
        });
    }
    for (std::thread &w : workers)
        w.join();
    ul->flushAllWriters();

    const QStringList messages = messagesOfModule(readFile(fileName), "StreamThreads");
    QCOMPARE(messages.size(), threads * perThread);
    std::vector<int> next(threads, 0);
    const QRegularExpression re("^\\[INFO\\] thr(\\d+) msg (\\d+) end$");
    int bad = 0;
    QString firstBad;
    for (const QString &m : messages) {
        const QRegularExpressionMatch match = re.match(m);
        bool good = match.hasMatch();
        if (good) {
            const int t = match.captured(1).toInt();
            const int i = match.captured(2).toInt();
            good = t >= 0 && t < threads && i == next[t];
            if (good)
                ++next[t];
        }
        if (!good) {
            ++bad;
            if (firstBad.isEmpty())
                firstBad = m;
        }
    }
    for (int t = 0; t < threads; ++t)
        QCOMPARE(next[t], perThread);
    QVERIFY2(bad == 0, qPrintable(QString("%1 bad messages, first: %2").arg(bad).arg(firstBad)));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_consoleLinesWholeFromThreads()
{
#ifdef Q_OS_WIN
    QSKIP("redirects file descriptor 1 with dup2");
#else
    const int threads = 4;
    const int perThread = 500;
    const QString fileName = uniqueName("regression_console_lines") + ".log";
    const QString outName = uniqueName("regression_console_lines") + ".out";
    removeIfExists(fileName);
    removeIfExists(outName);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_console_lines"), 1);
    Logger *logger = ul->createFileLogger("ConsoleLines", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->printToStdOut(true);

    {
        StdoutToFile redirect(outName);
        QVERIFY(redirect.ok());
        std::vector<std::thread> workers;
        for (int t = 0; t < threads; ++t) {
            workers.emplace_back([logger, t, perThread]() {
                for (int i = 0; i < perThread; ++i)
                    *logger << QString("con%1").arg(t) << "msg" << i << "end" << UNQL::eom;
            });
        }
        for (std::thread &w : workers)
            w.join();
        redirect.restore();
    }
    logger->printToStdOut(false);

    QStringList lines = readFile(outName).split('\n');
    lines.removeAll(QString());
    QCOMPARE(lines.size(), threads * perThread);
    const QRegularExpression re("^con(\\d+) msg (\\d+) end$");
    int bad = 0;
    QString firstBad;
    for (const QString &line : lines) {
        if (!re.match(line).hasMatch()) {
            ++bad;
            if (firstBad.isEmpty())
                firstBad = line;
        }
    }
    QVERIFY2(bad == 0, qPrintable(QString("%1 lines are not whole messages, first: %2").arg(bad).arg(firstBad)));

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
    removeIfExists(outName);
#endif
}

void TestRegressionCoverage::test_levelRuleSameForHelperLogAndStream_data()
{
    QTest::addColumn<int>("accepted");
    QTest::addColumn<int>("level");
    const QList<QPair<QString, int>> accepted = {
        {"INFO", UNQL::LOG_INFO}, {"OFF", UNQL::LOG_OFF}, {"-1000", -1000}};
    const QList<QPair<QString, int>> levels = {
        {"OFF", UNQL::LOG_OFF}, {"MONITOR", UNQL::LOG_MONITOR}, {"FORCED", UNQL::LOG_FORCED}, {"-5", -5},
        {"7", 7}, {"INFO", UNQL::LOG_INFO}, {"DBG", UNQL::LOG_DBG}};
    for (const auto &a : accepted)
        for (const auto &l : levels)
            QTest::newRow(qPrintable(QString("accepted %1, level %2").arg(a.first, l.first))) << a.second << l.second;
}

void TestRegressionCoverage::test_levelRuleSameForHelperLogAndStream()
{
    // isLevelEnabled() tells what log(), log() at the default level and << write: one rule for the three
    QFETCH(int, accepted);
    QFETCH(int, level);
    const QString fileName = uniqueName("regression_level_rule") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_level_rule"), 1);
    Logger *logger = ul->createFileLogger("LevelRule", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->setVerbosityAcceptedLevel(accepted);
    logger->setVerbosityDefaultLevel(level);

    const bool enabled = logger->isLevelEnabled(level);
    logger->log(level, "rule-log %d", 1);
    logger->log("rule-default %d", 2);
    *logger << static_cast<UNQL::LogMessagePriorityType>(level) << "rule-stream" << 3 << UNQL::eom;
    logger->flush();

    const QString contents = readFile(fileName);
    QCOMPARE(contents.contains("rule-log 1"), enabled);
    QCOMPARE(contents.contains("rule-default 2"), enabled);
    QCOMPARE(contents.contains("rule-stream 3"), enabled);

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

namespace {
// A Qt message handler that logs the messages it receives through another logger, as applications that collect the Qt
// messages in their log do
class ForwardingHandler
{
public:
    explicit ForwardingHandler(Logger *i_target)
    {
        s_target = i_target;
        m_previous = qInstallMessageHandler(&ForwardingHandler::handler);
    }
    ~ForwardingHandler()
    {
        qInstallMessageHandler(m_previous);
        s_target = nullptr;
    }

private:
    static void handler(QtMsgType, const QMessageLogContext &, const QString &i_msg)
    {
        Logger *target = s_target;
        if (!target || !i_msg.contains("FWD-"))
            return;
        if (i_msg.contains("FWD-LOG"))
            target->log(UNQL::LOG_INFO, "handled %s", i_msg.toUtf8().constData());
        else
            *target << UNQL::LOG_INFO << "handled" << i_msg << UNQL::eom;
    }

    QtMessageHandler m_previous;
    static Logger *s_target;
};
Logger *ForwardingHandler::s_target = nullptr;
}

void TestRegressionCoverage::test_messageHandlerLogsToConsoleLogger()
{
    // Logger A prints to qDebug; the application's message handler logs that message through logger B, which prints to
    // stdout. The handler runs inside A's console output: B's console output must not wait for it.
    const QString fileA = uniqueName("regression_handler_a") + ".log";
    const QString fileB = uniqueName("regression_handler_b") + ".log";
    removeIfExists(fileA);
    removeIfExists(fileB);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_handler"), 1);
    Logger *a = ul->createFileLogger("HandlerA", fileA, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    Logger *b = ul->createFileLogger("HandlerB", fileB, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    a->printToQDebug(true);
    b->printToStdOut(true);

    QSemaphore done;
    bool finished = false;
    {
#ifndef Q_OS_WIN
        const QString outName = uniqueName("regression_handler") + ".out";
        StdoutToFile redirect(outName); // B's console lines stay out of the test output
#endif
        ForwardingHandler forward(b);
        std::thread worker([a, &done]() {
            a->log(UNQL::LOG_INFO, "FWD-LOG one");
            *a << UNQL::LOG_INFO << "FWD-STREAM two" << UNQL::eom;
            done.release();
        });
        finished = done.tryAcquire(1, 5000);
        if (finished)
            worker.join();
        else
            worker.detach(); // a deadlocked thread cannot be joined: it is left behind, with the loggers it uses
#ifndef Q_OS_WIN
        redirect.restore();
        removeIfExists(outName);
#endif
    }
    QVERIFY2(finished, "a message handler that logs through a console logger deadlocked");

    a->printToQDebug(false);
    b->printToStdOut(false);
    a->flush();
    b->flush();
    const QString contentA = readFile(fileA);
    const QString contentB = readFile(fileB);
    QVERIFY(contentA.contains("FWD-LOG one"));
    QVERIFY(contentA.contains("FWD-STREAM two"));
    QCOMPARE(contentB.count("handled"), 2);
    QVERIFY(contentB.contains("FWD-LOG one"));
    QVERIFY(contentB.contains("FWD-STREAM two"));

    delete a;
    delete b;
    ul->purgeUnusedWriters();
    removeIfExists(fileA);
    removeIfExists(fileB);
}

void TestRegressionCoverage::test_purgeWhileStreamingToSharedWriter()
{
    // Threads stream to a logger while another logger on the same writer is created and deleted and the dormant writers
    // are purged all the time (a workload for the sanitizers): no crash, every message of the streaming logger is written.
    const QString fileName = uniqueName("regression_stream_purge") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    wc.maxMessageNum = 0; // the churn adds more than 100000 lines before the flush: the default limit would drop the oldest
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_stream_purge"), 2);
    Logger *logger = ul->createFileLogger("StreamPurge", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const int threads = 2;
    std::atomic<bool> stop(false);
    std::atomic<int> failures(0);
    std::vector<int> counts(threads, 0);
    std::vector<std::thread> streamers;
    for (int t = 0; t < threads; ++t) {
        streamers.emplace_back([&, t]() {
            int i = 0;
            while (!stop.load()) {
                *logger << QString("sp%1").arg(t) << "msg" << i << UNQL::eom;
                ++i;
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
            counts[t] = i;
        });
    }
    std::thread churn([&]() {
        while (!stop.load()) {
            int okOther = UNQL::UnqlErrorNoError;
            Logger *other = ul->createFileLogger("Other", fileName, wc, okOther);
            if (!other)
                ++failures;
            else
                other->log(UNQL::LOG_INFO, "other");
            delete other;
        }
    });
    std::thread purger([&]() {
        while (!stop.load()) {
            ul->purgeUnusedWriters();
            std::this_thread::yield();
        }
    });
    QTest::qWait(1000);
    stop = true;
    for (std::thread &s : streamers)
        s.join();
    churn.join();
    purger.join();
    ul->flushAllWriters();

    QCOMPARE(failures.load(), 0);
    const QStringList messages = messagesOfModule(readFile(fileName), "StreamPurge");
    std::vector<int> next(threads, 0);
    const QRegularExpression re("^\\[INFO\\] sp(\\d+) msg (\\d+)$");
    int bad = 0;
    for (const QString &m : messages) {
        const QRegularExpressionMatch match = re.match(m);
        if (!match.hasMatch())
            continue;
        const int t = match.captured(1).toInt();
        if (t < 0 || t >= threads || match.captured(2).toInt() != next[t])
            ++bad;
        else
            ++next[t];
    }
    for (int t = 0; t < threads; ++t) {
        QVERIFY2(counts[t] > 0, "a streaming thread wrote nothing");
        QCOMPARE(next[t], counts[t]);
    }
    QCOMPARE(bad, 0);

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

#ifdef ENABLE_UNQL_NETLOG
void TestRegressionCoverage::test_tlsWritersUseSslSockets()
{
    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 60;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_tls"), 1);
    LogWriter &writer = ul->getNetworkWriter("127.0.0.1", 6514, wc, ok);

    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const auto sslSockets = writer.findChildren<QSslSocket*>();
    QVERIFY2(!sslSockets.isEmpty(), "TLS network writer should own at least one QSslSocket");
}

void TestRegressionCoverage::test_syslogMessageFactoryFormatting()
{
    SysLogMessageFactory slmf;
    slmf.m_hostname = "testhost.example.com";
    slmf.m_appname = "testapp";
    slmf.m_pid = "4321";
    slmf.m_mid = "MSG_ID_42";
    slmf.m_facility = 16; // local0
    slmf.m_severity = 6;  // informational
    slmf.m_timestamp = QDateTime::fromString("2026-10-27T12:00:00.000Z", Qt::ISODateWithMs);
    slmf.m_msgBody = "Syslog message test body";

    const QString msg = slmf.generateMessage();

    // Priority = facility * 8 + severity = 16 * 8 + 6 = 134 -> starts with "<134>1 "
    QVERIFY2(msg.startsWith("<134>1 "), qPrintable(msg));
    QVERIFY2(msg.contains("testhost.example.com testapp 4321 MSG_ID_42 -"), qPrintable(msg));
    QVERIFY2(msg.endsWith("Syslog message test body"), qPrintable(msg));
}

void TestRegressionCoverage::test_rsyslogSeverityMapping()
{
    // RFC 5424 Table 2 mapping
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_FATAL), static_cast<quint8>(0));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_ALARM), static_cast<quint8>(1));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_CRITICAL), static_cast<quint8>(2));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_ERROR), static_cast<quint8>(3));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_WARNING), static_cast<quint8>(4));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_NOTICE), static_cast<quint8>(5));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_INFO), static_cast<quint8>(6));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_DBG), static_cast<quint8>(7));
    QCOMPARE(RSyslogWriter::convertUnqlLogLevelToSyslog(UNQL::LOG_DBG_ALL), static_cast<quint8>(7));
}

void TestRegressionCoverage::test_rsyslogWriterTransmitsOverUdp()
{
    QUdpSocket receiver;
    QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));
    const quint16 port = receiver.localPort();

    WriterConfig wc;
    wc.netProtocol = UNQL::UDP;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_udp"), 1);

    const QString msgId = "TEST_UDP_ID";
    const quint8 facility = 16; // local0
    Logger *logger = ul->createRSyslogLogger("RSyslogUdpLogger", msgId, facility, "127.0.0.1", port, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QString logLine = "UDP Syslog Datagram Delivered";
    logger->log(UNQL::LOG_INFO, "%s", qPrintable(logLine));
    logger->flush();

    bool foundExpectedLogLine = false;
    for (int attempts = 0; attempts < 10; ++attempts) {
        while (receiver.hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(receiver.pendingDatagramSize());
            receiver.readDatagram(datagram.data(), datagram.size());

            const QString packet = QString::fromUtf8(datagram);
            if (packet.contains(logLine)) {
                foundExpectedLogLine = true;
                // facility 16 * 8 + severity 6 (LOG_INFO) = 134
                QVERIFY2(packet.startsWith("<134>1"), qPrintable(packet));
                QVERIFY2(packet.contains(msgId), qPrintable(packet));
                break;
            }
        }
        if (foundExpectedLogLine) break;
        receiver.waitForReadyRead(300);
    }

    QVERIFY2(foundExpectedLogLine, "Did not receive the expected UDP syslog datagram");

    delete logger;
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_rsyslogWriterDormantLifecycleAndPurge()
{
    WriterConfig wc;
    wc.netProtocol = UNQL::UDP;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_lc"), 1);

    LogWriter &rw = ul->getRSyslogWriter("MID_LC", 16, "127.0.0.1", 5140, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> rwGuard(&rw);

    Logger *l1 = ul->createDummyLogger("RsysL1", wc);
    Logger *l2 = ul->createDummyLogger("RsysL2", wc);

    QCOMPARE(ul->addWriterToLogger(l1, rw), 0);
    QCOMPARE(ul->addWriterToLogger(l2, rw), 0);

    delete l2;
    ul->purgeUnusedWriters();
    QVERIFY2(!rwGuard.isNull(), "RSyslogWriter was purged while l1 was still attached");

    delete l1; // Transitions to dormant (refcount == 1)
    ul->purgeUnusedWriters();
    QTest::qWait(100);
    QVERIFY2(rwGuard.isNull(), "Dormant RSyslogWriter was not purged by purgeUnusedWriters()");
}

void TestRegressionCoverage::test_rsyslogWriterTransmitsUtf8OverUdp()
{
    QUdpSocket receiver;
    QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));
    const quint16 port = receiver.localPort();

    WriterConfig wc;
    wc.netProtocol = UNQL::UDP;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_utf8"), 1);
    Logger *logger = ul->createRSyslogLogger("RSyslogUtf8Logger", "TEST_UTF8_ID", 16, "127.0.0.1", port, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QByteArray sample = sampleUtf8();
    logger->log(UNQL::LOG_INFO, "%s", sample.constData());
    logger->flush();

    bool found = false;
    QByteArray lastDatagram;
    for (int attempts = 0; attempts < 10 && !found; ++attempts) {
        while (receiver.hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(receiver.pendingDatagramSize());
            receiver.readDatagram(datagram.data(), datagram.size());
            lastDatagram = datagram;
            if (datagram.contains(sample)) {
                found = true;
                break;
            }
        }
        if (!found) receiver.waitForReadyRead(300);
    }
    QVERIFY2(found, lastDatagram.toHex(' ').constData());
    // RFC 5424 6.4: the UTF-8 MSG starts with the BOM, right after the structured data ("-").
    QVERIFY2(lastDatagram.contains(QByteArray(" - " "\xEF\xBB\xBF" "[")), lastDatagram.toHex(' ').constData());

    delete logger;
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_networkWriterTransmitsUtf8OverTcp()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.writerFlushSecs = 60;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_tcp_utf8"), 1);
    Logger *logger = ul->createNetworkLogger(uniqueName("TcpUtf8Logger"), "127.0.0.1", server.serverPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    QVERIFY(QTest::qWaitFor([&] { return server.hasPendingConnections() || server.waitForNewConnection(50); }, 5000));
    QTcpSocket *sock = server.nextPendingConnection();
    QVERIFY(sock != nullptr);

    const QByteArray sample = sampleUtf8();
    QByteArray received;
    int attempt = 0;
    const bool got = QTest::qWaitFor([&] {
        // Log again now and then, in case the writer was not connected yet.
        if (attempt++ % 20 == 0) {
            logger->log(UNQL::LOG_INFO, "%s", sample.constData());
            logger->flush();
        }
        sock->waitForReadyRead(10);
        received += sock->readAll();
        return received.contains(sample);
    }, 5000);
    QVERIFY2(got, received.toHex(' ').constData());

    delete logger;
    ul->purgeUnusedWriters();
    QTest::qWait(100);
    sock->close();
    server.close();
}

void TestRegressionCoverage::test_rsyslogUdpDatagramIsRfc5424()
{
    AppNameGuard appGuard;
    QCoreApplication::setApplicationName("My App"); // read by the writer in its constructor

    QUdpSocket receiver;
    QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));

    WriterConfig wc;
    wc.netProtocol = UNQL::UDP;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_rfc"), 1);
    Logger *logger = ul->createRSyslogLogger("RSyslogRfcLogger", "MSG ID", 16, "127.0.0.1", receiver.localPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", "rfc check");
    logger->flush();

    QList<QByteArray> all;
    const QByteArray datagram = receiveDatagramContaining(receiver, "rfc check", all);
    QVERIFY2(!datagram.isEmpty(), "Did not receive the UDP syslog datagram");

    const QString packet = QString::fromUtf8(datagram);
    const QRegularExpression re(QString("^<134>1 %1 [!-~]{1,255} My_App [!-~]{1,128} MSG_ID - ")
                                .arg(kRfc5424TimestampRe));
    QVERIFY2(re.match(packet).hasMatch(), qPrintable(packet));
    QVERIFY2(!datagram.endsWith('\n') && !datagram.endsWith('\r'), datagram.toHex(' ').constData());

    delete logger;
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_rsyslogCustomTimestampFormatStillHasTimestamp()
{
    QUdpSocket receiver;
    QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));

    WriterConfig wc;
    wc.netProtocol = UNQL::UDP;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_cts"), 1);
    Logger *logger = ul->createRSyslogLogger("RSyslogCtsLogger", "CTS_ID", 16, "127.0.0.1", receiver.localPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->setTimeStampFormat("HH:mm:ss");
    logger->log(UNQL::LOG_INFO, "%s", "custom ts");
    logger->flush();

    QList<QByteArray> all;
    const QByteArray datagram = receiveDatagramContaining(receiver, "custom ts", all);
    QVERIFY2(!datagram.isEmpty(), "Did not receive the UDP syslog datagram");

    const QStringList tokens = QString::fromUtf8(datagram).split(' ');
    QVERIFY2(tokens.size() > 2, datagram.constData());
    const QRegularExpression re(QString("^%1$").arg(kRfc5424TimestampRe));
    QVERIFY2(re.match(tokens.at(1)).hasMatch(), datagram.constData());

    delete logger;
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_rsyslogTimestampIsTimeOfEvent()
{
    // With the default time stamp format the TIMESTAMP is the time the message was logged, not the time it was sent
    QUdpSocket receiver;
    QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));

    WriterConfig wc;
    wc.netProtocol = UNQL::UDP;
    wc.writerFlushSecs = 3600; //sent only by the flush below

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_evt"), 1);
    Logger *logger = ul->createRSyslogLogger("RSyslogEvtLogger", "EVT_ID", 16, "127.0.0.1", receiver.localPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QDateTime loggedAt = QDateTime::currentDateTime();
    logger->log(UNQL::LOG_INFO, "%s", "event time");
    QTest::qWait(3000);
    const QDateTime sentAt = QDateTime::currentDateTime();
    logger->flush();

    QList<QByteArray> all;
    const QByteArray datagram = receiveDatagramContaining(receiver, "event time", all);
    QVERIFY2(!datagram.isEmpty(), "Did not receive the UDP syslog datagram");
    const QStringList tokens = QString::fromUtf8(datagram).split(' ');
    QVERIFY2(tokens.size() > 2, datagram.constData());
    const QDateTime ts = QDateTime::fromString(tokens.at(1), Qt::ISODateWithMs);
    QVERIFY2(ts.isValid(), datagram.constData());
    //the default format has whole seconds
    QVERIFY2(qAbs(ts.msecsTo(loggedAt)) < 1500, qPrintable(tokens.at(1) + " is not the time of the event " + loggedAt.toString(Qt::ISODateWithMs)));
    QVERIFY2(ts.msecsTo(sentAt) > 1500, qPrintable(tokens.at(1) + " is the time of sending"));

    delete logger;
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_rsyslogTcpUsesOctetCounting()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.writerFlushSecs = 1;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_tcp"), 1);
    Logger *logger = ul->createRSyslogLogger("RSyslogTcpLogger", "TCP_ID", 16, "127.0.0.1", server.serverPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", "first line");
    logger->log(UNQL::LOG_INFO, "%s", "line1\nline2");

    QVERIFY(QTest::qWaitFor([&] { return server.hasPendingConnections() || server.waitForNewConnection(50); }, 5000));
    QTcpSocket *sock = server.nextPendingConnection();
    QVERIFY(sock != nullptr);

    QByteArray received;
    const bool got = QTest::qWaitFor([&] {
        sock->waitForReadyRead(10);
        received += sock->readAll();
        return received.contains("first line") && received.contains("line1\nline2");
    }, 10000);
    QVERIFY2(got, received.constData());

    delete logger;
    ul->purgeUnusedWriters();
    QTest::qWait(200);
    received += sock->readAll();

    const QString err = checkSyslogOctetStream(received);
    QVERIFY2(err.isEmpty(), qPrintable(err));

    sock->close();
    server.close();
}

void TestRegressionCoverage::test_rsyslogInvalidFacilityIsReported()
{
    {
        QUdpSocket receiver;
        QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));

        WriterConfig wc;
        wc.netProtocol = UNQL::UDP;
        wc.writerFlushSecs = 1;

        int ok = UNQL::UnqlErrorNoError;
        UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_fac24"), 1);
        Logger *logger = ul->createRSyslogLogger("RSyslogFac24Logger", "FAC_ID", 24, "127.0.0.1", receiver.localPort(), wc, ok);
        QCOMPARE(ok, UNQL::UnqlErrorImpossibleToCreateWriter);
        QVERIFY(logger != nullptr);

        logger->log(UNQL::LOG_INFO, "%s", "bad facility");
        logger->flush();

        QList<QByteArray> all;
        const QByteArray datagram = receiveDatagramContaining(receiver, "bad facility", all);
        QVERIFY2(!datagram.isEmpty(), "Did not receive the UDP syslog datagram");
        // facility 1 (user-level) * 8 + severity 6
        QVERIFY2(datagram.startsWith("<14>1 "), datagram.constData());

        // the warning may come before or after the message: read what is left
        receiver.waitForReadyRead(300);
        while (receiver.hasPendingDatagrams()) {
            QByteArray d;
            d.resize(receiver.pendingDatagramSize());
            receiver.readDatagram(d.data(), d.size());
            all.append(d);
        }
        bool warned = false;
        const QList<QByteArray> &constAll = all; // no std::as_const: C++17 is not set for Qt 5
        for (const QByteArray &d : constAll)
            warned = warned || d.contains("0-23");
        QVERIFY2(warned, "no datagram reports the facility range");

        delete logger;
        ul->purgeUnusedWriters();
    }
    {
        QUdpSocket receiver;
        QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));

        WriterConfig wc;
        wc.netProtocol = UNQL::UDP;
        wc.writerFlushSecs = 1;

        int ok = UNQL::UnqlErrorNoError;
        UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_fac23"), 1);
        Logger *logger = ul->createRSyslogLogger("RSyslogFac23Logger", "FAC_ID", 23, "127.0.0.1", receiver.localPort(), wc, ok);
        QCOMPARE(ok, UNQL::UnqlErrorNoError);

        logger->log(UNQL::LOG_INFO, "%s", "good facility");
        logger->flush();

        QList<QByteArray> all;
        const QByteArray datagram = receiveDatagramContaining(receiver, "good facility", all);
        QVERIFY2(!datagram.isEmpty(), "Did not receive the UDP syslog datagram");
        QVERIFY2(datagram.startsWith("<190>1 "), datagram.constData());

        delete logger;
        ul->purgeUnusedWriters();
    }
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
void TestRegressionCoverage::test_networkWriterTransmitsUtf8OverTls()
{
    QString skipReason;
    if (tlsTestsUnsupported(skipReason))
        QSKIP(qPrintable(skipReason));

    // Declared first: it must outlive the logger, whose socket copies the default configuration.
    DefaultSslConfigGuard guard;
    const QList<QSslCertificate> certs = QSslCertificate::fromData(QByteArray(kTestTlsCertIpAndDnsPem), QSsl::Pem);
    QVERIFY(!certs.isEmpty());
    trustCertificate(certs.first());

    QSslServer server;
    // The first server side handshake of a process can take several seconds on macOS (Secure Transport sets up
    // the server identity): give the server time, and let the writer retry quickly if its own wait expires.
    server.setHandshakeTimeout(30000);
    QVERIFY(listenWithCertificate(server, kTestTlsCertIpAndDnsPem));

    // The server's side of the handshake runs on this thread: the test waits with QTest::qWaitFor, which processes
    // events. A flush() before the handshake ends would not send anything (the messages stay queued until the
    // writer is connected), so the writer flushes on its own timer.
    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.writerFlushSecs = 1;
    wc.reconnectionSecs = 2;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_tls_utf8"), 1);
    Logger *logger = ul->createNetworkLogger(uniqueName("TlsUtf8Logger"), "127.0.0.1", server.serverPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QByteArray sample = sampleUtf8();
    logger->log(UNQL::LOG_INFO, "%s", sample.constData());

    // Keep this thread processing events: the server's handshake runs here.
    QVERIFY(QTest::qWaitFor([&] { return server.hasPendingConnections(); }, 30000));
    QSslSocket *sock = qobject_cast<QSslSocket *>(server.nextPendingConnection());
    QVERIFY(sock != nullptr);

    QByteArray received;
    const bool got = QTest::qWaitFor([&] {
        received += sock->readAll();
        return received.contains(sample);
    }, 10000);
    QVERIFY2(got, received.toHex(' ').constData());

    delete logger;
    ul->purgeUnusedWriters();
    QTest::qWait(100);
    sock->close();
    server.close();
}

void TestRegressionCoverage::test_rsyslogTlsUsesOctetCounting()
{
    QString skipReason;
    if (tlsTestsUnsupported(skipReason))
        QSKIP(qPrintable(skipReason));

    // Declared first: it must outlive the logger (see test_networkWriterTransmitsUtf8OverTls).
    DefaultSslConfigGuard guard;
    const QList<QSslCertificate> certs = QSslCertificate::fromData(QByteArray(kTestTlsCertIpAndDnsPem), QSsl::Pem);
    QVERIFY(!certs.isEmpty());
    trustCertificate(certs.first());

    QSslServer server;
    server.setHandshakeTimeout(30000);
    QVERIFY(listenWithCertificate(server, kTestTlsCertIpAndDnsPem));

    // The writer flushes on its own timer (see test_networkWriterTransmitsUtf8OverTls).
    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.writerFlushSecs = 1;
    wc.reconnectionSecs = 2;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_rsyslog_tls"), 1);
    Logger *logger = ul->createRSyslogLogger("RSyslogTlsLogger", "TLS_ID", 16, "127.0.0.1", server.serverPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", "first line");
    logger->log(UNQL::LOG_INFO, "%s", "line1\nline2");

    QVERIFY(QTest::qWaitFor([&] { return server.hasPendingConnections(); }, 30000));
    QSslSocket *sock = qobject_cast<QSslSocket *>(server.nextPendingConnection());
    QVERIFY(sock != nullptr);

    QByteArray received;
    const bool got = QTest::qWaitFor([&] {
        received += sock->readAll();
        return received.contains("first line") && received.contains("line1\nline2");
    }, 10000);
    QVERIFY2(got, received.constData());

    delete logger;
    ul->purgeUnusedWriters();
    QTest::qWait(200);
    received += sock->readAll();

    const QString err = checkSyslogOctetStream(received);
    QVERIFY2(err.isEmpty(), qPrintable(err));

    sock->close();
    server.close();
}

void TestRegressionCoverage::test_tlsWriterChecksConfiguredHostName()
{
    // The certificate names only "localhost". The writer must check it against the host name it was given, not
    // against the IP address it resolves the name to (RFC 5425 5.2).
    QString skipReason;
    if (tlsTestsUnsupported(skipReason))
        QSKIP(qPrintable(skipReason));

    DefaultSslConfigGuard guard;
    const QList<QSslCertificate> certs = QSslCertificate::fromData(QByteArray(kTestTlsCertDnsOnlyPem), QSsl::Pem);
    QVERIFY(!certs.isEmpty());
    trustCertificate(certs.first());

    // The writer connects to the first address of "localhost" (::1 on most systems): the server listens there.
    const QList<QHostAddress> addresses = QHostInfo::fromName("localhost").addresses();
    if (addresses.isEmpty())
        QSKIP("localhost does not resolve");

    QSslServer server;
    server.setHandshakeTimeout(30000);
    if (!listenWithCertificate(server, kTestTlsCertDnsOnlyPem, addresses.first()))
        QSKIP(qPrintable(QString("cannot listen on localhost (%1)").arg(addresses.first().toString())));

    // The writer flushes on its own timer (see test_networkWriterTransmitsUtf8OverTls).
    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.writerFlushSecs = 1;
    wc.reconnectionSecs = 2;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_tls_hostname"), 1);
    Logger *logger = ul->createNetworkLogger(uniqueName("TlsHostNameLogger"), "localhost", server.serverPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    const QByteArray text("host name verified");
    logger->log(UNQL::LOG_INFO, "%s", text.constData());

    QVERIFY2(QTest::qWaitFor([&] { return server.hasPendingConnections(); }, 30000),
             "the writer did not complete the TLS handshake with a certificate valid for its host name");
    QSslSocket *sock = qobject_cast<QSslSocket *>(server.nextPendingConnection());
    QVERIFY(sock != nullptr);

    QByteArray received;
    QVERIFY2(QTest::qWaitFor([&] { received += sock->readAll(); return received.contains(text); }, 10000),
             received.constData());

    delete logger;
    ul->purgeUnusedWriters();
    QTest::qWait(100);
    sock->close();
    server.close();
}

void TestRegressionCoverage::test_tlsWriterRejectsHostNameMismatch()
{
    // Same certificate (valid only for "localhost"), writer created for "127.0.0.1": the writer must refuse the
    // server and send nothing. Depending on the TLS backend the client refuses the certificate before the server side
    // of the handshake ends (OpenSSL: the server sees an error) or after it (Secure Transport: the server gets a
    // connection that the client closes without sending anything). Both are accepted.
    QString skipReason;
    if (tlsTestsUnsupported(skipReason))
        QSKIP(qPrintable(skipReason));

    DefaultSslConfigGuard guard;
    const QList<QSslCertificate> certs = QSslCertificate::fromData(QByteArray(kTestTlsCertDnsOnlyPem), QSsl::Pem);
    QVERIFY(!certs.isEmpty());
    trustCertificate(certs.first());

    QSslServer server;
    server.setHandshakeTimeout(30000);
    QVERIFY(listenWithCertificate(server, kTestTlsCertDnsOnlyPem));
    int handshakesStarted = 0;
    int serverErrors = 0;
    connect(&server, &QSslServer::startedEncryptionHandshake, this, [&](QSslSocket *) { ++handshakesStarted; });
    connect(&server, &QSslServer::errorOccurred, this, [&](QSslSocket *, QAbstractSocket::SocketError) { ++serverErrors; });

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.writerFlushSecs = 1;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_tls_mismatch"), 1);
    Logger *logger = ul->createNetworkLogger(uniqueName("TlsMismatchLogger"), "127.0.0.1", server.serverPort(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->log(UNQL::LOG_INFO, "%s", "must not be sent");

    QVERIFY2(QTest::qWaitFor([&] { return server.hasPendingConnections() || serverErrors > 0; }, 30000),
             qPrintable(QString("the handshake neither failed nor completed (handshakes started: %1)").arg(handshakesStarted)));
    QVERIFY(handshakesStarted > 0);

    if (server.hasPendingConnections()) {
        // the server side completed: the client must close without sending anything
        QSslSocket *sock = qobject_cast<QSslSocket *>(server.nextPendingConnection());
        QVERIFY(sock != nullptr);
        QByteArray received;
        const bool closed = QTest::qWaitFor([&] {
            received += sock->readAll();
            return sock->state() == QAbstractSocket::UnconnectedState;
        }, 15000);
        received += sock->readAll();
        QVERIFY2(closed, "the writer kept a connection to a server whose certificate does not match its host");
        QVERIFY2(received.isEmpty(), received.constData());
    }
    // else: the handshake failed on the server side, no application data can have been sent

    delete logger;
    ul->purgeUnusedWriters();
    QTest::qWait(100);
    server.close();
}
#endif

void TestRegressionCoverage::test_tcpDeleteLoggerWithPurgeDeliversQueuedMessage()
{
    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.writerFlushSecs = 3600;
    wc.reconnectionSecs = 1;

    const QString text = "T0a_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t0a"), 1);
    Logger *logger = ul->createNetworkLogger("T0aLogger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));
    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(QTest::qWaitFor([&]() { return srv.data.contains(text.toLatin1()); }, 2000),
             "The server did not receive the message of a deleted logger");
}

void TestRegressionCoverage::test_rsyslogTcpDeleteLoggerKeepsSyslogFormat()
{
    // the messages still queued when a syslog writer is destroyed must be sent as syslog messages: the final flush
    // must not run in ~RemoteWriter, where RSyslogWriter::getMessage() is no longer reachable
    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.writerFlushSecs = 3600;
    wc.reconnectionSecs = 1;

    const QString text = "Tsys_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_tsys"), 1);
    Logger *logger = ul->createRSyslogLogger("TsysLogger", "MSGID", 16, "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));
    delete logger;
    ul->purgeUnusedWriters();

    // the stream is octet counted (RFC 6587 3.4.1): wait until it holds the text in complete frames
    QList<QByteArray> frames;
    QVERIFY2(QTest::qWaitFor([&]() { return srv.data.contains(text.toUtf8()) && parseOctetFrames(srv.data, frames); }, 3000),
             qPrintable("The server did not receive the message of a deleted syslog logger in complete frames: "
                        + QString::fromUtf8(srv.data.left(300))));
    // a message formatted without the syslog header starts with its time stamp "[yyyy-..." instead of "<PRI>"
    int checked = 0;
    for (const QByteArray &frame : frames) {
        QVERIFY2(frame.startsWith("<"), qPrintable("A message without the syslog header was sent: " + QString::fromUtf8(frame)));
        if (frame.contains(text.toUtf8()) || frame.contains("LogWriter Started"))
            ++checked;
    }
    QVERIFY(checked >= 2);
}

void TestRegressionCoverage::test_tcpDeleteLoggerDormantDeliversQueuedMessage()
{
    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.writerFlushSecs = 3600;
    wc.reconnectionSecs = 1;

    const QString text = "T0b_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t0b"), 1);
    Logger *logger = ul->createNetworkLogger("T0bLogger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));
    delete logger; // the writer becomes dormant, no purge

    QVERIFY2(QTest::qWaitFor([&]() { return srv.data.contains(text.toLatin1()); }, 2000),
             "The server did not receive the message of a deleted logger (dormant writer)");
    ul->purgeUnusedWriters();
}

void TestRegressionCoverage::test_flushDoesNotWaitForTlsHandshake()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 3600;

    const QString text = "T1_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t1"), 1);
    Logger *logger = ul->createNetworkLogger("T1Logger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));
    QVERIFY2(QTest::qWaitFor([&]() { return !srv.data.isEmpty(); }, 10000), "No ClientHello arrived");

    QElapsedTimer t;
    t.start();
    logger->flush();
    const qint64 elapsed = t.elapsed();

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(elapsed < 1000, qPrintable(QString("flush() took %1 ms during a stalled TLS handshake").arg(elapsed)));
    QVERIFY2(!srv.data.contains(text.toLatin1()), "The log text reached a server that never completed the handshake");
}

void TestRegressionCoverage::test_flushAllWritersDoesNotWaitForTlsHandshake()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t2"), 1);
    Logger *logger = ul->createNetworkLogger("T2Logger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "T2 message");
    QVERIFY2(QTest::qWaitFor([&]() { return !srv.data.isEmpty(); }, 10000), "No ClientHello arrived");

    QElapsedTimer t;
    t.start();
    ul->flushAllWriters();
    const qint64 elapsed = t.elapsed();

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(elapsed < 1000, qPrintable(QString("flushAllWriters() took %1 ms during a stalled TLS handshake").arg(elapsed)));
}

void TestRegressionCoverage::test_deleteLoggerDoesNotWaitForTlsHandshake()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t3"), 1);
    LogWriter &rw = ul->getNetworkWriter("127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> rwGuard(&rw);

    Logger *logger = ul->createDummyLogger("T3Logger", wc);
    QCOMPARE(ul->addWriterToLogger(logger, rw), 0);
    logger->log(UNQL::LOG_INFO, "T3 message");
    QVERIFY2(QTest::qWaitFor([&]() { return !srv.data.isEmpty(); }, 10000), "No ClientHello arrived");

    QElapsedTimer t;
    t.start();
    delete logger;
    ul->purgeUnusedWriters();
    const qint64 elapsed = t.elapsed();

    QVERIFY2(elapsed < 1000, qPrintable(QString("delete logger + purgeUnusedWriters() took %1 ms during a stalled TLS handshake").arg(elapsed)));

    // the writer thread may still wait for the end of the attempt (at most 2 s) before it destroys the writer
    QVERIFY2(QTest::qWaitFor([&]() { return rwGuard.isNull(); }, 20000), "The purged writer was not destroyed");
    QVERIFY2(QTest::qWaitFor([&]() { return srv.peerClosed >= 1; }, 5000), "The server did not see the client close");
}

void TestRegressionCoverage::test_fileWriterFlushesWhileTlsHandshakeStalls()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    const QString fileName = uniqueName("regression_t4") + ".log";
    removeIfExists(fileName);

    WriterConfig fwc;
    fwc.writerFlushSecs = 1;

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 3600;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t4"), 1);
    Logger *fileLogger = ul->createFileLogger("T4File", fileName, fwc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    Logger *netLogger = ul->createNetworkLogger("T4Net", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    QVERIFY2(QTest::qWaitFor([&]() { return !srv.data.isEmpty(); }, 10000), "No ClientHello arrived");

    const QString marker = "T4_marker_" + uniqueName("x");
    fileLogger->log(UNQL::LOG_INFO, "%s", qPrintable(marker));
    const bool found = QTest::qWaitFor([&]() { return readFile(fileName).contains(marker); }, 3000);

    delete netLogger;
    delete fileLogger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);

    QVERIFY2(found, "The file writer did not flush within 3 s while the TLS writer was stalled");
}

void TestRegressionCoverage::test_tlsConnectTimesOutAndRetries()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv;
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 1;

    const QString text = "T5_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t5"), 1);
    Logger *logger = ul->createNetworkLogger("T5Logger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));

    QVERIFY2(QTest::qWaitFor([&]() { return srv.accepted >= 1; }, 10000), "No connection arrived");

    // no overlapping attempts while the first one is still running (it times out after 10 s)
    QTest::qWait(8000);
    const int acceptedDuring = srv.accepted;

    const bool retried = QTest::qWaitFor([&]() { return srv.accepted >= 2; }, 15000);
    const int closedByClient = srv.peerClosed;
    const bool textLeaked = srv.data.contains(text.toLatin1());

    delete logger;
    ul->purgeUnusedWriters();

    QCOMPARE(acceptedDuring, 1);
    QVERIFY2(retried, "The writer never retried after a stalled TLS handshake");
    QVERIFY2(closedByClient >= 1, "The client did not close the stalled connection");
    QVERIFY2(!textLeaked, "The log text reached a server that never completed the handshake");
}

void TestRegressionCoverage::test_tcpWriterConnectsWhenServerStartsLater()
{
    quint16 port = 0;
    {
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        port = probe.serverPort();
        probe.close();
    }

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.reconnectionSecs = 1;
    wc.writerFlushSecs = 1;

    const QString text = "T6_message_" + uniqueName("x");
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t6"), 1);
    Logger *logger = ul->createNetworkLogger("T6Logger", "127.0.0.1", port, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text));

    QTest::qWait(1500);
    FakeServer srv;
    QVERIFY(srv.listenOn(port));

    const bool got = QTest::qWaitFor([&]() { return srv.data.contains(text.toLatin1()); }, 10000);

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(got, "The writer did not connect to a server that started later");
}

#ifndef Q_OS_WIN
void TestRegressionCoverage::test_failedTlsAttemptsAreCountedOnce()
{
    if (!QSslSocket::supportsSsl())
        QSKIP("TLS is not available");

    FakeServer srv(FakeServer::CloseAtOnce);
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TLS;
    wc.reconnectionSecs = 1;

    QThread thread;
    ProbeWriter *writer = new ProbeWriter("127.0.0.1", srv.port(), wc);
    writer->moveToThread(&thread);
    thread.start();
    writer->run();

    QTest::qWait(4500);
    const int accepted = srv.accepted;
    const QStringList texts = writer->queuedTexts();
    int failures = 0, disconnections = 0;
    for (const QString &s : texts) {
        if (s.contains("Connection fail to server"))
            ++failures;
        if (s.contains("Disconnected from server"))
            ++disconnections;
    }

    QMetaObject::invokeMethod(writer, [writer]() { delete writer; }, Qt::BlockingQueuedConnection);
    thread.quit();
    QVERIFY(thread.wait(15000));

    QVERIFY2(accepted >= 2, qPrintable(QString("only %1 connections").arg(accepted)));
    QVERIFY2(failures >= 2, qPrintable(QString("%1 'Connection fail' messages: %2").arg(failures).arg(texts.join(" | "))));
    QVERIFY2(disconnections == 0, qPrintable(QString("%1 'Disconnected from server' messages for attempts that never succeeded").arg(disconnections)));
}
#endif

void TestRegressionCoverage::test_tcpWriterReconnectsAfterServerClosed()
{
    FakeServer srv(FakeServer::CloseAfterText);
    const QString text1 = "T8_first_" + uniqueName("x");
    const QString text2 = "T8_second_" + uniqueName("x");
    srv.closeText = text1.toLatin1();
    QVERIFY(srv.listenOn());

    WriterConfig wc;
    wc.netProtocol = UNQL::TCP;
    wc.reconnectionSecs = 1;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_t8"), 1);
    Logger *logger = ul->createNetworkLogger("T8Logger", "127.0.0.1", srv.port(), wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text1));
    QVERIFY2(QTest::qWaitFor([&]() { return srv.data.contains(text1.toLatin1()); }, 5000), "First message not received");
    QTest::qWait(300); // the client notices the close

    logger->log(UNQL::LOG_INFO, "%s", qPrintable(text2));
    const bool got = QTest::qWaitFor([&]() { return srv.data.contains(text2.toLatin1()); }, 8000);
    const int accepted = srv.accepted;

    delete logger;
    ul->purgeUnusedWriters();

    QVERIFY2(got, "Second message not received after the server closed the connection");
    QVERIFY2(accepted >= 2, "No second connection");
}
#endif

void TestRegressionCoverage::test_getVerbosityLevelWhileOtherThreadsStream()
{
    // getVerbosityLevel() reads the per-thread stream buffers; the streaming threads insert and remove their entry
    // in the same map, so the read needs the lock of the buffers.
    const QString fileName = uniqueName("regression_verbosity_race") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    wc.maxMessageNum = 0;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_verbosity_race"), 1);
    Logger *logger = ul->createFileLogger("VerbosityRace", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    logger->setVerbosityDefaultLevel(UNQL::LOG_WARNING);

    std::atomic<bool> stop(false);
    std::vector<std::thread> workers;
    for (int t = 0; t < 4; ++t) {
        workers.emplace_back([logger, &stop]() {
            int i = 0;
            while (!stop.load())
                *logger << UNQL::LOG_INFO << "x" << i++ << UNQL::eom;
        });
    }
    int wrong = 0;
    QElapsedTimer clock;
    clock.start();
    for (int n = 0; n < 100000 && clock.elapsed() < 1500; ++n) {
        if (logger->getVerbosityLevel() != static_cast<int>(UNQL::LOG_WARNING))
            ++wrong;
    }
    stop = true;
    for (std::thread &w : workers)
        w.join();
    QCOMPARE(wrong, 0);

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_writerSettersWhileLoggingAndFlushing()
{
    // Setters of the writer configuration called from other threads while two threads log and a third flushes.
    // None of them drops or reorders a message.
    const QString fileName = uniqueName("regression_setters_race") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    wc.maxMessageNum = 0;
    wc.maxFileSize = 1000;
    wc.maxFileNum = 5;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_setters_race"), 1);
    Logger *logger = ul->createFileLogger("SettersRace", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    LogWriter &writer = ul->getFileWriter(fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    FileWriter *fw = dynamic_cast<FileWriter*>(&writer);
    QVERIFY(fw != nullptr);

    std::atomic<bool> stop(false);
    const int loggers = 2;
    std::vector<int> logged(loggers, 0);
    std::vector<std::thread> workers;
    for (int t = 0; t < loggers; ++t) {
        workers.emplace_back([logger, &stop, &logged, t]() {
            int i = 0;
            while (!stop.load()) {
                *logger << QString("T%1").arg(t) << "msg" << i << "end" << UNQL::eom;
                logged[t] = ++i;
                if (i % 50 == 0)
                    std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
        });
    }
    workers.emplace_back([logger, &stop]() {
        while (!stop.load()) {
            logger->flush();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    workers.emplace_back([&writer, fw, &stop]() {
        bool odd = false;
        while (!stop.load()) {
            writer.setMaximumAllowedMessages(odd ? 10000000 : 0);
            writer.setSleepingMilliSecs(odd ? 6000 : 5000);
            fw->setLogfileMaxSize(odd ? 2000 : 1000);
            fw->setLogfileRotationRange(odd ? 6 : 5);
            odd = !odd;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    workers.emplace_back([&writer, wc, &stop]() {
        bool odd = false;
        while (!stop.load()) {
            WriterConfig c = wc;
            c.writerFlushSecs = odd ? 3601 : 3600;
            writer.setWriterConfig(c);
            odd = !odd;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    QTest::qWait(1000);
    stop = true;
    for (std::thread &w : workers)
        w.join();
    writer.setMaximumAllowedMessages(0);
    logger->flush();

    const QStringList messages = messagesOfModule(readFile(fileName), "SettersRace");
    const QRegularExpression re("^\\[INFO\\] T(\\d+) msg (\\d+) end$");
    std::vector<int> next(loggers, 0);
    for (const QString &m : messages) {
        const QRegularExpressionMatch match = re.match(m);
        QVERIFY2(match.hasMatch(), qPrintable("unexpected line: " + m));
        const int t = match.captured(1).toInt();
        QCOMPARE(match.captured(2).toInt(), next[t]);
        ++next[t];
    }
    for (int t = 0; t < loggers; ++t) {
        QVERIFY(logged[t] > 0);
        QCOMPARE(next[t], logged[t]);
    }

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_setSleepingMilliSecsChangesRunningTimer()
{
    const QString fileName = uniqueName("regression_sleeping_running") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_sleeping_running"), 1);
    Logger *logger = ul->createFileLogger("SleepingRunning", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    LogWriter &writer = ul->getFileWriter(fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);

    QTest::qWait(500); // the timer of the writer has started
    writer.setSleepingMilliSecs(1000);
    *logger << "message after the change" << UNQL::eom;
    QTRY_VERIFY_WITH_TIMEOUT(readFile(fileName).contains("message after the change"), 5000);

    delete logger;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_subSecondIntervalNeverSpins()
{
    // A sub-second interval lasts until the writer is dormant; the restart then uses writerFlushSecs with a minimum
    // of one second, never a 0 ms timer that writes an idle mark at every turn of the event loop.
    const QString fileName = uniqueName("regression_subsecond") + ".log";
    removeIfExists(fileName);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    wc.writeIdleMark = true;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_subsecond"), 1);
    Logger *logger = ul->createFileLogger("SubSecond", fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    LogWriter &writer = ul->getFileWriter(fileName, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QTest::qWait(300);
    writer.setSleepingMilliSecs(200);
    delete logger; // the writer is dormant
    QTest::qWait(200);

    const QString marker = " -- MARK -- ";
    const int before = readFile(fileName).count(marker);
    // the configuration the writer has now (writerFlushSecs 0 after the 200 ms), so that the new logger does not replace it
    const WriterConfig current = writer.getWriterConfig();
    Logger *again = ul->createFileLogger("SubSecond", fileName, current, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    // the first tick (after 1 s) writes the messages of the reactivation, the second one (after 2 s) an idle mark:
    // at least one mark shows that the timer runs again, at most three that it runs about once a second
    QTest::qWait(2500);
    const int written = readFile(fileName).count(marker) - before;
    qInfo() << "idle marks written after the reactivation:" << written;
    QVERIFY2(written >= 1 && written <= 3, qPrintable(QString("%1 idle marks in 2.5 s").arg(written)));

    delete again;
    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

void TestRegressionCoverage::test_instanceDefaultsChangedWhileCreatingLoggers()
{
    const QString fileName = uniqueName("regression_defaults_race") + ".log";
    removeIfExists(fileName);
    const QString f1("yyyy-MM-dd hh:mm:ss");
    const QString f2("hh:mm:ss.zzz");
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_defaults_race"), 1);
    ul->setTimeStampFormat(f1);

    std::atomic<bool> stop(false);
    std::atomic<int> created(0), wrongFormat(0), failed(0);
    std::thread setter([ul, &stop, &f1, &f2]() {
        bool odd = false;
        while (!stop.load()) {
            ul->setTimeStampFormat(odd ? f2 : f1);
            ul->setDefaultLogLevel(odd ? UNQL::LOG_WARNING : UNQL::LOG_INFO);
            ul->setDefaultPrintTag(odd);
            odd = !odd;
        }
    });
    std::thread creator([ul, &stop, &f1, &f2, &fileName, &wc, &created, &wrongFormat, &failed]() {
        while (!stop.load()) {
            int result = UNQL::UnqlErrorNoError;
            Logger *l = ul->createFileLogger("DefaultsRace", fileName, wc, result);
            if (result != UNQL::UnqlErrorNoError || !l) {
                ++failed;
                continue;
            }
            const QString fmt = l->getTStampFmtString();
            if (fmt != f1 && fmt != f2)
                ++wrongFormat;
            ++created;
            delete l;
        }
    });
    QTest::qWait(1000);
    stop = true;
    setter.join();
    creator.join();
    QCOMPARE(failed.load(), 0);
    QCOMPARE(wrongFormat.load(), 0);
    QVERIFY(created.load() > 0);
    Q_UNUSED(ok);

    ul->purgeUnusedWriters();
    removeIfExists(fileName);
}

#ifdef ENABLE_UNQL_DBLOG
void TestRegressionCoverage::test_dbWriterCreatesTableAndLogsEvents()
{
    const QString dbFile = uniqueName("regression_db_events") + ".sqlite";
    removeIfExists(dbFile);

    WriterConfig wc;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_db_events"), 1);

    Logger *logger = ul->createDbLogger("TestDbModule", dbFile, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    // the logger's writer, to wait for its deletion below
    LogWriter &dw = ul->getDbWriter(dbFile, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> dwGuard(&dw);

    logger->log(UNQL::LOG_INFO, "Info message in SQLite");
    logger->log(UNQL::LOG_WARNING, "Warning message in SQLite");
    logger->flush();

    delete logger;
    ul->purgeUnusedWriters();
    // purgeUnusedWriters() deletes the writer later on its pool thread (deleteLater). Its destructor deletes the database
    // handler, whose own logger keeps NRDBH.log open until then; Windows cannot delete an open file, so removing
    // NRDBH.log at the end of this test needs the writer gone.
    QTRY_VERIFY2(dwGuard.isNull(), "DbWriter was not deleted by purgeUnusedWriters()");

    QVERIFY2(QFile::exists(dbFile), "Database file was not created");

    const QString connName = uniqueName("verify_db_conn");
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
        db.setDatabaseName(dbFile);
        QVERIFY2(db.open(), "Failed to open SQLite database directly");

        // Verify ul_level table
        QSqlQuery qLevel(db);
        QVERIFY(qLevel.exec("SELECT COUNT(*) FROM ul_level"));
        QVERIFY(qLevel.next());
        QVERIFY2(qLevel.value(0).toInt() >= 7, "ul_level has missing rows");

        // Verify ul_event table
        QSqlQuery qEvent(db);
        QVERIFY(qEvent.exec("SELECT module, level, message FROM ul_event WHERE module = 'TestDbModule' ORDER BY id ASC"));

        QVERIFY(qEvent.next());
        QCOMPARE(qEvent.value(0).toString(), QString("TestDbModule"));
        QCOMPARE(qEvent.value(1).toInt(), static_cast<int>(UNQL::LOG_INFO));
        QCOMPARE(qEvent.value(2).toString(), QString("Info message in SQLite"));

        QVERIFY(qEvent.next());
        QCOMPARE(qEvent.value(0).toString(), QString("TestDbModule"));
        QCOMPARE(qEvent.value(1).toInt(), static_cast<int>(UNQL::LOG_WARNING));
        QCOMPARE(qEvent.value(2).toString(), QString("Warning message in SQLite"));

        db.close();
    }
    QSqlDatabase::removeDatabase(connName);
    removeIfExists(dbFile);
    removeIfExists("NRDBH.log");
}

void TestRegressionCoverage::test_dbWriterDormantLifecycleAndPurge()
{
    const QString dbFile = uniqueName("regression_db_lifecycle") + ".sqlite";
    removeIfExists(dbFile);

    WriterConfig wc;
    wc.writerFlushSecs = 1;

    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_db_lifecycle"), 1);

    LogWriter &dw = ul->getDbWriter(dbFile, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> dwGuard(&dw);

    Logger *l1 = ul->createDummyLogger("DbL1", wc);
    Logger *l2 = ul->createDummyLogger("DbL2", wc);

    QCOMPARE(ul->addWriterToLogger(l1, dw), 0);
    QCOMPARE(ul->addWriterToLogger(l2, dw), 0);

    delete l2;
    ul->purgeUnusedWriters();
    QVERIFY2(!dwGuard.isNull(), "DbWriter was purged while l1 was still attached");

    delete l1; // Transitions to dormant (refcount == 1)
    ul->purgeUnusedWriters();
    QTest::qWait(100);
    QVERIFY2(dwGuard.isNull(), "Dormant DbWriter was not purged by purgeUnusedWriters()");

    removeIfExists(dbFile);
    removeIfExists("NRDBH.log");
}

void TestRegressionCoverage::test_dbWriterMaxSizeSetterWhileLogging()
{
    const QString dbFile = uniqueName("regression_db_maxsize") + ".sqlite";
    removeIfExists(dbFile);
    WriterConfig wc;
    wc.writerFlushSecs = 3600;
    int ok = UNQL::UnqlErrorNoError;
    UniqLogger *ul = UniqLogger::instance(uniqueName("UL_db_maxsize"), 1);
    Logger *logger = ul->createDbLogger("DbMaxSize", dbFile, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    LogWriter &lw = ul->getDbWriter(dbFile, wc, ok);
    QCOMPARE(ok, UNQL::UnqlErrorNoError);
    QPointer<LogWriter> dwGuard(&lw);
    DbWriter *dw = dynamic_cast<DbWriter*>(&lw);
    QVERIFY(dw != nullptr);

    std::atomic<bool> stop(false);
    std::thread setter([dw, &stop]() {
        int v = 1;
        while (!stop.load())
            dw->setLogfileMaxSize(v = (v == 1 ? 2 : 1));
    });
    std::thread flusher([logger, &stop]() {
        int i = 0;
        while (!stop.load()) {
            *logger << "db message" << i++ << UNQL::eom;
            if (i % 20 == 0)
                logger->flush();
        }
    });
    QTest::qWait(700);
    stop = true;
    setter.join();
    flusher.join();
    logger->flush();

    delete logger;
    ul->purgeUnusedWriters();
    QTRY_VERIFY2(dwGuard.isNull(), "DbWriter was not deleted by purgeUnusedWriters()");

    const QString connName = uniqueName("verify_db_maxsize");
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
        db.setDatabaseName(dbFile);
        QVERIFY2(db.open(), "Failed to open SQLite database directly");
        QSqlQuery q(db);
        QVERIFY(q.exec("SELECT COUNT(*) FROM ul_event WHERE module = 'DbMaxSize'"));
        QVERIFY(q.next());
        QVERIFY2(q.value(0).toInt() > 0, "no message in the database");
        db.close();
    }
    QSqlDatabase::removeDatabase(connName);
    removeIfExists(dbFile);
    removeIfExists("NRDBH.log");
}
#endif

QTEST_MAIN(TestRegressionCoverage)

#include "tst_testregressioncoverage.moc"
