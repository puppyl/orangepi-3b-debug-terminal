#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QMap>
#include <QPointF>
#include <QVector>
#include <QWidget>
#include <array>
#include <functional>

class QTimer;

class LcdCanvas final : public QWidget
{
public:
    enum Pattern { Black, White, Red, Green, Blue, Grayscale, Gradient,
                   Checkers, Lines, Partial, Full };
    explicit LcdCanvas(QWidget *parent = nullptr);
    void setPattern(Pattern next);
    QString metrics() const;
    std::function<void()> exitTest;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updatePattern();
    QImage image;
    QTimer *timer;
    QElapsedTimer clock;
    Pattern pattern = Black;
    quint64 paints = 0;
    qint64 drawTime = 0;
    bool phase = false;
};

class TouchCanvas final : public QWidget
{
public:
    explicit TouchCanvas(QWidget *parent = nullptr);
    void clearTrace();

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QMap<int, QVector<QPointF>> history;
    QMap<int, QPointF> contacts;
    std::array<bool, 4> corners{};
    QPointF latest;
    bool haveInput = false;
};
