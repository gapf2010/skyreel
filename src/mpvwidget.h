#pragma once
#include "source.h"
#include <QOpenGLWidget>

struct mpv_handle;
struct mpv_render_context;
struct mpv_event;

struct Track { int id; QString label; bool selected; };

class MpvWidget : public QOpenGLWidget
{
    Q_OBJECT
public:
    enum class End { Finished, Failed };
    explicit MpvWidget(QWidget *parent = nullptr);
    ~MpvWidget() override;

    void load(const Stream &s, double start);
    void stop();
    void setPaused(bool on);
    void seekTo(double seconds);
    void setVolume(int percent);
    void setHardwareDecoding(bool on);      // takes effect at once, even while playing
    void setMuted(bool on);
    void addSubtitle(const QUrl &url, const QString &title, bool select);
    QVector<Track> tracks(const char *type) const;      // "audio" or "sub"
    void selectTrack(const char *type, int id);         // 0 = off, -1 = automatic
    QString property(const char *name) const;

signals:
    void loaded();
    void positionChanged(double seconds);
    void durationChanged(double seconds);
    void pausedChanged(bool paused);
    void bufferingChanged(bool buffering);
    void ended(MpvWidget::End how, const QString &error);
    void doubleClicked();

protected:
    void initializeGL() override;
    void paintGL() override;
    void mouseDoubleClickEvent(QMouseEvent *) override { emit doubleClicked(); }

private:
    void drain();
    void handle(const mpv_event *e);
    void command(std::initializer_list<const char *> args);
    void loadPending();

    mpv_handle *m_mpv = nullptr;
    mpv_render_context *m_gl = nullptr;
    Stream m_stream;
    double m_start = 0;
    bool m_pending = false;
};
