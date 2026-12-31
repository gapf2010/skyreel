#include "playerpage.h"
#include "icons.h"
#include "platform.h"
#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QSettings>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QToolButton>
#include <algorithm>
#include <cmath>

static QString clock(double s)
{
    const int t = int(std::max(0.0, s));
    const QString mmss = QString("%1:%2").arg(t / 60 % 60, t >= 3600 ? 2 : 1, 10, QChar('0')).arg(t % 60, 2, 10, QChar('0'));
    return t >= 3600 ? QString("%1:%2").arg(t / 3600).arg(mmss) : mmss;
}

// Clicking the bar jumps there instead of moving one page.
class SeekSlider : public QSlider
{
public:
    SeekSlider() : QSlider(Qt::Horizontal) { setMouseTracking(true); }
    int valueAt(int x) const { return QStyle::sliderValueFromPosition(minimum(), maximum(), x - 7, std::max(1, width() - 14)); }
protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        setSliderDown(true);
        setSliderPosition(valueAt(int(e->position().x())));
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const int v = valueAt(int(e->position().x()));
        if (isSliderDown()) setSliderPosition(v);
        setToolTip(maximum() > 0 ? clock(v / 10.0) : QString());
    }
    void mouseReleaseEvent(QMouseEvent *) override { setSliderDown(false); }
};

