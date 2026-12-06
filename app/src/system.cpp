#include "system.h"

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkInterface>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTimer>
#include <QVBoxLayout>
#include <QtEndian>

QString readText(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(file.read(16384)).trimmed();
}

QString systemSummary()
{
    const auto meminfo = readText("/proc/meminfo").split('\n');
    const auto stat = readText("/proc/stat").section('\n', 0, 0).simplified().split(' ');
    quint64 ticks = 0, idle = 0;
    for (int i = 1; i < qMin(stat.size(), qsizetype(9)); ++i)
        ticks += stat[i].toULongLong();
    if (stat.size() > 5)
        idle = stat[4].toULongLong() + stat[5].toULongLong();
    static quint64 previousTicks = 0, previousIdle = 0;
    const QString usage = previousTicks && ticks > previousTicks
        ? QString::number(100.0 * (1.0 - double(idle - previousIdle) / (ticks - previousTicks)), 'f', 0) + "%"
        : "—";
    previousTicks = ticks;
    previousIdle = idle;
    const auto temperature = readText("/sys/class/thermal/thermal_zone0/temp");
    const auto cpuFrequency = readText("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq");
    const auto root = QStorageInfo::root();
    const auto version = readText("/usr/share/opi-terminal/build-id");
    const auto armbian = readText("/etc/armbian-release");
    const auto ports = QDir("/dev").entryList({"ttyUSB*", "ttyACM*"}, QDir::System | QDir::Files);
    const auto apDriver = QFileInfo("/sys/class/net/" + qEnvironmentVariable("OPI_WIFI_INTERFACE", "wlan0")
                                    + "/device/driver").symLinkTarget();
    return QStringList{
        QSysInfo::prettyProductName(),
        "Armbian " + armbian.section("VERSION=", 1).section('\n', 0, 0),
        "Linux " + QSysInfo::kernelVersion(),
        "Application " OPI_TERMINAL_VERSION,
        "Firmware " + version.left(12),
        "CPU " + QSysInfo::currentCpuArchitecture() + " / " + usage,
        "Temperature " + (temperature.isEmpty() ? "—" : QString::number(temperature.toDouble()/1000, 'f', 1) + " °C"),
        "CPU0 " + (cpuFrequency.isEmpty() ? "—" : QString::number(cpuFrequency.toDouble()/1000, 'f', 0) + " MHz"),
        "Uptime " + readText("/proc/uptime").section(' ', 0, 0) + " s",
        "Disk free " + QString::number(root.bytesAvailable()/1073741824.0, 'f', 2) + " GiB of "
            + QString::number(root.bytesTotal()/1073741824.0, 'f', 2),
        meminfo.filter("MemTotal:").join(' ').simplified(),
        meminfo.filter("MemAvailable:").join(' ').simplified(),
        "DRM " + qEnvironmentVariable("OPI_DRM_DEVICE", "—"),
        "Framebuffer " + qEnvironmentVariable("OPI_FB_DEVICE", "—"),
        "Touch " + qEnvironmentVariable("OPI_TOUCH_DEVICE", "—"),
        "USB serial ports " + QString::number(ports.size()),
        "Wi-Fi driver " + (apDriver.isEmpty() ? "—" : QFileInfo(apDriver).fileName()),
    }.join('\n');
}

QString networkSummary()
{
    QStringList result;
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const auto &device : interfaces) {
        if (device.flags().testFlag(QNetworkInterface::IsLoopBack))
            continue;
        const auto type = device.type() == QNetworkInterface::Wifi ? "Wi-Fi" :
                          device.type() == QNetworkInterface::Ethernet ? "Ethernet" : "Network";
        result << QString("%1 %2  %3").arg(type, device.name(),
                  device.flags().testFlag(QNetworkInterface::IsRunning) ? "link up" : "link down");
        result << device.hardwareAddress();
        for (const auto &entry : device.addressEntries())
            result << entry.ip().toString() + "/" + QString::number(entry.prefixLength());
        result << "";
    }
    const auto routes = readText("/proc/net/route").split('\n');
    for (const auto &route : routes) {
        const auto parts = route.simplified().split(' ');
        if (parts.size() > 2 && parts[1] == "00000000") {
            bool ok = false;
            const auto address = parts[2].toUInt(&ok, 16);
            if (ok)
                result << "Gateway " + QHostAddress(qbswap(address)).toString();
        }
    }
    const auto dns = readText("/etc/resolv.conf").split('\n').filter("nameserver ");
    for (const auto &line : dns)
        result << line;
    return result.join('\n');
}

