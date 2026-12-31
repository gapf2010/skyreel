#pragma once
#include "history.h"
#include "mpvwidget.h"
#include <QElapsedTimer>
#include <QPointF>
#include <QTimer>
#include <QWidget>
#include <optional>

class QLabel;
class QVBoxLayout;
class QSlider;
class QToolButton;

// The video with its controls. Owns the rules for resuming, expired links and next/previous.
class PlayerPage : public QWidget
{
    Q_OBJECT
public:
    PlayerPage(History *history, QWidget *parent = nullptr);
    void setSource(Source *s) { m_source = s; }
    void play(const Item &item);
    void leave();                       // save the position and stop
    void setFullscreen(bool on);
    void setHardwareDecoding(bool on);
    bool autoNext = true;

signals:
    void backRequested();
    void fullscreenRequested();
    void hardwareDecodingToggleRequested();
    void titleChanged(const QString &title);

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void open(double at);
    void seek(double to);
    void onEnded(MpvWidget::End how, const QString &error);
    void onLoaded();
    void step(int by);
    void remember(bool finished = false);
    void showMessage(const QString &text, int ms = 0);
    void showControls();
    void hideControls();
    void placeOverlays();
    void blankCursor(bool on);
    void trackMenu(const char *type, QToolButton *button);
    void updateScreenAwake();
    void loadSiblings();

    History *m_history;
    Source *m_source = nullptr;
    MpvWidget *m_video;
    QWidget *m_top, *m_bar;
    QVBoxLayout *m_box;
    QLabel *m_title, *m_message, *m_time;
    QSlider *m_seek, *m_volume;
    QToolButton *m_play, *m_prev, *m_next, *m_mute, *m_audio, *m_subs, *m_full;
    QTimer m_hide, m_save, m_clearMessage;

    Item m_item;
    QVector<Item> m_videos, m_subtitles;        // same folder
    std::optional<QString> m_pickedSub;         // empty string = switched off by hand
    int m_session = 0;                          // makes late answers for an old video harmless
    double m_pos = 0, m_dur = 0, m_target = -1, m_recoveredAt = -1000;
    int m_recoveries = 0;
    bool m_active = false, m_loaded = false, m_paused = false, m_muted = false, m_expires = false, m_fullscreen = false;
    bool m_cursorHidden = false, m_failed = false;
    QPointF m_mouse;
    QElapsedTimer m_linkAge;
};
