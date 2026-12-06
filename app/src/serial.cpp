#include "serial.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSerialPortInfo>
#include <QSettings>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

std::optional<QByteArray> parseSerialHex(const QString &text)
{
    static const QRegularExpression whitespace(QStringLiteral("\\s+"));
    static const QRegularExpression bytes(QStringLiteral("^(?:[0-9a-fA-F]{2})+$"));
    QString digits = text;
    digits.remove(whitespace);
    if (!bytes.match(digits).hasMatch())
        return std::nullopt;
    return QByteArray::fromHex(digits.toLatin1());
}

qsizetype appendBounded(QByteArray &buffer, const QByteArray &data, qsizetype limit)
{
    const auto dropped = qMax(qsizetype(0), buffer.size() + data.size() - limit);
    if (data.size() >= limit) {
        buffer = data.right(limit);
    } else {
        buffer.remove(0, dropped);
        buffer.append(data);
    }
    return dropped;
}

static QWidget *row(QWidget *parent, std::initializer_list<QWidget *> widgets)
{
    auto *w = new QWidget(parent);
    auto *layout = new QHBoxLayout(w);
    layout->setContentsMargins(0, 0, 0, 0);
    for (auto *child : widgets)
        layout->addWidget(child);
    return w;
}

SerialPage::SerialPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    ports = new QComboBox(this);
    ports->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    ports->setMinimumContentsLength(10);
    open = new QPushButton(tr("Open"), this);
    layout->addWidget(row(this, {ports, open}));

    auto *parameters = new QWidget(this);
    auto *form = new QFormLayout(parameters);
    form->setContentsMargins(0, 0, 0, 0);
    baud = new QComboBox(this);
    baud->setEditable(true);
    baud->setInsertPolicy(QComboBox::NoInsert);
    baud->lineEdit()->setProperty("touchKeyboard", true);
    baud->setValidator(new QIntValidator(1, 12000000, baud));
    baud->addItems({"9600", "19200", "38400", "57600", "115200", "230400",
                    "460800", "921600", "1000000", "2000000"});
    baud->setCurrentText(QSettings().value("serial/baud", "115200").toString());
    data = new QComboBox(this);
    for (int bits : {5, 6, 7, 8})
        data->addItem(QString::number(bits), bits);
    data->setCurrentIndex(3);
    stop = new QComboBox(this);
    stop->addItem("1", QSerialPort::OneStop);
    stop->addItem("2", QSerialPort::TwoStop);
    parity = new QComboBox(this);
    parity->addItem("None", QSerialPort::NoParity);
    parity->addItem("Even", QSerialPort::EvenParity);
    parity->addItem("Odd", QSerialPort::OddParity);
    parity->addItem("Mark", QSerialPort::MarkParity);
    parity->addItem("Space", QSerialPort::SpaceParity);
    flow = new QComboBox(this);
    flow->addItem("None", QSerialPort::NoFlowControl);
    flow->addItem("RTS/CTS", QSerialPort::HardwareControl);
    flow->addItem("XON/XOFF", QSerialPort::SoftwareControl);
    for (auto *box : {data, stop, parity, flow}) {
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setMinimumContentsLength(4);
    }
    form->addRow(tr("Baud, bits"), row(parameters, {baud, data, stop}));
    form->addRow(tr("Parity / flow"), row(parameters, {parity, flow}));
    parameters->setVisible(false);
    layout->addWidget(parameters);

    auto *advanced = new QPushButton(tr("Serial setup"), this);
    hexOutput = new QCheckBox(tr("RX hex"), this);
    hexInput = new QCheckBox(tr("TX hex"), this);
    layout->addWidget(row(this, {advanced, hexOutput, hexInput}));

    log = new QPlainTextEdit(this);
    log->setReadOnly(true);
    log->setMaximumBlockCount(500);
    log->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    log->setMinimumHeight(36);
    layout->addWidget(log, 1);

    input = new QLineEdit(this);
    input->setProperty("touchKeyboard", true);
    input->setPlaceholderText(tr("Send text"));
    input->setMaxLength(8192);
    auto *transmit = new QPushButton(tr("Send"), this);
    layout->addWidget(row(this, {input, transmit}));
    counter = new QLabel(this);
    counter->setWordWrap(true);
    status = new QLabel(tr("Connect a USB serial adapter"), this);
    status->setWordWrap(true);
    layout->addWidget(counter);
    layout->addWidget(status);
    auto *clear = new QPushButton(tr("Clear"), this);
    auto *save = new QPushButton(tr("Save RX"), this);
    layout->addWidget(row(this, {clear, save}));

    connect(advanced, &QPushButton::clicked, this, [parameters] {
        parameters->setVisible(!parameters->isVisible());
    });
    connect(open, &QPushButton::clicked, this, [this] { togglePort(); });
    connect(transmit, &QPushButton::clicked, this, [this] { send(); });
    connect(input, &QLineEdit::returnPressed, this, [this] { send(); });
    connect(save, &QPushButton::clicked, this, [this] { saveLog(); });
    connect(clear, &QPushButton::clicked, this, [this] {
        pending.clear();
        capture.clear();
        log->clear();
        received = sent = skipped = captureClipped = 0;
        redraw();
    });
    connect(hexInput, &QCheckBox::toggled, this, [this](bool hex) {
        input->setPlaceholderText(hex ? tr("Hex bytes, e.g. 01 FF") : tr("Send text"));
    });
    connect(&port, &QIODevice::readyRead, this, [this] { receive(); });
    connect(&port, &QIODevice::bytesWritten, this, [this](qint64 bytes) { sent += bytes; });
    connect(&port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
        if (error == QSerialPort::NoError)
            return;
        status->setText(port.errorString());
        if (error == QSerialPort::ResourceError && port.isOpen()) {
            port.close();
            open->setText(tr("Open"));
            ports->setEnabled(true);
            parametersEnabled(true);
        }
    });

    auto *enumerate = new QTimer(this);
    enumerate->setInterval(1400);
    connect(enumerate, &QTimer::timeout, this, [this] { refreshPorts(); });
    enumerate->start();
    auto *paint = new QTimer(this);
    paint->setInterval(140);
    connect(paint, &QTimer::timeout, this, [this] { redraw(); });
    paint->start();
    refreshPorts();
    redraw();
}

