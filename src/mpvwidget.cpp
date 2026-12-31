#include "mpvwidget.h"
#include "platform.h"
#include <QGuiApplication>
#include <QOpenGLContext>
#include <mpv/client.h>
#include <mpv/render_gl.h>
#include <stdexcept>

MpvWidget::MpvWidget(QWidget *parent) : QOpenGLWidget(parent)
{
    setMouseTracking(true);
    m_mpv = mpv_create();
    if (!m_mpv)
        throw std::runtime_error("Could not create the video player (libmpv).");

    const QByteArray ca = platform::caBundle().toUtf8();
    const std::pair<const char *, const char *> options[] = {
        {"vo", "libmpv"}, {"hwdec", "auto-safe"}, {"config", "no"}, {"terminal", "no"},
        {"input-default-bindings", "no"}, {"osc", "no"}, {"ytdl", "no"}, {"idle", "yes"},
        {"audio-client-name", "Skyreel"}, {"volume-max", "130"},
        // Generous buffering: this is what hides a slow or uneven connection.
        {"cache", "yes"}, {"demuxer-max-bytes", "256MiB"}, {"demuxer-max-back-bytes", "64MiB"},
        {"network-timeout", "30"},
        {"stream-lavf-o", "reconnect=1,reconnect_on_network_error=1,reconnect_delay_max=5"},
        // The video links act like passwords, so insist on a verified connection.
        {"tls-verify", "yes"},
    };
    for (const auto &[name, value] : options)
        if (const int rc = mpv_set_option_string(m_mpv, name, value); rc < 0)
            qWarning("mpv option %s: %s", name, mpv_error_string(rc));
    // For troubleshooting, e.g. SKYREEL_MPV_OPTIONS="hwdec=no"
    for (const QString &o : qEnvironmentVariable("SKYREEL_MPV_OPTIONS").split(' ', Qt::SkipEmptyParts))
        if (mpv_set_option_string(m_mpv, o.section('=', 0, 0).toUtf8(), o.section('=', 1).toUtf8()) < 0)
            qWarning("Ignoring player option %s", qPrintable(o));
    if (!ca.isEmpty())
        mpv_set_option_string(m_mpv, "tls-ca-file", ca);
    mpv_request_log_messages(m_mpv, qEnvironmentVariableIsSet("SKYREEL_DEBUG") ? "v" : "no");
    if (mpv_initialize(m_mpv) < 0)
        throw std::runtime_error("Could not start the video player (libmpv).");

    mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "paused-for-cache", MPV_FORMAT_FLAG);
    mpv_set_wakeup_callback(m_mpv, [](void *self) {
        auto *w = static_cast<MpvWidget *>(self);
        QMetaObject::invokeMethod(w, [w] { w->drain(); }, Qt::QueuedConnection);
    }, this);
}

MpvWidget::~MpvWidget()
{
    mpv_set_wakeup_callback(m_mpv, nullptr, nullptr);
    makeCurrent();
    if (m_gl)
        mpv_render_context_free(m_gl);
    doneCurrent();
    mpv_terminate_destroy(m_mpv);
}

void MpvWidget::initializeGL()
{
    mpv_opengl_init_params init{[](void *, const char *name) -> void * {
        QOpenGLContext *c = QOpenGLContext::currentContext();
        return c ? reinterpret_cast<void *>(c->getProcAddress(name)) : nullptr;
    }, nullptr};
    QVector<mpv_render_param> params{
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &init}};
    // With the display handle, VA-API can decode straight to the screen on Linux.
#if QT_CONFIG(xcb)
    if (auto *x = qGuiApp->nativeInterface<QNativeInterface::QX11Application>())
        params << mpv_render_param{MPV_RENDER_PARAM_X11_DISPLAY, x->display()};
#endif
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#if QT_CONFIG(wayland)
    if (auto *w = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>())
        params << mpv_render_param{MPV_RENDER_PARAM_WL_DISPLAY, w->display()};
#endif
#endif
    params << mpv_render_param{MPV_RENDER_PARAM_INVALID, nullptr};
    if (const int rc = mpv_render_context_create(&m_gl, m_mpv, params.data()); rc < 0) {
        m_gl = nullptr;
        emit ended(End::Failed, tr("Could not set up video output: %1").arg(mpv_error_string(rc)));
        return;
    }
    mpv_render_context_set_update_callback(m_gl, [](void *self) {
        auto *w = static_cast<MpvWidget *>(self);
        QMetaObject::invokeMethod(w, [w] {
            if (w->window()->isMinimized()) {       // Qt won't repaint, but mpv must not stall
                w->makeCurrent();
                w->paintGL();
                w->doneCurrent();
            } else {
                w->update();
            }
        }, Qt::QueuedConnection);
    }, this);
    if (m_pending)
        loadPending();
}

