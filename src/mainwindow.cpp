#include "mainwindow.h"
#include "connectdialog.h"
#include "graphsource.h"
#include "icons.h"
#include "playerpage.h"
#include "rclonesource.h"
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
enum Column { Name, Watched, Size, Modified };

class Row : public QTreeWidgetItem
{
public:
    explicit Row(const Item &i) : item(i) {}
    Item item;
    double watched = -1;
    bool operator<(const QTreeWidgetItem &o) const override
    {
        const Row &r = static_cast<const Row &>(o);
        const int column = treeWidget()->sortColumn();
        if (item.folder != r.item.folder)       // folders stay on top in both directions
            return item.folder == (treeWidget()->header()->sortIndicatorOrder() == Qt::AscendingOrder);
        if (column == Size && item.size != r.item.size) return item.size < r.item.size;
        if (column == Modified && item.modified != r.item.modified) return item.modified < r.item.modified;
        if (column == Watched && watched != r.watched) return watched < r.watched;
        return naturalCompare(item.name, r.item.name) < 0;
    }
};
}

MainWindow::MainWindow()
{
    setWindowTitle("Skyreel");
    resize(980, 640);

    auto tool = [this](Glyph g, const QString &tip) {
        auto *b = new QToolButton;
        b->setIcon(glyph(g, palette().color(QPalette::ButtonText)));
        b->setIconSize({20, 20});
        b->setAutoRaise(true);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        return b;
    };
    m_up = tool(Glyph::Up, tr("Up one folder (Backspace)"));
    m_crumbs = new QLabel;
    m_crumbs->setTextFormat(Qt::RichText);
    m_crumbs->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_continue = new QToolButton;
    m_continue->setText(tr("Continue watching"));
    m_continue->setCheckable(true);
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search videos (Ctrl+F)"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedWidth(240);
    auto *more = new QToolButton;
    more->setText(tr("Account"));
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    more->setMenu(menu);

    auto *bar = new QHBoxLayout;
    bar->addWidget(m_up);
    bar->addWidget(m_crumbs, 1);
    bar->addWidget(m_continue);
    bar->addWidget(m_search);
    bar->addWidget(more);

    m_list = new QTreeWidget;
    m_list->setHeaderLabels({tr("Name"), tr("Watched"), tr("Size"), tr("Modified")});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setIconSize({20, 20});
    m_list->setSortingEnabled(true);
    m_list->sortByColumn(Name, Qt::AscendingOrder);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(Name, QHeaderView::Stretch);
    m_status = new QLabel(m_list);
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);
    auto *over = new QVBoxLayout(m_list->viewport());
    over->addWidget(m_status);
    m_status->setAttribute(Qt::WA_TransparentForMouseEvents);

    m_library = new QWidget;
    auto *box = new QVBoxLayout(m_library);
    box->addLayout(bar);
    box->addWidget(m_list, 1);

    m_player = new PlayerPage(&m_history);
    m_player->autoNext = QSettings().value("autoNext", true).toBool();
    m_stack = new QStackedWidget;
    m_stack->addWidget(m_library);
    m_stack->addWidget(m_player);
    setCentralWidget(m_stack);

    menu->addAction(tr("Refresh"), QKeySequence("F5"), this, [this] { reload(); });
    QAction *autoNext = menu->addAction(tr("Play the next video automatically"));
    autoNext->setCheckable(true);
    autoNext->setChecked(m_player->autoNext);
    connect(autoNext, &QAction::toggled, this, [this](bool on) { m_player->autoNext = on; QSettings().setValue("autoNext", on); });
    QAction *hardware = menu->addAction(tr("Hardware decoding (turn off if videos look wrong)"));
    hardware->setCheckable(true);
    hardware->setChecked(QSettings().value("hardwareDecoding", true).toBool());
    if (!hardware->isChecked()) m_player->setHardwareDecoding(false);
    connect(hardware, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("hardwareDecoding", on);
        m_player->setHardwareDecoding(on);
    });
    connect(m_player, &PlayerPage::hardwareDecodingToggleRequested, hardware, &QAction::toggle);
    menu->addSeparator();
    menu->addAction(tr("Connect…"), this, &MainWindow::chooseAccount);
    menu->addAction(tr("Sign out"), this, &MainWindow::signOut);

    auto *find = new QAction(this);
    find->setShortcut(QKeySequence::Find);
    m_library->addAction(find);
    find->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(find, &QAction::triggered, m_search, [this] { m_search->setFocus(); m_search->selectAll(); });

    connect(m_up, &QToolButton::clicked, this, &MainWindow::goUp);
    connect(m_crumbs, &QLabel::linkActivated, this, [this](const QString &n) {
        m_path.resize(n.toInt());
        m_view = View::Folder;
        m_search->clear();
        reload();
    });
    connect(m_continue, &QToolButton::clicked, this, [this](bool on) {
        m_view = on ? View::Continue : View::Folder;
        reload();
    });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        m_view = m_search->text().trimmed().isEmpty() ? View::Folder : View::Search;
        reload();
    });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &t) {
        if (t.isEmpty() && m_view == View::Search) { m_view = View::Folder; reload(); }
    });
    connect(m_list, &QTreeWidget::itemActivated, this, &MainWindow::activate);
    connect(m_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
        auto *row = static_cast<Row *>(m_list->itemAt(at));
        if (!row || row->item.folder) return;
        const Item item = row->item;
        QMenu m;
        m.addAction(tr("Play"), this, [this, row] { activate(row); });
        QAction *forget = m.addAction(tr("Forget watch progress"), this, [this, item] { m_history.remove(item.id); reload(); });
        forget->setEnabled(m_history.find(item.id));
        m.exec(m_list->viewport()->mapToGlobal(at));
    });
    connect(m_player, &PlayerPage::backRequested, this, &MainWindow::leavePlayer);
    connect(m_player, &PlayerPage::fullscreenRequested, this, &MainWindow::toggleFullscreen);
    connect(m_player, &PlayerPage::titleChanged, this, [this](const QString &t) { setWindowTitle(t + " – Skyreel"); });

    restoreGeometry(QSettings().value("geometry").toByteArray());
    m_list->header()->resizeSection(Watched, 110);
    m_list->header()->resizeSection(Size, 100);
    m_list->header()->resizeSection(Modified, 150);
    updateCrumbs();
}

