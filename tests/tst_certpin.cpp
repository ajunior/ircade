#include "ircconnection.h"

#include <QSignalSpy>
#include <QSslKey>
#include <QSslServer>
#include <QSslSocket>
#include <QTest>

using namespace ircade;

// TLS certificate pinning (security.md §1). A self-signed cert fails normal CA
// verification, so it must connect only when its SHA-256 is pinned; any other
// pin must abort the handshake instead of silently trusting the peer.
//
// The cert/key below are a throwaway self-signed pair generated for this test
// (CN=ircade-test, 100-year validity so the test does not rot). Pinning ignores
// validity, so expiry is irrelevant here.
class TestCertPin : public QObject
{
    Q_OBJECT

    static QByteArray certPem()
    {
        return
            "-----BEGIN CERTIFICATE-----\n"
            "MIIDDzCCAfegAwIBAgIURRPQYs6lG4DTr7mizveazEibfbMwDQYJKoZIhvcNAQEL\n"
            "BQAwFjEUMBIGA1UEAwwLaXJjYWRlLXRlc3QwIBcNMjYwNzIyMDQzMDIyWhgPMjEy\n"
            "NjA2MjgwNDMwMjJaMBYxFDASBgNVBAMMC2lyY2FkZS10ZXN0MIIBIjANBgkqhkiG\n"
            "9w0BAQEFAAOCAQ8AMIIBCgKCAQEAxPyVaFw72tgWFI6dUiT2MC1ip8J8G38lMmgA\n"
            "DeMGyu6vx6Y6y6dxL3m5znJRb3WZC1Lrs57LqZTKY5grvjiqvhWjuxRtfuVy6wIx\n"
            "ISa4k/op+4AVdtLEmC0A/S/QByXE6hghHHBM2aE4M1i/PXQmXug/3oZTTNwuYcQG\n"
            "TIU0AiAubonIlu+Pw/NgppSREQQ2PQPpmFNvj/qhTlGWiv8FJMGoNMZjn6VBbC8b\n"
            "qxsGoT+IZvrXn+YUNh7vui3YxTmh/7Vqk5qzloCJku3so4VHqeUu1r8syw0fNnOI\n"
            "dYU7Fyrn++wY10r8OWWo5XfBaAtIzJ1ncYycpXlsGsAbbnKGwwIDAQABo1MwUTAd\n"
            "BgNVHQ4EFgQUUdIck4RzBBFtMj40T1jr2+RO4PswHwYDVR0jBBgwFoAUUdIck4Rz\n"
            "BBFtMj40T1jr2+RO4PswDwYDVR0TAQH/BAUwAwEB/zANBgkqhkiG9w0BAQsFAAOC\n"
            "AQEAG+fLTvBCnPgKYknFPPVQFr+qgb6gv7pF+nZh+PjpJHA85uj+lKUEj6VGhiPN\n"
            "sQ3DJBZR3vtLPCpeITs8GxXKuB7S3FckOdHjCUm+U434Znlt1fkhs+NjAl/m10IL\n"
            "ArFVGvOigxr7oqpFUo7FSohnupD5tyjU0b5j2o4aj7PFCVDvIYBfkdB7VEXnxY34\n"
            "3Gdrb/R9X7snurzIKR21NQM4EF5NIT5FpxYrXw0pjYw0j2d8DfWtv9YIpBumxM0c\n"
            "vGzORwHqq8BVfrjv0Mf0AS3gQf8DhZnTcQ/JCo4FTThRhievI8dK+XSVCw9ZMPGF\n"
            "Ww7MfeVvAx8aBXR0Ud+kRSkRKQ==\n"
            "-----END CERTIFICATE-----\n";
    }

