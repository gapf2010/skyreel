#pragma once
#include "history.h"
#include <QMainWindow>

class PlayerPage;
class QAction;
class QLabel;
class QLineEdit;
class QStackedWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;
    void start();       // reconnect to the last account, or ask

protected:
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    enum class View { Folder, Search, Continue };
    struct Crumb { QString id, name; };

    void chooseAccount();
    void signOut();
    void useSource(Source *s);
    void reload();
    void goUp();
    void openFolder(const Item &i);
    void show(const QVector<Item> &items, const QString &error, const QString &emptyText);
    void showStatus(const QString &text);
    void activate(QTreeWidgetItem *row);
    void updateCrumbs();
    void leavePlayer();
    void toggleFullscreen();

    Source *m_source = nullptr;
    History m_history;
    View m_view = View::Folder;
    QVector<Crumb> m_path;
    int m_request = 0;
    bool m_wasMaximized = false;

    QStackedWidget *m_stack;
    QWidget *m_library;
    QTreeWidget *m_list;
    QLabel *m_crumbs, *m_status;
    QLineEdit *m_search;
    QToolButton *m_up, *m_continue;
    PlayerPage *m_player;
};