MainWindow::~MainWindow()
{
    delete m_player;        // uses m_history and m_source
    delete m_source;
}

void MainWindow::start()
{
    QSettings s;
    const QString kind = s.value("source").toString();
    if (kind == "rclone" && !s.value("remote").toString().isEmpty())
        return useSource(new RcloneSource(s.value("remote").toString()));
    if (kind == "graph") {
        auto *g = new GraphSource(s.value("clientId").toString());
        if (g->hasSavedLogin()) return useSource(g);
        delete g;
    }
    showStatus(tr("Not connected. Open the Account menu and choose Connect."));
    chooseAccount();
}

void MainWindow::chooseAccount()
{
    ConnectDialog d(this);
    if (d.exec() == QDialog::Accepted) useSource(d.takeSource());
}

void MainWindow::signOut()
{
    ++m_request;
    GraphSource::forgetLogin();
    QSettings().remove("source");
    m_player->setSource(nullptr);
    delete std::exchange(m_source, nullptr);
    m_path.clear();
    m_view = View::Folder;
    m_list->clear();
    updateCrumbs();
    showStatus(tr("Signed out. Open the Account menu to connect again."));
}

void MainWindow::useSource(Source *s)
{
    ++m_request;
    m_player->setSource(s);
    delete m_source;
    m_source = s;
    m_history.open(s->key());
    m_path.clear();
    m_view = View::Folder;
    m_search->clear();
    reload();
}

void MainWindow::updateCrumbs()
{
    QString html;
    if (m_view == View::Search) html = tr("Results for “%1”").arg(m_search->text().trimmed().toHtmlEscaped());
    else if (m_view == View::Continue) html = tr("Continue watching");
    else if (m_source) {
        QStringList parts{m_source->title()};
        for (const Crumb &c : m_path) parts << c.name;
        for (int i = 0; i < parts.size(); ++i)
            parts[i] = i + 1 == parts.size() ? "<b>" + parts[i].toHtmlEscaped() + "</b>"
                                             : QString("<a href=\"%1\">%2</a>").arg(i).arg(parts[i].toHtmlEscaped());
        html = parts.join(" / ");
    }
    m_crumbs->setText(html);
    m_up->setEnabled(m_view != View::Folder || !m_path.isEmpty());
    m_continue->setChecked(m_view == View::Continue);
}

void MainWindow::showStatus(const QString &text)
{
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty());
}