    static QByteArray keyPem()
    {
        return
            "-----BEGIN PRIVATE KEY-----\n"
            "MIIEvgIBADANBgkqhkiG9w0BAQEFAASCBKgwggSkAgEAAoIBAQDE/JVoXDva2BYU\n"
            "jp1SJPYwLWKnwnwbfyUyaAAN4wbK7q/HpjrLp3EvebnOclFvdZkLUuuznsuplMpj\n"
            "mCu+OKq+FaO7FG1+5XLrAjEhJriT+in7gBV20sSYLQD9L9AHJcTqGCEccEzZoTgz\n"
            "WL89dCZe6D/ehlNM3C5hxAZMhTQCIC5uiciW74/D82CmlJERBDY9A+mYU2+P+qFO\n"
            "UZaK/wUkwag0xmOfpUFsLxurGwahP4hm+tef5hQ2Hu+6LdjFOaH/tWqTmrOWgImS\n"
            "7eyjhUep5S7WvyzLDR82c4h1hTsXKuf77BjXSvw5Zajld8FoC0jMnWdxjJyleWwa\n"
            "wBtucobDAgMBAAECggEABUJjbEiVEf5vS2sDfUdWFrMjPmhDzSVWy6tdpDR5sacn\n"
            "cXB3HIl4Kuw6gnaXXuNsdmeA3GPhv45giAYh5rgZmdzl+j03wGNaxIva73rBFF/y\n"
            "zXgb0hDoElralL1KXGtK5qfwd/nPdzIKHGSUB1o+CPS5m9KnS3Bpo2io25f164z2\n"
            "UN+I/XmUCTHw4XxnouyU3jMOMr4+8dB11CvfKksqeEb6+Cu7BrjVVwAQAvnXUd0e\n"
            "XpNYKm1jNpdEc25qleDxxWbq0xVPBa3f7zkOm1P8P7RuNo1R6rZWGyCEr4AHF4EU\n"
            "ma9xXyqQdk3GF/7YgZF1X5yTVfagHK9CnEf1RI3/yQKBgQDyo7lHS+JuQVHbjTiz\n"
            "N8zj+BJ3OXYmf6fAOuOWViOwccorOOhYRBQj2NRD42nt94LAxbH2ct5lIISGDXZP\n"
            "Ul+GpHj2Wh7gp+C13Ki8WN0One10vMpRgoclNhmgkm3Sv43ZnQQfJesZn4/9Hs6G\n"
            "LejRXWwcl1zeUtbsibIUXAsjmwKBgQDP1VTLcu3Qq7jBuBjlAOL2gmwLxtPKv+nn\n"
            "XgVZJAbwpjYa2rWwXh5UfSF4UexJhL2v2fTYeFIVfc85DYHsYEbPKeEcnK27lWXp\n"
            "mr8idA2K5q1wt51xmjFhVlTLBLNgAMfQy729Cwtsg0xjZz/pLpTqPpKyCmFW8mnz\n"
            "uhfXqYl/+QKBgCTWkqSucrxGkoUA1eDv0d2ypisPwE5sBy36Qt9qSJTbUdRqGWx9\n"
            "OYmPu/pqpoSIlYNrAG/oVLeJzlUD6jh0yygIBI1ydUmqc0VpMP0XiMhVVd3pY9Yo\n"
            "ORh/NDjawm3Cw2iMnDmWajFDtnq5mKVqhvRyeJ2GpYTjktnqtey9ZLuNAoGBAIJU\n"
            "26oB1pTHO0NwOVxSpAHGZA82jlZU50/KLDxsVVXQRZmtkcaaHxcIqVaUuUKZVYLT\n"
            "gbHGMmN709mJWPJspbsAHkUdE+3QkGpgOoBWmq+CXT2UR82XzmOmCeKOfhY0JxoO\n"
            "ylukc3OHGv4zH2cRaR1ERCYWUFiACGVpS85YaPuxAoGBAPJvftge/8vmNlx1diWZ\n"
            "dwr0FmfowmsVZLw5UlizkVik0u7EL7XbsMuwf3dtIAwj1HnrG5JQ4MEG6urhRYuR\n"
            "bbjxvCpbluTJK+qaEJip53Nt8J3r3pbJBbD7xFw9c2jSMtU5w6evLJC0ds4X3dOW\n"
            "jqEoJEjZv5JZAX8ywgP9ni+a\n"
            "-----END PRIVATE KEY-----\n";
    }

    QSslServer *m_server = nullptr;

    IrcConnection::Config config() const
    {
        IrcConnection::Config cfg;
        cfg.host = QStringLiteral("127.0.0.1");
        cfg.port = m_server->serverPort();
        cfg.tls = true;
        cfg.nick = QStringLiteral("tester");
        cfg.autoReconnect = false;
        return cfg;
    }

private slots:
    void initTestCase()
    {
        if (!QSslSocket::supportsSsl())
            QSKIP("TLS backend unavailable");

        const QSslCertificate cert(certPem(), QSsl::Pem);
        QVERIFY(!cert.isNull());
        const QSslKey key(keyPem(), QSsl::Rsa, QSsl::Pem);
        QVERIFY(!key.isNull());

        QSslConfiguration sslConfig = QSslConfiguration::defaultConfiguration();
        sslConfig.setLocalCertificate(cert);
        sslConfig.setPrivateKey(key);

        m_server = new QSslServer(this);
        m_server->setSslConfiguration(sslConfig);
        // Accept every connection; the client side is what we're testing.
        QVERIFY(m_server->listen(QHostAddress::LocalHost));
    }

    void correctPinConnects()
    {
        const QSslCertificate cert(certPem(), QSsl::Pem);
        auto cfg = config();
        cfg.pinnedCertSha256 =
            QCryptographicHash::hash(cert.toDer(), QCryptographicHash::Sha256).toHex();

        IrcConnection conn(cfg);
        QSignalSpy errSpy(&conn, &IrcConnection::errorOccurred);
        conn.open();

        // Reaching Registering means the TLS handshake was accepted via the pin.
        const bool reached = QTest::qWaitFor(
            [&conn] { return conn.state() == IrcConnection::State::Registering; }, 5000);
        QVERIFY2(reached, "pinned self-signed cert was not accepted");
        QVERIFY(errSpy.isEmpty());
    }

    void wrongPinAborts()
    {
        auto cfg = config();
        // A valid-length but wrong SHA-256 (all zeroes).
        cfg.pinnedCertSha256 = QByteArray(64, '0');

        IrcConnection conn(cfg);
        QSignalSpy errSpy(&conn, &IrcConnection::errorOccurred);
        conn.open();

        QVERIFY(QTest::qWaitFor(
            [&conn] { return conn.state() == IrcConnection::State::Disconnected; }, 5000));
        QVERIFY(!errSpy.isEmpty());
        QVERIFY(errSpy.first().first().toString().contains(QStringLiteral("TLS")));
        // Must never have progressed past the handshake.
        QVERIFY(conn.state() != IrcConnection::State::Registering);
        QVERIFY(conn.state() != IrcConnection::State::Ready);
    }

    void noPinRejectsSelfSigned()
    {
        // Without a pin, a self-signed cert fails CA verification and aborts.
        auto cfg = config(); // pinnedCertSha256 empty
        IrcConnection conn(cfg);
        QSignalSpy errSpy(&conn, &IrcConnection::errorOccurred);
        conn.open();

        QVERIFY(QTest::qWaitFor(
            [&conn] { return conn.state() == IrcConnection::State::Disconnected; }, 5000));
        QVERIFY(!errSpy.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestCertPin)
#include "tst_certpin.moc"
