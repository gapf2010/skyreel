#include "platform.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dpapi.h>
#else
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QCoreApplication>
#ifdef Q_OS_LINUX
#include <signal.h>
#include <sys/prctl.h>
#endif
#endif

namespace platform {

static QString secretPath(const QString &name)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return dir + '/' + name + ".secret";
}

#ifdef Q_OS_WIN
static QByteArray dpapi(const QByteArray &in, bool encrypt)
{
    DATA_BLOB src{DWORD(in.size()), reinterpret_cast<BYTE *>(const_cast<char *>(in.constData()))};
    DATA_BLOB dst{0, nullptr};
    const BOOL ok = encrypt
        ? CryptProtectData(&src, L"Skyreel", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst)
        : CryptUnprotectData(&src, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst);
    if (!ok)
        return {};
    const QByteArray out(reinterpret_cast<char *>(dst.pbData), int(dst.cbData));
    LocalFree(dst.pbData);
    return out;
}
#endif

bool saveSecret(const QString &name, const QByteArray &data)
{
    QByteArray out = data;
#ifdef Q_OS_WIN
    out = dpapi(data, true);
    if (out.isEmpty())
        return false;
#endif
    QSaveFile f(secretPath(name));
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    return f.write(out) == out.size() && f.commit();
}

QByteArray loadSecret(const QString &name)
{
    QFile f(secretPath(name));
    if (!f.open(QIODevice::ReadOnly))
        return {};
#ifdef Q_OS_WIN
    return dpapi(f.readAll(), false);
#else
    return f.readAll();
#endif
}

void deleteSecret(const QString &name) { QFile::remove(secretPath(name)); }

void tieToParent(QProcess *p)
{
#if defined(Q_OS_LINUX)
    p->setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); });
#elif defined(Q_OS_WIN)
    p->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *a) {
        a->flags |= CREATE_NO_WINDOW;
    });
#else
    Q_UNUSED(p);
#endif
}

void adoptChild(QProcess *p)
{
#ifdef Q_OS_WIN
    static HANDLE job = [] {
        HANDLE j = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(j, JobObjectExtendedLimitInformation, &info, sizeof info);
        return j;
    }();
    if (HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(p->processId()))) {
        AssignProcessToJobObject(job, h);
        CloseHandle(h);
    }
#else
    Q_UNUSED(p);
#endif
}

void keepScreenAwake(bool on)
{
    static bool current = false;
    if (on == current)
        return;
    current = on;
#ifdef Q_OS_WIN
    SetThreadExecutionState(on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : ES_CONTINUOUS);
#else
    static uint cookie = 0;
    auto call = [](const char *method) {
        return QDBusMessage::createMethodCall("org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
                                              "org.freedesktop.ScreenSaver", method);
    };
    auto release = [call] {
        if (!cookie)
            return;
        auto m = call("UnInhibit");
        m << cookie;
        QDBusConnection::sessionBus().asyncCall(m);
        cookie = 0;
    };
    if (!on)
        return release();
    auto m = call("Inhibit");
    m << QString("Skyreel") << QString("Playing video");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), qApp);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, qApp, [w, release] {
        QDBusPendingReply<uint> r = *w;
        w->deleteLater();
        if (r.isError())
            return;
        release();
        cookie = r.value();
        if (!current)      // playback stopped before the answer came
            release();
    });
#endif
}

QString caBundle()
{
#ifndef Q_OS_WIN
    for (const char *p : {"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt",
                          "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", "/etc/ssl/cert.pem"})
        if (QFile::exists(p))
            return p;
#endif
    return {};
}
}