void MainWindow::reload()
{
    if (!m_source) return;
    const int request = ++m_request;
    updateCrumbs();
    m_list->clear();
    if (m_view == View::Continue) {
        QVector<Item> items;
        for (const auto &e : m_history.unfinished()) items << e.item;
        return show(items, {}, tr("Nothing in progress. Videos you stop partway through appear here."));
    }
    showStatus(m_view == View::Search ? tr("Searching…") : tr("Loading…"));
    const QString empty = m_view == View::Search ? tr("No videos match.") : tr("No videos or folders here.");
    auto done = [this, request, empty](const QVector<Item> &items, const QString &error) {
        if (request == m_request) show(items, error, empty);
    };
    if (m_view == View::Search) m_source->search(m_search->text().trimmed(), done);
    else m_source->list(m_path.isEmpty() ? QString() : m_path.last().id, done);
}

void MainWindow::show(const QVector<Item> &items, const QString &error, const QString &emptyText)
{
    m_list->clear();
    if (!error.isEmpty()) return showStatus(error);
    const QColor text = palette().color(QPalette::Text);
    QIcon folder = glyph(Glyph::Folder, QColor(0x4a, 0x8f, 0xd6)), film = glyph(Glyph::Film, text);
    const QColor onSelection = palette().color(QPalette::HighlightedText);
    folder.addPixmap(glyph(Glyph::Folder, onSelection).pixmap(96), QIcon::Selected);
    film.addPixmap(glyph(Glyph::Film, onSelection).pixmap(96), QIcon::Selected);
    const QLocale loc;
    QList<QTreeWidgetItem *> rows;
    for (const Item &i : items) {
        if (!i.folder && !i.isVideo()) continue;
        if (i.folder && m_view != View::Folder) continue;       // search and history list videos only
        auto *r = new Row(i);
        r->setText(Name, i.name);
        r->setToolTip(Name, i.name);
        r->setIcon(Name, i.folder ? folder : film);
        if (!i.folder) {
            r->setText(Size, loc.formattedDataSize(i.size, 1, QLocale::DataSizeTraditionalFormat));
            r->setTextAlignment(Size, Qt::AlignRight | Qt::AlignVCenter);
            if (const auto *h = m_history.find(i.id)) {
                r->watched = h->finished ? 1 : h->position / qMax(1.0, h->duration);
                r->setText(Watched, h->finished ? tr("Watched") : QString("%1%").arg(int(r->watched * 100)));
            }
        }
        if (i.modified.isValid()) r->setText(Modified, loc.toString(i.modified.toLocalTime(), QLocale::ShortFormat));
        rows << r;
    }
    m_list->setSortingEnabled(m_view != View::Continue);        // history stays newest first
    m_list->addTopLevelItems(rows);
    showStatus(rows.isEmpty() ? emptyText : QString());
    if (!rows.isEmpty()) {
        m_list->setCurrentItem(m_list->topLevelItem(0));
        if (!m_search->hasFocus() || m_view == View::Search) m_list->setFocus();
    }
}

void MainWindow::activate(QTreeWidgetItem *row)
{
    if (!row || !m_source) return;
    const Item i = static_cast<Row *>(row)->item;
    if (i.folder) return openFolder(i);
    m_stack->setCurrentWidget(m_player);
    m_player->play(i);
}

void MainWindow::openFolder(const Item &i)
{
    m_path << Crumb{i.id, i.name};
    reload();
}

void MainWindow::goUp()
{
    if (m_view != View::Folder) {
        m_view = View::Folder;
        m_search->clear();
    } else if (!m_path.isEmpty()) {
        m_path.removeLast();
    } else {
        return;
    }
    reload();
}

void MainWindow::leavePlayer()
{
    m_player->leave();
    if (isFullScreen()) toggleFullscreen();
    m_stack->setCurrentWidget(m_library);
    setWindowTitle("Skyreel");
    reload();       // refresh the watched column
}

void MainWindow::toggleFullscreen()
{
    if (isFullScreen()) {
        m_wasMaximized ? showMaximized() : showNormal();
    } else {
        m_wasMaximized = isMaximized();
        showFullScreen();
    }
}

void MainWindow::changeEvent(QEvent *e)
{
    // Follow the real state, so the desktop's own fullscreen shortcut works too.
    if (e->type() == QEvent::WindowStateChange) m_player->setFullscreen(isFullScreen());
    QMainWindow::changeEvent(e);
}

void MainWindow::keyPressEvent(QKeyEvent *e)
{
    if (m_stack->currentWidget() == m_library && e->key() == Qt::Key_Backspace) return goUp();
    QMainWindow::keyPressEvent(e);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    m_player->leave();
    if (!isFullScreen()) QSettings().setValue("geometry", saveGeometry());
    e->accept();
}
