#pragma once
#include <QDialog>
class GraphSource;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;
class Source;

// Choose how to reach OneDrive. After accept(), takeSource() returns the working source.
class ConnectDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ConnectDialog(QWidget *parent = nullptr);
    Source *takeSource();

private:
    void refreshRemotes();
    void updateState();
    void connectNow();

    QRadioButton *m_useRclone, *m_useDirect;
    QListWidget *m_remotes;
    QLabel *m_rcloneHint, *m_status;
    QLineEdit *m_clientId;
    QPushButton *m_go, *m_refresh;
    GraphSource *m_graph = nullptr;
    Source *m_result = nullptr;
};
