#pragma once
#include <QByteArray>
#include <QString>
class QProcess;

// The few things that differ between Linux and Windows.
namespace platform {
// Secrets: DPAPI-encrypted on Windows, an owner-only (0600) file elsewhere.
bool saveSecret(const QString &name, const QByteArray &data);
QByteArray loadSecret(const QString &name);
void deleteSecret(const QString &name);

// Make sure a helper process can't outlive us, even if we crash.
void tieToParent(QProcess *p);     // call before start()
void adoptChild(QProcess *p);      // call after started

void keepScreenAwake(bool on);
QString caBundle();                // empty = let the TLS library decide
}