PlayerPage::PlayerPage(History *history, QWidget *parent) : QWidget(parent), m_history(history)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_StyledBackground);
    setObjectName("player");
    setStyleSheet(
        "#player{background:black} #top,#bar{background:#16181c} QLabel{color:#e9ebee}"
        "#message{background:rgba(22,24,28,220);border-radius:8px;padding:10px 16px}"
        "QToolButton{color:#e9ebee;border:none;border-radius:6px;padding:6px}"
        "QToolButton:hover{background:#2c3038} QToolButton:focus{background:#2c3038}"
        "QToolButton::menu-indicator{image:none}"
        "QSlider::groove:horizontal{height:4px;background:#454a54;border-radius:2px}"
        "QSlider::sub-page:horizontal{background:#e8743b;border-radius:2px}"
        "QSlider::handle:horizontal{width:14px;height:14px;margin:-5px 0;border-radius:7px;background:#f4f5f7}");

    const QColor white(0xe9, 0xeb, 0xee);
    auto button = [&](const QIcon &icon, const QString &text, const QString &tip) {
        auto *b = new QToolButton;
        if (icon.isNull()) b->setText(text); else b->setIcon(icon);
        b->setIconSize({22, 22});
        b->setToolTip(tip);
        b->setAccessibleName(text);
        b->setFocusPolicy(Qt::TabFocus);
        return b;
    };

    m_video = new MpvWidget;
    m_top = new QWidget; m_top->setObjectName("top");
    m_bar = new QWidget; m_bar->setObjectName("bar");

    auto *back = button(glyph(Glyph::Back, white), tr("Back"), tr("Back to the library (Esc)"));
    m_title = new QLabel;
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *topRow = new QHBoxLayout(m_top);
    topRow->setContentsMargins(8, 4, 12, 4);
    topRow->addWidget(back);
    topRow->addWidget(m_title, 1);

    m_seek = new SeekSlider;
    m_time = new QLabel("0:00 / 0:00");
    m_prev = button(glyph(Glyph::Previous, white), tr("Previous"), tr("Previous video in this folder (P)"));
    m_play = button(glyph(Glyph::Pause, white), tr("Play or pause"), tr("Play or pause (Space)"));
    m_next = button(glyph(Glyph::Next, white), tr("Next"), tr("Next video in this folder (N)"));
    m_audio = button({}, tr("Audio"), tr("Audio track (A)"));
    m_subs = button({}, tr("Subtitles"), tr("Subtitles (S)"));
    m_mute = button(glyph(Glyph::Volume, white), tr("Mute"), tr("Mute (M)"));
    m_volume = new QSlider(Qt::Horizontal);
    m_volume->setRange(0, 100);
    m_volume->setFixedWidth(100);
    m_volume->setAccessibleName(tr("Volume"));
    m_volume->setFocusPolicy(Qt::TabFocus);
    m_seek->setFocusPolicy(Qt::NoFocus);
    m_full = button(glyph(Glyph::Fullscreen, white), tr("Fullscreen"), tr("Fullscreen (F)"));

    auto *row = new QHBoxLayout;
    for (QWidget *w : std::initializer_list<QWidget *>{m_prev, m_play, m_next, m_time}) row->addWidget(w);
    row->addStretch();
    for (QWidget *w : std::initializer_list<QWidget *>{m_audio, m_subs, m_mute, m_volume, m_full}) row->addWidget(w);
    auto *barBox = new QVBoxLayout(m_bar);
    barBox->setContentsMargins(12, 8, 12, 6);
    barBox->setSpacing(2);
    barBox->addWidget(m_seek);
    barBox->addLayout(row);

    m_box = new QVBoxLayout(this);
    m_box->setContentsMargins(0, 0, 0, 0);
    m_box->setSpacing(0);
    m_box->addWidget(m_top);
    m_box->addWidget(m_video, 1);
    m_box->addWidget(m_bar);

    m_message = new QLabel(m_video);
    m_message->setObjectName("message");
    m_message->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_message->setWordWrap(true);
    m_message->hide();

    m_video->installEventFilter(this);
    m_hide.setSingleShot(true);
    m_hide.setInterval(2500);
    connect(&m_hide, &QTimer::timeout, this, &PlayerPage::hideControls);
    m_clearMessage.setSingleShot(true);
    connect(&m_clearMessage, &QTimer::timeout, m_message, &QWidget::hide);
    m_save.setInterval(10000);
    connect(&m_save, &QTimer::timeout, this, [this] { if (!m_paused) remember(); });

    connect(back, &QToolButton::clicked, this, &PlayerPage::backRequested);
    connect(m_play, &QToolButton::clicked, this, [this] { m_video->setPaused(!m_paused); });
    connect(m_prev, &QToolButton::clicked, this, [this] { step(-1); });
    connect(m_next, &QToolButton::clicked, this, [this] { step(1); });
    connect(m_full, &QToolButton::clicked, this, &PlayerPage::fullscreenRequested);
    connect(m_audio, &QToolButton::clicked, this, [this] { trackMenu("audio", m_audio); });
    connect(m_subs, &QToolButton::clicked, this, [this] { trackMenu("sub", m_subs); });
    connect(m_mute, &QToolButton::clicked, this, [this, white] {
        m_muted = !m_muted;
        m_video->setMuted(m_muted);
        m_mute->setIcon(glyph(m_muted ? Glyph::Muted : Glyph::Volume, white));
    });
    connect(m_volume, &QSlider::valueChanged, this, [this](int v) {
        m_video->setVolume(v);
        QSettings().setValue("volume", v);
    });
    m_volume->setValue(QSettings().value("volume", 100).toInt());
    m_video->setVolume(m_volume->value());

    connect(m_seek, &QSlider::sliderReleased, this, [this] { seek(m_seek->value() / 10.0); });
    connect(m_seek, &QSlider::sliderMoved, this, [this](int v) { m_time->setText(clock(v / 10.0) + " / " + clock(m_dur)); });

    connect(m_video, &MpvWidget::loaded, this, &PlayerPage::onLoaded);
    connect(m_video, &MpvWidget::ended, this, &PlayerPage::onEnded);
    connect(m_video, &MpvWidget::doubleClicked, this, &PlayerPage::fullscreenRequested);
    connect(m_video, &MpvWidget::durationChanged, this, [this](double d) {
        if (!m_active) return;
        m_dur = d;
        m_seek->setRange(0, int(d * 10));
    });
    connect(m_video, &MpvWidget::positionChanged, this, [this](double p) {
        if (!m_active || !m_loaded) return;
        m_pos = p;
        m_target = -1;
        if (m_recoveries && std::abs(p - m_recoveredAt) > 30) m_recoveries = 0;
        if (m_seek->isSliderDown()) return;
        m_seek->setValue(int(p * 10));
        m_time->setText(clock(p) + " / " + clock(m_dur));
    });
    connect(m_video, &MpvWidget::pausedChanged, this, [this, white](bool p) {
        m_paused = p;
        m_play->setIcon(glyph(p ? Glyph::Play : Glyph::Pause, white));
        updateScreenAwake();
        if (p && m_active) remember();
        showControls();
    });
    connect(m_video, &MpvWidget::bufferingChanged, this, [this](bool b) {
        if (!m_active || !m_loaded) return;
        b ? showMessage(tr("Buffering…")) : m_message->hide();
    });
}

