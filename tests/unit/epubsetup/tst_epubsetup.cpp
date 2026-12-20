#include "core/epubsetup.h"
#include <QCryptographicHash>
#include <QTemporaryDir>
#include <QTest>

namespace {
const QByteArray standard = "epub:@EPUB_file:1:pbo-epub.app,eink-reader_with_blink.app,eink-reader_with_epub2.app:ICON_EPUB\n";
const QByteArray custom = "# test\r\npdf:custom\r\nepub:@EPUB_file:1:other.app:ICON_EPUB";

struct Device {
    QTemporaryDir root;
    EpubSetup setup{root.path()};
    QString config = root.filePath("system/config");
    QString file = config + "/extensions.cfg";
    QString state = config + "/.pbo-epub-v25";
    QString handler = root.filePath("system/bin/pbo-epub.app");

    Device()
    {
        QVERIFY(root.isValid());
        QVERIFY(QDir().mkpath(config));
        QVERIFY(QDir().mkpath(root.filePath("applications/pbookorbit")));
        QCOMPARE(setup.ensureHandler(), "installed");
        put(root.filePath("applications/pbookorbit/pbookorbit"), "client");
        put(config + "/handlers.cfg", "per-book");
    }
    void put(const QString &name, const QByteArray &data)
    {
        QFile f(name);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(data), data.size());
    }
    QByteArray bytes(const QString &name)
    {
        QFile f(name);
        if (!f.open(QIODevice::ReadOnly))
            return {};
        return f.readAll();
    }
};
}

class TestEpubSetup : public QObject
{
    Q_OBJECT
private slots:
    void firstLaunch()
    {
        Device d;
        const auto script = d.bytes(":/epub-handler.sh");
        QVERIFY(script.startsWith("#!/bin/sh\n"));
        QVERIFY(d.bytes(d.handler).startsWith(script));
        QVERIFY(QFileInfo(d.handler).isExecutable());
        QCOMPARE(d.setup.ensureHandler(), "current");
        QCOMPARE(d.setup.status(), "off");
        QVERIFY(!QFile::exists(d.file));
        QVERIFY(!QFile::exists(d.state));
        QVERIFY(QFile::setPermissions(d.handler, QFile::ReadOwner | QFile::WriteOwner));
        QCOMPARE(d.setup.ensureHandler(), "updated");
        QVERIFY(QFileInfo(d.handler).isExecutable());
    }

    void upgradeAndRepair()
    {
        Device d;
        d.put(d.file, custom);
        QCOMPARE(d.setup.setEnabled(true), "on");
        const auto expected = d.bytes(d.handler);
        const auto active = d.bytes(d.file);
        const auto legacy = d.bytes(QFINDTESTDATA("legacy-handler.txt"));
        QVERIFY(!legacy.isEmpty());
        d.put(d.handler, legacy);
        QCOMPARE(d.setup.ensureHandler(), "updated");
        QCOMPARE(d.bytes(d.handler), expected);
        // Future bundled releases can update a stamped starter without
        // needing an inventory of every earlier app build.
        const QByteArray old = "#!/bin/sh\n# previous build\n";
        d.put(d.handler, old + "# PBookOrbit handler SHA-256 "
              + QCryptographicHash::hash(old, QCryptographicHash::Sha256).toHex() + '\n');
        QCOMPARE(d.setup.ensureHandler(), "updated");
        QCOMPARE(d.bytes(d.handler), expected);
        QCOMPARE(d.setup.status(), "on");
        QVERIFY(QFile::remove(d.handler));
        QCOMPARE(d.setup.ensureHandler(), "installed");
        QCOMPARE(d.bytes(d.handler), expected);
        QCOMPARE(d.bytes(d.file), active);
        QCOMPARE(d.bytes(d.state + "/original"), custom);
        QCOMPARE(d.bytes(d.state + "/active"), active);
        QCOMPARE(d.bytes(d.config + "/handlers.cfg"), "per-book");
        QCOMPARE(d.setup.setEnabled(false), "off");
        QCOMPARE(d.bytes(d.file), custom);
    }

    void protectLocalChanges()
    {
        Device d;
        QCOMPARE(d.setup.setEnabled(true), "on");
        const auto edited = d.bytes(d.handler) + "# local edit\n";
        d.put(d.handler, edited);
        QCOMPARE(d.setup.ensureHandler(), "conflict");
        QCOMPARE(d.bytes(d.handler), edited);
        QCOMPARE(d.setup.status(), "on-handler-conflict");
        QCOMPARE(d.setup.setEnabled(false), "off");
        d.put(d.handler, "#!/bin/sh\necho custom\n");
        QCOMPARE(d.setup.ensureHandler(), "conflict");
        QCOMPARE(d.setup.setEnabled(true), "handler-conflict");
        QCOMPARE(d.bytes(d.handler), "#!/bin/sh\necho custom\n");
    }

