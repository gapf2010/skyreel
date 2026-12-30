#include "icons.h"
#include <QPainter>
#include <QPainterPath>

QIcon glyph(Glyph g, const QColor &color)
{
    QPixmap pm(96, 96);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(4, 4);              // draw on a 24x24 grid
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const QPen line(color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    auto speaker = [&] { p.drawPolygon(QPolygonF({{3, 9}, {7, 9}, {12, 4.5}, {12, 19.5}, {7, 15}, {3, 15}})); };
    auto stroke = [&] { p.setPen(line); p.setBrush(Qt::NoBrush); };
    switch (g) {
    case Glyph::Play: p.drawPolygon(QPolygonF({{7, 4}, {20, 12}, {7, 20}})); break;
    case Glyph::Pause: p.drawRect(QRectF(6, 5, 4, 14)); p.drawRect(QRectF(14, 5, 4, 14)); break;
    case Glyph::Previous: p.drawRect(QRectF(5, 5, 2.5, 14)); p.drawPolygon(QPolygonF({{19, 5}, {19, 19}, {8.500, 12}})); break;
    case Glyph::Next: p.drawRect(QRectF(16.5, 5, 2.5, 14)); p.drawPolygon(QPolygonF({{5, 5}, {5, 19}, {15.5, 12}})); break;
    case Glyph::Volume: speaker(); stroke();
        p.drawArc(QRectF(10, 8, 7, 8), -60 * 16, 120 * 16); p.drawArc(QRectF(9, 5, 12, 14), -60 * 16, 120 * 16); break;
    case Glyph::Muted: speaker(); stroke(); p.drawLine(QPointF(15.5, 9.5), QPointF(20.5, 14.5));
        p.drawLine(QPointF(20.5, 9.5), QPointF(15.5, 14.5)); break;
    case Glyph::Fullscreen: stroke();
        p.drawPolyline(QPolygonF({{4, 9}, {4, 5}, {8, 5}})); p.drawPolyline(QPolygonF({{16, 5}, {20, 5}, {20, 9}}));
        p.drawPolyline(QPolygonF({{20, 15}, {20, 19}, {16, 19}})); p.drawPolyline(QPolygonF({{8, 19}, {4, 19}, {4, 15}})); break;
    case Glyph::Back: stroke(); p.drawPolyline(QPolygonF({{11, 5}, {4, 12}, {11, 19}})); p.drawLine(QPointF(4, 12), QPointF(20, 12)); break;
    case Glyph::Up: stroke(); p.drawPolyline(QPolygonF({{5, 11}, {12, 4}, {19, 11}})); p.drawLine(QPointF(12, 4), QPointF(12, 20)); break;
    case Glyph::Folder: { QPainterPath f; f.addRoundedRect(QRectF(2, 7, 20, 13), 2, 2); f.addRoundedRect(QRectF(2, 4, 9, 7), 2, 2);
        f.setFillRule(Qt::WindingFill); p.drawPath(f); break; }
    case Glyph::Film: { QPainterPath f; f.addRoundedRect(QRectF(2, 4.5, 20, 15), 2.5, 2.5);
        f.addPolygon(QPolygonF({{9.5, 8}, {16, 12}, {9.5, 16}, {9.5, 8}})); p.drawPath(f); break; }
    }
    p.end();
    return QIcon(pm);
}
