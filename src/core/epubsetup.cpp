#include "core/epubsetup.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace {

constexpr int Limit = 1024 * 1024;
const QByteArray Handler = "pbo-epub.app";

struct Setup {
    explicit Setup(const QString &root)
        : config(root + "/system/config"), file(config + "/extensions.cfg"),
          state(config + "/.pbo-epub-v25"), lock(config + "/.pbo-epub-lock")
    {
    }

    QString config, file, state, lock;
    bool managed = false;
    bool absent = false;
    QByteArray original, active;

    QString backup() const { return state + (absent ? "/absent" : "/original"); }
};

bool safeDirectory(const QString &dir)
{
    const QFileInfo info(dir);
    return info.isDir() && !info.isSymLink() && info.canonicalFilePath() == dir;
}

bool readFile(const QString &path, QByteArray &bytes)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.isSymLink() || info.size() > Limit)
        return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    bytes = file.read(Limit + 1);
    return file.error() == QFile::NoError && bytes.size() == info.size() && !bytes.contains('\0');
}

// A null expected pointer means the file must still be absent.
bool matches(const QString &path, const QByteArray *expected)
{
    const QFileInfo info(path);
    QByteArray bytes;
    return !info.isSymLink() && (expected ? readFile(path, bytes) && bytes == *expected : !info.exists());
}

QString replaceFile(const QString &path, const QByteArray *expected, const QByteArray &bytes)
{
    const QString parent = QFileInfo(path).absolutePath();
    if (!safeDirectory(parent) || !matches(path, expected))
        return "conflict";
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
        return "error";
    if (!safeDirectory(parent) || !matches(path, expected))
        return "conflict";
    return file.commit() ? QString() : QString("error");
}

// Match the V25 shell starter exactly. Only insert into the fourth field,
// leaving the other bytes and line endings untouched.
QString rewrite(const QByteArray &input, QByteArray &output)
{
    int insert = -1;
    bool active = false;
    for (int start = 0; start < input.size();) {
        int end = input.indexOf('\n', start);
        if (end < 0)
            end = input.size();
        const auto line = input.mid(start, end - start);
        start = end + 1;
        if (line.left(5).toLower() != "epub:") {
            if (line.trimmed().left(5).toLower() == "epub:")
                return "conflict";
            continue;
        }
        if (insert >= 0)
            return "conflict";
        const int label = line.indexOf(':', 5);
        const int type = line.indexOf(':', label + 1);
        const int icon = line.indexOf(':', type + 1);
        if (label < 0 || type < 0 || icon <= type + 1)
            return "conflict";
        const QByteArray programs = line.mid(type + 1, icon - type - 1);
        active = programs == Handler || programs.startsWith(Handler + ',');
        if (!active && programs.contains(Handler))
            return "conflict";
        insert = end - int(line.size()) + type + 1;
    }
    if (active)
        return "on";
    output = input;
    if (insert >= 0) {
        output.insert(insert, Handler + ',');
    } else {
        if (!output.isEmpty() && !output.endsWith('\n'))
            output += '\n';
        output += "epub:@EPUB_file:1:pbo-epub.app,eink-reader_with_blink.app,eink-reader_with_epub2.app:ICON_EPUB\n";
    }
    return output.size() <= Limit ? "off" : "error";
}

QString inspect(Setup &setup)
{
    const QFileInfo file(setup.file), state(setup.state);
    if (file.isSymLink() || state.isSymLink() || (file.exists() && !file.isFile()))
        return "conflict";
    setup.managed = state.exists();
    if (!setup.managed) {
        setup.absent = !file.exists();
        if (!setup.absent && !readFile(setup.file, setup.original))
            return "error";
        return rewrite(setup.original, setup.active);
    }

    if (!safeDirectory(setup.state))
        return "conflict";
    const auto names = QDir(setup.state).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    setup.absent = names.contains("absent");
    if (names.size() != 2 || !names.contains("active") || !readFile(setup.backup(), setup.original)
        || (setup.absent && !setup.original.isEmpty()) || rewrite(setup.original, setup.active) != "off"
        || !matches(setup.state + "/active", &setup.active) || !matches(setup.file, &setup.active))
        return "conflict";
    return "on";
}