void SerialPage::parametersEnabled(bool enabled)
{
    for (auto *box : {baud, data, stop, parity, flow})
        box->setEnabled(enabled);
}

void SerialPage::refreshPorts()
{
    if (port.isOpen())
        return;
    QHash<QString, QString> stable;
    for (const auto &directory : {"/dev/serial/by-path", "/dev/serial/by-id"}) {
        QDir links(directory);
        for (const auto &name : links.entryList(QDir::Files | QDir::System, QDir::Name)) {
            auto path = links.filePath(name);
            auto target = QFileInfo(path).canonicalFilePath();
            if (!target.isEmpty() && !stable.contains(target))
                stable.insert(target, path);
        }
    }
    QList<QPair<QString, QString>> devices;
    const auto all = QSerialPortInfo::availablePorts();
    for (const auto &info : all) {
        const auto node = info.systemLocation();
        if (!node.startsWith("/dev/ttyUSB") && !node.startsWith("/dev/ttyACM"))
            continue;
        const auto label = info.description().isEmpty() ? info.portName() :
            info.portName() + QStringLiteral(" · ") + info.description();
        devices.append({label, stable.value(node, node)});
    }
    std::sort(devices.begin(), devices.end());
    if (ports->count() == devices.size()) {
        bool same = true;
        for (int i = 0; i < ports->count(); ++i)
            same &= ports->itemData(i).toString() == devices.at(i).second;
        if (same)
            return;
    }
    const auto old = ports->currentData();
    ports->clear();
    for (const auto &[label, path] : devices)
        ports->addItem(label, path);
    const int index = ports->findData(old);
    if (index >= 0)
        ports->setCurrentIndex(index);
}

