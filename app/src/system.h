#pragma once

#include <QByteArray>
#include <QString>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProcess;

QString readText(const QString &file);
QString systemSummary();
QString networkSummary();

class HotspotPage final : public QWidget
{
public:
    explicit HotspotPage(QWidget *parent = nullptr);
    void refresh();

private:
    void command(const QString &name, const QByteArray &input = {});
    QLineEdit *ssid;
    QLineEdit *password;
    QCheckBox *autostart;
    QLabel *status;
    QPlainTextEdit *details;
    QProcess *worker;
};