void PlayerPage::play(const Item &item)
{
    leave();
    ++m_session;
    m_item = item;
    m_active = true;
    m_loaded = m_failed = false;
    m_pos = m_dur = 0;
    m_recoveries = 0;
    m_recoveredAt = -1000;
    m_seek->setRange(0, 0);
    m_time->setText("0:00 / 0:00");
    m_title->setText(item.name);
    m_title->setToolTip(item.name);
    emit titleChanged(item.name);
    m_pickedSub.reset();
    m_video->selectTrack("audio", -1);      // a track number from the last video may not exist here
    m_video->selectTrack("sub", -1);
    m_video->setPaused(false);
    updateScreenAwake();
    showControls();
    setFocus();

    double at = 0;
    if (const auto *e = m_history->find(item.id); e && !e->finished && e->position > 30)
        at = e->position - 3;
    loadSiblings();
    open(at);
}

void PlayerPage::loadSiblings()
{
    m_videos.clear();
    m_subtitles.clear();
    m_prev->setEnabled(false);
    m_next->setEnabled(false);
    m_source->list(m_item.parentId, [this, session = m_session](const QVector<Item> &items, const QString &) {
        if (session != m_session) return;       // no neighbours is not worth an error
        const QString stem = m_item.name.section('.', 0, -2);
        for (const Item &i : items) {
            if (i.isVideo()) m_videos << i;
            else if (i.isSubtitle() && i.name.startsWith(stem, Qt::CaseInsensitive)) m_subtitles << i;
        }
        std::sort(m_videos.begin(), m_videos.end(), [](const Item &a, const Item &b) { return naturalCompare(a.name, b.name) < 0; });
        const auto me = std::find_if(m_videos.begin(), m_videos.end(), [this](const Item &i) { return i.id == m_item.id; });
        m_prev->setEnabled(me != m_videos.end() && me != m_videos.begin());
        m_next->setEnabled(me != m_videos.end() && me + 1 != m_videos.end());
        if (m_loaded) onLoaded();
    });
}

void PlayerPage::open(double at)
{
    m_loaded = false;
    m_target = at;
    showMessage(tr("Opening…"));
    m_source->resolve(m_item, [this, at, session = m_session](const Stream &s, const QString &err) {
        if (session != m_session || !m_active) return;
        if (!err.isEmpty()) return showMessage(err);
        m_expires = s.expires;
        m_linkAge.start();
        m_video->load(s, at);
    });
}

void PlayerPage::onLoaded()
{
    if (!m_active) return;
    if (!m_loaded) {
        m_loaded = true;
        m_message->hide();
        m_save.start();
        if (m_target > 0 && m_recoveries == 0) showMessage(tr("Resumed at %1").arg(clock(m_target)), 2500);
    }
    if (m_subtitles.isEmpty()) return;
    // mpv drops external subtitles on every load, so this runs again after a recovery.
    for (const Item &sub : std::as_const(m_subtitles)) {
        const bool select = m_pickedSub ? m_pickedSub->startsWith(sub.name) : sub.id == m_subtitles.first().id;
        m_source->resolve(sub, [this, sub, select, session = m_session](const Stream &s, const QString &err) {
            if (session == m_session && m_active && err.isEmpty()) m_video->addSubtitle(s.url, sub.name, select);
        });
    }
}

void PlayerPage::seek(double to)
{
    if (!m_active) return;
    to = std::clamp(to, 0.0, std::max(0.0, m_dur - 1));
    // OneDrive links die after about an hour. Get a fresh one before a jump would need it.
    if (m_expires && m_linkAge.elapsed() > 45 * 60 * 1000) return open(to);
    if (!m_loaded) return;
    m_target = to;
    m_video->seekTo(to);
}