void SerialPage::togglePort()
{
    if (port.isOpen()) {
        port.close();
        open->setText(tr("Open"));
        ports->setEnabled(true);
        parametersEnabled(true);
        status->setText(tr("Serial port closed"));
        return;
    }
    if (ports->currentIndex() < 0) {
        status->setText(tr("No USB serial port"));
        return;
    }
    bool ok = false;
    const int rate = baud->currentText().toInt(&ok);
    if (!ok || rate <= 0) {
        status->setText(tr("Enter a valid baud rate"));
        return;
    }
    port.setPortName(ports->currentData().toString());
    const auto configured = port.setBaudRate(rate)
        && port.setDataBits(QSerialPort::DataBits(data->currentData().toInt()))
        && port.setStopBits(QSerialPort::StopBits(stop->currentData().toInt()))
        && port.setParity(QSerialPort::Parity(parity->currentData().toInt()))
        && port.setFlowControl(QSerialPort::FlowControl(flow->currentData().toInt()));
    if (!configured || !port.open(QIODevice::ReadWrite)) {
        status->setText(tr("Open or serial setup failed: %1").arg(port.errorString()));
        return;
    }
    status->setText(tr("Connected at %1 baud").arg(rate));
    QSettings().setValue("serial/baud", rate);
    open->setText(tr("Close"));
    ports->setEnabled(false);
    parametersEnabled(false);
}

void SerialPage::send()
{
    if (!port.isOpen()) {
        status->setText(tr("Open a serial port first"));
        return;
    }
    if (port.bytesToWrite() > 128 * 1024) {
        status->setText(tr("TX queue full. Check flow control."));
        return;
    }
    const auto payload = hexInput->isChecked() ? parseSerialHex(input->text())
                                               : std::optional<QByteArray>(input->text().toUtf8());
    if (!payload || payload->isEmpty()) {
        status->setText(tr("Enter text or complete hex byte pairs"));
        return;
    }
    if (port.write(*payload) != payload->size()) {
        status->setText(tr("TX write failed: %1").arg(port.errorString()));
        return;
    }
    input->clear();
}

void SerialPage::receive()
{
    const auto chunk = port.readAll();
    received += chunk.size();
    skipped += appendBounded(pending, chunk, 64 * 1024);
    captureClipped += appendBounded(capture, chunk, 2 * 1024 * 1024);
}

void SerialPage::redraw()
{
    const auto next = tr("TX %1  RX %2  Display skipped %3  Log clipped %4")
                          .arg(sent).arg(received).arg(skipped).arg(captureClipped);
    if (counter->text() != next)
        counter->setText(next);
    if (pending.isEmpty() || !isVisible())
        return;
    const auto bytes = pending.left(4096);
    pending.remove(0, bytes.size());
    QString rendered;
    if (hexOutput->isChecked()) {
        for (qsizetype offset = 0; offset < bytes.size(); offset += 24) {
            rendered += QString::fromLatin1(bytes.mid(offset, 24).toHex(' ').toUpper());
            rendered += '\n';
        }
    } else {
        for (auto byte : bytes) {
            const auto value = static_cast<unsigned char>(byte);
            if (value == '\r')
                continue;
            if (value == '\n' || value == '\t' || (value >= 32 && value <= 126))
                rendered.append(QLatin1Char(static_cast<char>(value)));
            else
                rendered.append(QChar(0x00b7));
        }
    }
    if (log->document()->characterCount() + rendered.size() > 96000) {
        QTextCursor trim(log->document());
        trim.setPosition(32000, QTextCursor::KeepAnchor);
        trim.removeSelectedText();
    }
    log->moveCursor(QTextCursor::End);
    log->insertPlainText(rendered);
}

void SerialPage::saveLog()
{
    const auto targetDir = qEnvironmentVariable("STATE_DIRECTORY", QDir::homePath());
    const auto name = "serial-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz") + ".bin";
    QSaveFile file(QDir(targetDir).filePath(name));
    if (!file.open(QIODevice::WriteOnly) || file.write(capture) != capture.size() || !file.commit()) {
        status->setText(tr("Save failed: %1").arg(file.errorString()));
        return;
    }
    status->setText(tr("Saved %1").arg(name));
}
