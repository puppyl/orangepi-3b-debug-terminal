#pragma once

#include <QByteArray>
#include <QSerialPort>
#include <QWidget>
#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

std::optional<QByteArray> parseSerialHex(const QString &text);
qsizetype appendBounded(QByteArray &buffer, const QByteArray &data, qsizetype limit);

class SerialPage final : public QWidget
{
public:
    explicit SerialPage(QWidget *parent = nullptr);

private:
    void refreshPorts();
    void parametersEnabled(bool enabled);
    void togglePort();
    void send();
    void receive();
    void redraw();
    void saveLog();

    QSerialPort port;
    QComboBox *ports;
    QComboBox *baud;
    QComboBox *data;
    QComboBox *stop;
    QComboBox *parity;
    QComboBox *flow;
    QCheckBox *hexOutput;
    QCheckBox *hexInput;
    QPlainTextEdit *log;
    QLineEdit *input;
    QLabel *counter;
    QLabel *status;
    QPushButton *open;
    QByteArray pending;
    QByteArray capture;
    quint64 received = 0;
    quint64 sent = 0;
    quint64 skipped = 0;
    quint64 captureClipped = 0;
};