void PlayerPage::onEnded(MpvWidget::End how, const QString &error)
{
    if (!m_active) return;
    const double at = m_target >= 0 ? m_target : m_pos;
    // An expired link or a dropped connection looks like an error or an early end.
    const bool cutShort = how == MpvWidget::End::Failed || (m_dur > 0 && m_dur - at > 15 && at / m_dur < 0.97);
    if (cutShort && m_recoveries < 3) {
        const int wait = m_recoveries * 2000;
        ++m_recoveries;
        m_recoveredAt = at;
        m_loaded = false;
        m_target = at;
        showMessage(tr("Reconnecting…"));
        QTimer::singleShot(wait, this, [this, at, session = m_session] {
            if (session == m_session && m_active) open(at);
        });
        return;
    }
    m_loaded = false;
    m_save.stop();
    if (how == MpvWidget::End::Failed) {
        m_failed = true;
        platform::keepScreenAwake(false);
        return showMessage(tr("This video could not be played: %1").arg(error));
    }
    remember(true);
    if (autoNext && m_next->isEnabled()) return step(1);
    m_active = false;
    platform::keepScreenAwake(false);
    emit backRequested();
}

void PlayerPage::setHardwareDecoding(bool on)
{
    m_video->setHardwareDecoding(on);
    if (!m_active) return;
    if (m_failed) return play(Item(m_item));        // it may work now
    showMessage(on ? tr("Hardware decoding on") : tr("Hardware decoding off"), 2500);
}

void PlayerPage::step(int by)
{
    for (int i = 0; i < m_videos.size(); ++i)
        if (m_videos[i].id == m_item.id && i + by >= 0 && i + by < m_videos.size()) {
            const Item next = m_videos[i + by];     // copy: play() clears the list
            return play(next);
        }
}

void PlayerPage::remember(bool finished)
{
    if (m_dur <= 0) return;
    if (!finished && m_pos < 5) return;
    m_history->update(m_item, m_pos, m_dur, finished || m_pos / m_dur > 0.95);
}

void PlayerPage::leave()
{
    if (!m_active) return;
    if (m_loaded) remember();
    m_active = false;
    m_loaded = false;
    ++m_session;
    m_save.stop();
    m_message->hide();
    m_video->stop();
    platform::keepScreenAwake(false);
}

void PlayerPage::updateScreenAwake() { platform::keepScreenAwake(m_active && !m_paused); }

void PlayerPage::showMessage(const QString &text, int ms)
{
    m_message->setText(text);
    m_message->setMaximumWidth(std::max(200, m_video->width() - 48));
    m_message->adjustSize();
    placeOverlays();
    m_message->show();
    m_message->raise();
    ms ? m_clearMessage.start(ms) : m_clearMessage.stop();
}

void PlayerPage::showControls()
{
    m_bar->show();
    m_top->show();
    blankCursor(false);
    placeOverlays();
    if (m_fullscreen) m_hide.start();
}

// In fullscreen, always hide after a moment without input, wherever the mouse is resting.
void PlayerPage::hideControls()
{
    if (!m_fullscreen) return;
    if (QApplication::activePopupWidget() || m_seek->isSliderDown() || m_volume->isSliderDown())
        return m_hide.start();      // in use: look again later
    m_bar->hide();
    m_top->hide();
    blankCursor(true);
    placeOverlays();
}

void PlayerPage::blankCursor(bool on)
{
    if (on == m_cursorHidden) return;
    m_cursorHidden = on;
    if (on) QApplication::setOverrideCursor(Qt::BlankCursor);
    else QApplication::restoreOverrideCursor();
}

// In fullscreen the controls float over the video, so the picture never changes size.
void PlayerPage::setFullscreen(bool on)
{
    if (on == m_fullscreen) return;
    m_fullscreen = on;
    if (on) {
        m_box->removeWidget(m_top);
        m_box->removeWidget(m_bar);
        m_mouse = QCursor::pos();
        qApp->installEventFilter(this);
    } else {
        qApp->removeEventFilter(this);
        m_hide.stop();
        m_box->insertWidget(0, m_top);
        m_box->addWidget(m_bar);
    }
    showControls();
}

