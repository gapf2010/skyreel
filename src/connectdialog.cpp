#include "connectdialog.h"
#include "graphsource.h"
#include "rclonesource.h"
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSettings>
#include <QVBoxLayout>

ConnectDialog::ConnectDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Connect to OneDrive"));
    setMinimumWidth(520);
    auto label = [](const QString &t) { auto *l = new QLabel(t); l->setWordWrap(true); l->setOpenExternalLinks(true); return l; };

    m_useRclone = new QRadioButton(tr("Use my rclone login"));
    m_remotes = new QListWidget;
    m_remotes->setMaximumHeight(110);
    m_remotes->setAccessibleName(tr("rclone remotes"));
    m_rcloneHint = label({});
    m_refresh = new QPushButton(tr("Check again"));
    m_refresh->setAutoDefault(false);

    m_useDirect = new QRadioButton(tr("Sign in to Microsoft directly"));
    m_clientId = new QLineEdit(QSettings().value("clientId").toString());
    m_clientId->setPlaceholderText("00000000-0000-0000-0000-000000000000");
    m_clientId->setAccessibleName(tr("Application (client) ID"));

    auto indent = [](std::initializer_list<QWidget *> ws) {
        auto *v = new QVBoxLayout;
        v->setContentsMargins(24, 0, 0, 12);
        for (QWidget *w : ws) v->addWidget(w);
        return v;
    };
    m_status = label({});
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    m_go = buttons->addButton(tr("Connect"), QDialogButtonBox::ActionRole);
    buttons->button(QDialogButtonBox::Cancel)->setAutoDefault(false);

    auto *box = new QVBoxLayout(this);
    box->addWidget(m_useRclone);
    box->addLayout(indent({m_remotes, m_rcloneHint, m_refresh}));
    box->addWidget(m_useDirect);
    box->addLayout(indent({label(tr("Needs an application (client) ID from Microsoft. The README explains how to get one.")), m_clientId}));
    box->addWidget(m_status);
    box->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_go, &QPushButton::clicked, this, &ConnectDialog::connectNow);
    connect(m_refresh, &QPushButton::clicked, this, &ConnectDialog::refreshRemotes);
    connect(m_useRclone, &QRadioButton::toggled, this, &ConnectDialog::updateState);
    connect(m_clientId, &QLineEdit::textChanged, this, &ConnectDialog::updateState);
    connect(m_remotes, &QListWidget::currentRowChanged, this, &ConnectDialog::updateState);
    connect(m_remotes, &QListWidget::itemDoubleClicked, this, &ConnectDialog::connectNow);
    (QSettings().value("source").toString() == "graph" ? m_useDirect : m_useRclone)->setChecked(true);
    refreshRemotes();
    m_go->setDefault(true);
    if (m_go->isEnabled()) m_go->setFocus();
}

void ConnectDialog::refreshRemotes()
{
    m_remotes->clear();
    QString hint;
    if (RcloneSource::program().isEmpty()) {
        hint = tr("rclone is not installed. Get it from your distribution, or from "
                  "<a href=\"https://rclone.org/downloads/\">rclone.org</a>, then press Check again.");
    } else {
        QString error;
        const auto remotes = RcloneSource::remotes(&error);
        for (const auto &r : remotes) {
            auto *it = new QListWidgetItem(QString("%1  (%2)").arg(r.first, r.second), m_remotes);
            it->setData(Qt::UserRole, r.first);
            if (r.second == "onedrive" && m_remotes->currentRow() < 0) m_remotes->setCurrentItem(it);
        }
        if (m_remotes->currentRow() < 0) m_remotes->setCurrentRow(0);
        if (!error.isEmpty()) hint = error.toHtmlEscaped();
        else if (remotes.isEmpty())
            hint = tr("rclone has no OneDrive login yet. Run <b>rclone config</b> in a terminal, add a remote of "
                      "type <b>onedrive</b>, then press Check again.");
    }
    m_rcloneHint->setText(hint);
    m_rcloneHint->setVisible(!hint.isEmpty());
    m_remotes->setVisible(m_remotes->count() > 0);
    updateState();
}

void ConnectDialog::updateState()
{
    static const QRegularExpression guid("^[0-9a-fA-F]{8}(-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}$");
    const bool rclone = m_useRclone->isChecked();
    m_remotes->setEnabled(rclone);
    m_clientId->setEnabled(!rclone);
    m_go->setEnabled(rclone ? m_remotes->currentItem() != nullptr : guid.match(m_clientId->text().trimmed()).hasMatch());
}

void ConnectDialog::connectNow()
{
    if (!m_go->isEnabled()) return;
    QSettings settings;
    if (m_useRclone->isChecked()) {
        const QString remote = m_remotes->currentItem()->data(Qt::UserRole).toString();
        settings.setValue("source", "rclone");
        settings.setValue("remote", remote);
        m_result = new RcloneSource(remote);
        return accept();
    }
    const QString id = m_clientId->text().trimmed();
    settings.setValue("clientId", id);
    if (m_graph) m_graph->deleteLater();
    m_graph = new GraphSource(id, this);
    m_status->setText(tr("Finish signing in in your web browser…"));
    connect(m_graph, &GraphSource::signedIn, this, [this] {
        QSettings().setValue("source", "graph");
        m_graph->setParent(nullptr);
        m_result = std::exchange(m_graph, nullptr);
        accept();
    });
    connect(m_graph, &GraphSource::signInFailed, this, [this](const QString &why) {
        m_status->setText(tr("Sign-in failed: %1").arg(why.toHtmlEscaped()));
    });
    m_graph->signIn();
}

Source *ConnectDialog::takeSource() { return std::exchange(m_result, nullptr); }