QByteArray digest(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

// Keep the installation fingerprint with the file, independent of login,
// database resets and the optional extensions.cfg backup.
const QByteArray stamp = "# PBookOrbit handler SHA-256 ";

QByteArray bundledHandler()
{
    QByteArray script;
    if (!readFile(":/epub-handler.sh", script) || !script.startsWith("#!/bin/sh\n")
            || !script.endsWith('\n') || script.contains('\r'))
        return {};
    return script + stamp + digest(script) + '\n';
}

bool managedHandler(const QByteArray &bytes)
{
    const auto at = bytes.lastIndexOf(stamp);
    if (at > 0 && bytes.at(at - 1) == '\n' && bytes.startsWith("#!/bin/sh\n"))
        return bytes.mid(at) == stamp + digest(bytes.left(at)) + '\n';

    // Exact bytes from the pre-bundling release archives, V25/26 to V29.2.
    static const QList<QByteArray> legacy{
        "93d7b0862ed352ee7d91eb7e14a960cb70402ca74fbaf1184f55c42c0dfe3e6c",
        "1286d13bc4a0218c255aac1bf9e800de4ee809763a18a0f73611b26756add4d2",
        "56e19419e35c16e85674568a5008525f9c8433437c4e9dbac2f5cf3e77b26659",
        "c4f297427d0d15b95233f1b57fc9c7acb7960951bcba32250acba726daca2567",
        "c946accbcf669f672a807c399b36da0a19fda4e1920208082a050f4e9d026572",
        "355c6e3b18ea0cd00f73a3ae140771eb4a2b495d435d945168ce97e564b622a1"
    };
    return legacy.contains(digest(bytes));
}

QString prerequisites(const QString &root)
{
    for (const auto *name : {"/system/bin/pbo-epub.app", "/applications/pbookorbit/pbookorbit"}) {
        const QFileInfo info(root + name);
        if (info.isSymLink() || (info.exists() && info.canonicalFilePath() != info.absoluteFilePath()))
            return "conflict";
        if (!info.isFile())
            return "missing";
    }
    const auto path = root + "/system/bin/pbo-epub.app";
    const auto bytes = bundledHandler();
    if (bytes.isEmpty())
        return "missing";
    if (!matches(path, &bytes))
        return "handler-conflict";
    if (!QFileInfo(path).isExecutable())
        return "missing";
    return {};
}

bool removeBackup(const Setup &setup)
{
    const auto active = setup.state + "/active";
    return safeDirectory(setup.state) && matches(active, &setup.active) && matches(setup.backup(), &setup.original)
        && QFile::remove(active) && QFile::remove(setup.backup()) && QDir().rmdir(setup.state);
}

QString install(const Setup &setup)
{
    if (!QDir().mkdir(setup.state))
        return "error";
    auto error = replaceFile(setup.backup(), nullptr, setup.original);
    if (!error.isEmpty()) {
        QDir().rmdir(setup.state);
        return error;
    }
    error = replaceFile(setup.state + "/active", nullptr, setup.active);
    if (!error.isEmpty()) {
        if (safeDirectory(setup.state) && matches(setup.backup(), &setup.original))
            QFile::remove(setup.backup());
        QDir().rmdir(setup.state);
        return error;
    }
    error = replaceFile(setup.file, setup.absent ? nullptr : &setup.original, setup.active);
    if (error.isEmpty())
        return "on";
    removeBackup(setup);
    return error;
}

QString restore(const Setup &setup)
{
    if (!setup.managed)
        return "conflict";
    if (setup.absent) {
        if (!safeDirectory(setup.config) || !matches(setup.file, &setup.active))
            return "conflict";
        if (!QFile::remove(setup.file))
            return "error";
    } else {
        const auto error = replaceFile(setup.file, &setup.active, setup.original);
        if (!error.isEmpty())
            return error;
    }
    return removeBackup(setup) ? "off" : "error";
}

struct Lock {
    QString path;
    ~Lock() { QDir().rmdir(path); }
};

}

EpubSetup::EpubSetup(const QString &root)
{
    const QFileInfo dir(QDir::cleanPath(root));
    if (!root.isEmpty() && dir.isDir() && !dir.isSymLink())
        m_root = dir.canonicalFilePath();
}

QString EpubSetup::ensureHandler() const
{
    const auto bytes = bundledHandler();
    if (bytes.isEmpty() || m_root.isEmpty() || !safeDirectory(m_root))
        return "error";
    const auto system = m_root + "/system";
    const auto bin = system + "/bin";
    for (const auto &dir : {system, bin}) {
        if (!matches(dir, nullptr) && !safeDirectory(dir))
            return "conflict";
        if (!safeDirectory(dir) && (!QDir().mkdir(dir) || !safeDirectory(dir)))
            return "error";
    }

    const auto path = bin + "/pbo-epub.app";
    const bool absent = matches(path, nullptr);
    QByteArray before;
    if (!absent) {
        if (!readFile(path, before) || (before != bytes && !managedHandler(before)))
            return "conflict";
        if (before == bytes && QFileInfo(path).isExecutable())
            return "current";
    }

    // Prepare the executable before the atomic rename. FAT may supply
    // execution permission through mount options rather than chmod.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.flush())
        return "error";
    const auto permissions = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
        | QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther;
    if (!file.setPermissions(permissions) && !(file.permissions() & QFile::ExeOwner))
        return "error";
    if (!safeDirectory(bin) || !matches(path, absent ? nullptr : &before))
        return "conflict";
    if (!file.commit() || !matches(path, &bytes) || !QFileInfo(path).isExecutable())
        return "error";
    return absent ? "installed" : "updated";
}

QString EpubSetup::status() const
{
    Setup setup(m_root);
    if (m_root.isEmpty() || !safeDirectory(setup.config) || !matches(setup.lock, nullptr))
        return "conflict";
    const auto status = inspect(setup);
    if (status != "off" && status != "on")
        return status;
    const auto issue = prerequisites(m_root);
    // Keep restore available if a previous installation lost its handler.
    if (status == "on" && (issue == "missing" || issue == "handler-conflict"))
        return "on-" + issue;
    return issue.isEmpty() ? status : issue;
}

QString EpubSetup::setEnabled(bool enable)
{
    Setup setup(m_root);
    if (m_root.isEmpty() || !safeDirectory(setup.config) || !matches(setup.lock, nullptr))
        return "conflict";
    if (!QDir().mkdir(setup.lock))
        return "error";
    const Lock lock{setup.lock};
    const auto current = inspect(setup);
    if (current != "off" && current != "on")
        return current;
    if (!enable)
        return current == "off" ? current : restore(setup);

    const auto issue = prerequisites(m_root);
    if (!issue.isEmpty())
        return issue;
    return current == "on" ? current : install(setup);
}