HotspotPage::HotspotPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    const auto defaults = QJsonDocument::fromJson(readText("/usr/share/opi-terminal/hotspot-defaults.json").toUtf8()).object();
    ssid = new QLineEdit(QSettings().value("hotspot/ssid", defaults.value("ssid").toString("OPi-3B")).toString(), this);
    ssid->setProperty("touchKeyboard", true);
    ssid->setMaxLength(32);
    password = new QLineEdit(this);
    password->setProperty("touchKeyboard", true);
    password->setPlaceholderText(tr("8–63 printable characters"));
    password->setMaxLength(63);
    password->setEchoMode(QLineEdit::Password);
    autostart = new QCheckBox(tr("Start on boot"), this);
    autostart->setChecked(defaults.value("autostart").toBool(true));
    form->addRow(tr("SSID"), ssid);
    form->addRow(tr("WPA2"), password);
    layout->addLayout(form);
    auto *actions = new QHBoxLayout;
    auto *apply = new QPushButton(tr("Save"), this);
    auto *start = new QPushButton(tr("Start"), this);
    auto *stop = new QPushButton(tr("Stop"), this);
    for (auto *button : {apply, start, stop})
        actions->addWidget(button);
    layout->addWidget(autostart);
    layout->addLayout(actions);
    auto *show = new QPushButton(tr("Refresh"), this);
    layout->addWidget(show);
    status = new QLabel(tr("Set a WPA2 password before starting the hotspot"), this);
    status->setWordWrap(true);
    layout->addWidget(status);
    details = new QPlainTextEdit(this);
    details->setReadOnly(true);
    layout->addWidget(details, 1);
    worker = new QProcess(this);
    connect(apply, &QPushButton::clicked, this, [this] {
        const QJsonObject values{{"ssid", ssid->text()}, {"password", password->text()},
                                 {"autostart", autostart->isChecked()}};
        command("save", QJsonDocument(values).toJson(QJsonDocument::Compact));
    });
    connect(start, &QPushButton::clicked, this, [this] { command("start"); });
    connect(stop, &QPushButton::clicked, this, [this] { command("stop"); });
    connect(show, &QPushButton::clicked, this, [this] { refresh(); });
    connect(worker, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            status->setText(tr("Hotspot service unavailable"));
    });
    connect(worker, &QProcess::started, this, [this] {
        worker->write(worker->property("input").toByteArray());
        worker->setProperty("input", {});
        worker->closeWriteChannel();
    });
    connect(worker, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        const auto operation = worker->property("operation").toString();
        const auto output = QString::fromUtf8(worker->readAllStandardOutput()).trimmed();
        const auto error = QString::fromUtf8(worker->readAllStandardError()).trimmed();
        if (code != 0 || exit != QProcess::NormalExit) {
            status->setText(error.isEmpty() ? tr("Hotspot command failed") : error);
            return;
        }
        if (operation == "save") {
            QSettings().setValue("hotspot/ssid", ssid->text());
            password->clear();
        }
        status->setText(operation == "status" ? tr("Hotspot status") : tr("Applied"));
        details->setPlainText(output);
        if (operation != "status")
            refresh();
    });
}

void HotspotPage::refresh()
{
    command("status");
}

void HotspotPage::command(const QString &name, const QByteArray &input)
{
    if (worker->state() != QProcess::NotRunning)
        return;
    worker->setProperty("operation", name);
    worker->setProperty("input", input);
    status->setText(tr("Contacting NetworkManager…"));
    worker->start("/usr/bin/sudo", {"-n", "/usr/libexec/opi-control", name});
}