void MpvWidget::paintGL()
{
    if (!m_gl)
        return;
    const qreal dpr = devicePixelRatioF();
    mpv_opengl_fbo fbo{int(defaultFramebufferObject()), int(width() * dpr), int(height() * dpr), 0};
    int flip = 1;
    mpv_render_param params[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &fbo}, {MPV_RENDER_PARAM_FLIP_Y, &flip},
                                 {MPV_RENDER_PARAM_INVALID, nullptr}};
    mpv_render_context_render(m_gl, params);
}

void MpvWidget::command(std::initializer_list<const char *> args)
{
    QVector<const char *> argv(args);
    argv << nullptr;
    mpv_command_async(m_mpv, 0, argv.data());
}

void MpvWidget::load(const Stream &s, double start)
{
    m_stream = s;
    m_start = start;
    m_pending = true;
    if (m_gl)
        loadPending();          // otherwise initializeGL() does it
}

void MpvWidget::loadPending()
{
    m_pending = false;
    // Set as properties: the position of loadfile's options argument changed in mpv 0.38.
    const QByteArray header = m_stream.authorization.isEmpty() ? QByteArray()
                                                               : "Authorization: " + m_stream.authorization;
    mpv_set_property_string(m_mpv, "http-header-fields", header);
    mpv_set_property_string(m_mpv, "start", m_start > 0 ? QByteArray::number(m_start, 'f', 3) : QByteArray("none"));
    command({"loadfile", m_stream.url.toEncoded().constData(), "replace"});
}

void MpvWidget::stop() { m_pending = false; command({"stop"}); }
void MpvWidget::setPaused(bool on) { int v = on; mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &v); }
void MpvWidget::setMuted(bool on) { int v = on; mpv_set_property_async(m_mpv, 0, "mute", MPV_FORMAT_FLAG, &v); }
void MpvWidget::setHardwareDecoding(bool on) { mpv_set_property_string(m_mpv, "hwdec", on ? "auto-safe" : "no"); }
void MpvWidget::setVolume(int p) { double v = p; mpv_set_property_async(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &v); }
void MpvWidget::seekTo(double s) { command({"seek", QByteArray::number(s, 'f', 3).constData(), "absolute"}); }

void MpvWidget::addSubtitle(const QUrl &url, const QString &title, bool select)
{
    command({"sub-add", url.toEncoded().constData(), select ? "select" : "auto", title.toUtf8().constData()});
}

QString MpvWidget::property(const char *name) const
{
    char *s = mpv_get_property_string(m_mpv, name);
    const QString out = QString::fromUtf8(s);
    mpv_free(s);
    return out;
}

QVector<Track> MpvWidget::tracks(const char *type) const
{
    QVector<Track> out;
    const int n = property("track-list/count").toInt();
    for (int i = 0; i < n; ++i) {
        auto get = [&](const char *field) {
            return property(("track-list/" + QByteArray::number(i) + "/" + field).constData());
        };
        if (get("type") != type)
            continue;
        QStringList parts;
        for (const char *f : {"title", "lang", "codec"})
            if (const QString v = get(f); !v.isEmpty())
                parts << v;
        out << Track{get("id").toInt(), parts.join(" · "), get("selected") == "yes"};
    }
    return out;
}

void MpvWidget::selectTrack(const char *type, int id)
{
    const QByteArray v = id < 0 ? QByteArray("auto") : id ? QByteArray::number(id) : QByteArray("no");
    mpv_set_property_string(m_mpv, qstrcmp(type, "audio") == 0 ? "aid" : "sid", v);
}

void MpvWidget::drain()
{
    while (true) {
        const mpv_event *e = mpv_wait_event(m_mpv, 0);
        if (e->event_id == MPV_EVENT_NONE)
            return;
        handle(e);
    }
}

void MpvWidget::handle(const mpv_event *e)
{
    switch (e->event_id) {
    case MPV_EVENT_FILE_LOADED: emit loaded(); break;
    case MPV_EVENT_END_FILE: {
        const auto *end = static_cast<mpv_event_end_file *>(e->data);
        if (end->reason == MPV_END_FILE_REASON_EOF)
            emit ended(End::Finished, {});
        else if (end->reason == MPV_END_FILE_REASON_ERROR)
            emit ended(End::Failed, QString::fromUtf8(mpv_error_string(end->error)));
        break;
    }
    case MPV_EVENT_PROPERTY_CHANGE: {
        const auto *p = static_cast<mpv_event_property *>(e->data);
        if (!p->data)
            break;
        const QByteArray name = p->name;
        if (name == "time-pos") emit positionChanged(*static_cast<double *>(p->data));
        else if (name == "duration") emit durationChanged(*static_cast<double *>(p->data));
        else if (name == "pause") emit pausedChanged(*static_cast<int *>(p->data));
        else if (name == "paused-for-cache") emit bufferingChanged(*static_cast<int *>(p->data));
        break;
    }
    case MPV_EVENT_LOG_MESSAGE: {
        const auto *m = static_cast<mpv_event_log_message *>(e->data);
        fprintf(stderr, "[%s] %s", m->prefix, m->text);
        break;
    }
    default: break;
    }
}