void PlayerPage::placeOverlays()
{
    if (m_fullscreen) {
        const int top = m_top->sizeHint().height(), bar = m_bar->sizeHint().height();
        m_top->setGeometry(0, 0, width(), top);
        m_bar->setGeometry(0, height() - bar, width(), bar);
        m_top->raise();
        m_bar->raise();
    }
    m_message->move(24, 24 + (m_fullscreen && m_top->isVisible() ? m_top->height() : 0));
}

void PlayerPage::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    placeOverlays();
}

void PlayerPage::trackMenu(const char *type, QToolButton *button)
{
    QMenu menu;
    const auto tracks = m_video->tracks(type);
    const bool subs = qstrcmp(type, "sub") == 0;
    auto add = [&](const QString &text, int id, bool on) {
        QAction *a = menu.addAction(text);
        a->setCheckable(true);
        a->setChecked(on);
        connect(a, &QAction::triggered, this, [this, type, id, subs, text] {
            if (subs) m_pickedSub = id ? text : QString();
            m_video->selectTrack(type, id);
        });
    };
    if (subs && !tracks.isEmpty())
        add(tr("Off"), 0, std::none_of(tracks.begin(), tracks.end(), [](const Track &t) { return t.selected; }));
    for (const Track &t : tracks)
        add(t.label.isEmpty() ? tr("Track %1").arg(t.id) : t.label, t.id, t.selected);
    if (tracks.isEmpty())
        menu.addAction(subs ? tr("No subtitles") : tr("No audio"))->setEnabled(false);
    menu.exec(button->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
    showControls();
}

void PlayerPage::keyPressEvent(QKeyEvent *e)
{
    const double from = m_target >= 0 ? m_target : m_pos;     // repeated presses add up
    switch (e->key()) {
    case Qt::Key_Space: case Qt::Key_K: m_play->click(); break;
    case Qt::Key_Left: seek(from - 10); break;
    case Qt::Key_Right: seek(from + 10); break;
    case Qt::Key_PageDown: seek(from - 300); break;
    case Qt::Key_PageUp: seek(from + 300); break;
    case Qt::Key_Home: seek(0); break;
    case Qt::Key_Up: m_volume->setValue(m_volume->value() + 5); break;
    case Qt::Key_Down: m_volume->setValue(m_volume->value() - 5); break;
    case Qt::Key_M: m_mute->click(); break;
    case Qt::Key_H: emit hardwareDecodingToggleRequested(); break;
    case Qt::Key_A: trackMenu("audio", m_audio); break;
    case Qt::Key_S: trackMenu("sub", m_subs); break;
    case Qt::Key_N: m_next->click(); break;
    case Qt::Key_P: m_prev->click(); break;
    case Qt::Key_F: case Qt::Key_F11: emit fullscreenRequested(); break;
    case Qt::Key_Escape: m_fullscreen ? emit fullscreenRequested() : emit backRequested(); break;
    default: return QWidget::keyPressEvent(e);
    }
    showControls();
}

bool PlayerPage::eventFilter(QObject *o, QEvent *e)
{
    // Installed on the whole application in fullscreen, so moving over the controls counts too.
    // Hiding a widget can produce a move event with the mouse standing still; ignore those.
    if (m_fullscreen && (e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonPress)) {
        const QPointF at = static_cast<QMouseEvent *>(e)->globalPosition();
        if (e->type() == QEvent::MouseButtonPress || (at - m_mouse).manhattanLength() >= 2) {
            m_mouse = at;
            showControls();
        }
    }
    if (o == m_video && e->type() == QEvent::Wheel) {
        const int d = static_cast<QWheelEvent *>(e)->angleDelta().y();
        m_volume->setValue(m_volume->value() + (d > 0 ? 5 : d < 0 ? -5 : 0));
        showControls();
        return true;
    }
    if (o == m_video && e->type() == QEvent::MouseButtonPress) setFocus();
    return QWidget::eventFilter(o, e);
}