    void unsafeHandlerPaths()
    {
        Device d;
        QVERIFY(QFile::remove(d.handler));
        QVERIFY(QFile::link(d.config + "/handlers.cfg", d.handler));
        QCOMPARE(d.setup.ensureHandler(), "conflict");
        QCOMPARE(d.bytes(d.config + "/handlers.cfg"), "per-book");
        QVERIFY(QFile::remove(d.handler));
        const auto bin = d.root.filePath("system/bin");
        QVERIFY(QDir().rmdir(bin));
        QVERIFY(QFile::link(d.config, bin));
        QCOMPARE(d.setup.ensureHandler(), "conflict");
        QVERIFY(!QFile::exists(d.config + "/pbo-epub.app"));
    }

    void roundTrip_data()
    {
        QTest::addColumn<QByteArray>("input");
        QTest::addColumn<QByteArray>("output");
        QTest::newRow("absent") << QByteArray() << standard;
        QTest::newRow("empty") << QByteArray("") << standard;
        QTest::newRow("other") << QByteArray("pdf:custom") << ("pdf:custom\n" + standard);
        QTest::newRow("custom") << custom << QByteArray(custom).replace("other.app", "pbo-epub.app,other.app");
    }
    void roundTrip()
    {
        QFETCH(QByteArray, input);
        QFETCH(QByteArray, output);
        Device d;
        if (!input.isNull())
            d.put(d.file, input);
        QCOMPARE(d.setup.status(), "off");
        QCOMPARE(d.setup.setEnabled(true), "on");
        QCOMPARE(d.setup.setEnabled(true), "on");
        QCOMPARE(d.bytes(d.file), output);
        EpubSetup reopened(d.root.path());
        QCOMPARE(reopened.status(), "on");
        QCOMPARE(reopened.setEnabled(false), "off");
        QCOMPARE(reopened.setEnabled(false), "off");
        QCOMPARE(QFile::exists(d.file), !input.isNull());
        QCOMPARE(d.bytes(d.file), input);
        QCOMPARE(d.bytes(d.config + "/handlers.cfg"), "per-book");
        QVERIFY(!QFile::exists(d.state));
    }
    void v27Backup()
    {
        Device d;
        QVERIFY(QDir().mkdir(d.state));
        d.put(d.state + "/absent", "");
        d.put(d.state + "/active", standard);
        d.put(d.file, standard);
        QCOMPARE(d.setup.status(), "on");
        QVERIFY(QFile::remove(d.handler));
        QCOMPARE(d.setup.status(), "on-missing");
        QCOMPARE(d.setup.setEnabled(false), "off");
        QVERIFY(!QFile::exists(d.file));
        QCOMPARE(d.setup.status(), "missing");
        QCOMPARE(d.setup.setEnabled(true), "missing");
        QVERIFY(!QFile::exists(d.file));
    }
    void externalChange()
    {
        Device d;
        d.put(d.file, custom);
        QCOMPARE(d.setup.setEnabled(true), "on");
        const auto edited = d.bytes(d.file) + "\npdf:updated";
        d.put(d.file, edited);
        QCOMPARE(d.setup.status(), "conflict");
        QCOMPARE(d.setup.setEnabled(false), "conflict");
        QCOMPARE(d.bytes(d.file), edited);
        QCOMPARE(d.bytes(d.state + "/original"), custom);
    }
    void manualAndIncomplete()
    {
        Device d;
        d.put(d.file, standard);
        QCOMPARE(d.setup.status(), "on");
        QCOMPARE(d.setup.setEnabled(false), "conflict");
        QVERIFY(QDir().mkdir(d.state));
        d.put(d.state + "/active", standard);
        QCOMPARE(d.setup.setEnabled(false), "conflict");
        QCOMPARE(d.bytes(d.file), standard);
    }
    void unsafeInput()
    {
        Device d;
        QVERIFY(QFile::link(d.handler, d.file));
        QCOMPARE(d.setup.setEnabled(true), "conflict");
        QCOMPARE(d.setup.ensureHandler(), "current");
        QVERIFY(QFile::remove(d.file));
        d.put(d.file, custom + "\n" + custom);
        QCOMPARE(d.setup.setEnabled(true), "conflict");
        QCOMPARE(d.bytes(d.file), custom + "\n" + custom);
    }
};
QTEST_GUILESS_MAIN(TestEpubSetup)
#include "tst_epubsetup.moc"
