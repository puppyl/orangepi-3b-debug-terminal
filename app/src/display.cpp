#include "display.h"

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QTimer>
#include <QTouchEvent>

LcdCanvas::LcdCanvas(QWidget *parent) : QWidget(parent), image(320, 480, QImage::Format_RGB32)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    timer = new QTimer(this);
    timer->setInterval(170);
    connect(timer, &QTimer::timeout, this, [this] {
        phase = !phase;
        if (pattern == Partial)
            update(QRect(24, 80, 64, 64));
        else
            update();
    });
}

void LcdCanvas::setPattern(Pattern next)
{
    pattern = next;
    phase = false;
    paints = drawTime = 0;
    updatePattern();
    clock.restart();
    if (pattern == Partial || pattern == Full)
        timer->start();
    update();
}

QString LcdCanvas::metrics() const
{
    const auto elapsed = clock.isValid() ? clock.elapsed() : 0;
    if (elapsed == 0 || paints == 0)
        return tr("Tap a pattern to test");
    const double paintHz = 1000.0 * static_cast<double>(paints) / elapsed;
    const double meanMs = static_cast<double>(drawTime) / paints / 1000000;
    return tr("Qt paint %1/s, mean %2 ms").arg(paintHz, 0, 'f', 1).arg(meanMs, 0, 'f', 2);
}

void LcdCanvas::updatePattern()
{
    for (int y = 0; y < image.height(); ++y) {
        auto *pixels = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int shade = x * 255 / (image.width() - 1);
            QRgb color = qRgb(0, 0, 0);
            switch (pattern) {
            case Black: case Full: break;
            case White: color = qRgb(255, 255, 255); break;
            case Red: color = qRgb(255, 0, 0); break;
            case Green: color = qRgb(0, 255, 0); break;
            case Blue: color = qRgb(0, 0, 255); break;
            case Grayscale: color = qRgb(shade, shade, shade); break;
            case Gradient: color = qRgb(shade, y * 255 / 479, 255 - shade); break;
            case Checkers: color = ((x / 20) ^ (y / 20)) & 1 ? qRgb(255,255,255) : 0xff000000; break;
            case Lines: color = (x & 1) ? qRgb(255, 255, 255) : 0xff000000; break;
            case Partial: color = qRgb(16, 24, 30); break;
            }
            pixels[x] = color;
        }
    }
}

void LcdCanvas::paintEvent(QPaintEvent *)
{
    QElapsedTimer drawing;
    drawing.start();
    QPainter painter(this);
    if (pattern == Full) {
        painter.fillRect(rect(), phase ? QColor(239, 240, 242) : QColor(15, 23, 42));
    } else {
        painter.drawImage(rect(), image);
        if (pattern == Partial)
            painter.fillRect(24, 80, 64, 64, phase ? Qt::red : Qt::blue);
    }
    painter.end();
    ++paints;
    drawTime += drawing.nsecsElapsed();
}

void LcdCanvas::mouseReleaseEvent(QMouseEvent *)
{
    timer->stop();
    if (exitTest)
        exitTest();
}

TouchCanvas::TouchCanvas(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_AcceptTouchEvents);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void TouchCanvas::clearTrace()
{
    history.clear();
    contacts.clear();
    corners.fill(false);
    haveInput = false;
    update();
}

bool TouchCanvas::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::TouchBegin: case QEvent::TouchUpdate: case QEvent::TouchEnd: {
        const auto *touch = static_cast<QTouchEvent *>(event);
        const std::array<QPointF, 4> limits{QPointF(0, 0), QPointF(width()-1, 0),
                                          QPointF(0, height()-1), QPointF(width()-1, height()-1)};
        for (const auto &point : touch->points()) {
            latest = point.position();
            haveInput = true;
            auto &trace = history[point.id() % 16];
            if (point.state() == QEventPoint::State::Pressed)
                trace.clear();
            if (trace.isEmpty() || trace.constLast() != latest) {
                if (trace.size() == 160)
                    trace.removeFirst();
                trace.append(latest);
            }
            if (point.state() == QEventPoint::State::Released)
                contacts.remove(point.id());
            else
                contacts.insert(point.id(), latest);
            for (size_t i = 0; i < limits.size(); ++i) {
                if ((limits[i] - latest).manhattanLength() <= 26)
                    corners[i] = true;
            }
        }
        if (event->type() == QEvent::TouchEnd)
            contacts.clear();
        event->accept();
        update();
        return true;
    }
    case QEvent::TouchCancel:
        contacts.clear();
        event->accept();
        update();
        return true;
    default:
        return QWidget::event(event);
    }
}

void TouchCanvas::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor("#102030"));
    painter.setRenderHint(QPainter::Antialiasing);
    const auto colorOf = [](int id) {
        return QColor::fromHsv(((id & 15) * 69 + 155) % 360, 140, 249);
    };
    const std::array<QRect, 4> targets{QRect(0, 0, 20, 20), QRect(width()-20, 0, 20, 20),
                                      QRect(0, height()-20, 20, 20),
                                      QRect(width()-20, height()-20, 20, 20)};
    for (size_t i = 0; i < targets.size(); ++i)
        painter.fillRect(targets[i], corners[i] ? QColor("#42e1aa") : QColor("#587086"));
    for (auto trace = history.cbegin(); trace != history.cend(); ++trace) {
        const auto &points = trace.value();
        painter.setPen(QPen(colorOf(trace.key()), 2));
        painter.drawPolyline(points.constData(), points.size());
    }
    for (auto point = contacts.cbegin(); point != contacts.cend(); ++point) {
        painter.setBrush(colorOf(point.key()));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(point.value(), 8, 8);
    }
    painter.setPen(Qt::white);
    const auto position = haveInput ? tr("%1, %2").arg(qRound(latest.x())).arg(qRound(latest.y()))
                                    : tr("Touch a corner or drag");
    painter.drawText(QRect(0, height()/2-25, width(), 50), Qt::AlignCenter,
                     tr("%1 active  |  %2").arg(contacts.size()).arg(position));
}
