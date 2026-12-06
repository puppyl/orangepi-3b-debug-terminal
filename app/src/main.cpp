#include "display.h"
#include "serial.h"
#include "system.h"

#include <QApplication>
#include <QCheckBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <array>

class TouchKeyboard final : public QWidget
{
public:
    explicit TouchKeyboard(QWidget *parent = nullptr) : QWidget(parent)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(4, 1, 4, 4);
        layout->setSpacing(3);
        for (int row = 0; row < 4; ++row) {
            auto *keys = new QHBoxLayout;
            keys->setSpacing(3);
            for (int column = 0; column < (row == 3 ? 8 : 10); ++column) {
                auto *button = key({});
                keys->addWidget(button, 1);
                letterKeys.append(button);
                connect(button, &QPushButton::clicked, this, [this, button] {
                    if (field)
                        field->insert(button->property("character").toString());
                });
            }
            layout->addLayout(keys);
        }
        auto *controls = new QHBoxLayout;
        auto *shift = key(tr("Shift"));
        auto *mode = key(tr("Symbols"));
        auto *space = key(tr("Space"));
        auto *erase = key(tr("Del"));
        auto *done = key(tr("Done"));
        for (auto *button : {shift, mode, space, erase, done})
            controls->addWidget(button);
        layout->addLayout(controls);
        connect(shift, &QPushButton::clicked, this, [this] { upper = !upper; updateKeys(); });
        connect(mode, &QPushButton::clicked, this, [this] { symbols = !symbols; updateKeys(); });
        connect(space, &QPushButton::clicked, this, [this] { if (field) field->insert(" "); });
        connect(erase, &QPushButton::clicked, this, [this] { if (field) field->backspace(); });
        connect(done, &QPushButton::clicked, this, [this] {
            if (field)
                field->clearFocus();
            hide();
        });
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *focused) {
            auto *edit = qobject_cast<QLineEdit *>(focused);
            field = edit && edit->property("touchKeyboard").toBool() ? edit : nullptr;
            setVisible(field && QSettings().value("ui/keyboard", true).toBool());
        });
        updateKeys();
        hide();
    }

private:
    QPushButton *key(const QString &text)
    {
        auto *button = new QPushButton(text, this);
        button->setObjectName("key");
        button->setFocusPolicy(Qt::NoFocus);
        button->setMinimumWidth(18);
        return button;
    }

    void updateKeys()
    {
        const QString letters = "1234567890qwertyuiopasdfghjkl.zxcvbnm-";
        const QString punct = "!@#$%^&*()-_=+[]{}\\|;:'\",.<>/?~`01234567";
        QString keys = symbols ? punct : (upper ? letters.toUpper() : letters);
        while (keys.size() < letterKeys.size())
            keys.append('.');
        for (qsizetype i = 0; i < letterKeys.size(); ++i) {
            const auto character = keys.mid(i, 1);
            letterKeys.at(i)->setProperty("character", character);
            letterKeys.at(i)->setText(character == "&" ? "&&" : character);
        }
    }

    QList<QPushButton *> letterKeys;
    QPointer<QLineEdit> field;
    bool upper = false;
    bool symbols = false;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setOrganizationName("OPiTerminal");
    app.setApplicationName("DebugTerminal");
    const bool smoke = app.arguments().contains("--smoke-test");
    if (smoke) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                           qEnvironmentVariable("TMPDIR", "/tmp") + "/opi-terminal-test");
    }

    app.setStyle("Fusion");
    app.setStyleSheet(R"(
        QWidget { background: #102030; color: #e7eef6; font-size: 14px; }
        QLabel#title { color: #f6f9fb; font-size: 20px; font-weight: 700; }
        QPushButton, QComboBox, QLineEdit {
            background-color: #19334a; border: 1px solid #38566f;
            border-radius: 5px; padding: 5px; min-height: 26px;
        }
        QPushButton#key { padding: 0; min-height: 31px; border-radius: 3px; }
        QPushButton:pressed { background: #246a65; }
        QPushButton:disabled, QComboBox:disabled { color: #71879a; }
        QPlainTextEdit { background: #0b1723; border: 1px solid #38566f; }
        QCheckBox { min-height: 31px; }
    )");

    QWidget root;
    root.setFocusPolicy(Qt::StrongFocus);
    auto *outer = new QVBoxLayout(&root);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *stack = new QStackedWidget(&root);
    outer->addWidget(stack, 1);
    outer->addWidget(new TouchKeyboard(&root));

    auto *shell = new QWidget(stack);
    stack->addWidget(shell);
    auto *shellLayout = new QVBoxLayout(shell);
    shellLayout->setContentsMargins(7, 6, 7, 6);
    shellLayout->setSpacing(5);
    auto *banner = new QHBoxLayout;
    auto *back = new QPushButton(QObject::tr("Back"), shell);
    back->setFocusPolicy(Qt::NoFocus);
    auto *title = new QLabel(QObject::tr("Debug Terminal"), shell);
    title->setObjectName("title");
    banner->addWidget(title, 1);
    banner->addWidget(back);
    shellLayout->addLayout(banner);

    auto *pages = new QStackedWidget(shell);
    shellLayout->addWidget(pages, 1);
    auto *home = new QWidget(pages);
    auto *menu = new QGridLayout(home);
    menu->setContentsMargins(2, 4, 2, 4);
    menu->setSpacing(8);
    pages->addWidget(home);

    auto *sys = new QPlainTextEdit(pages);
    auto *net = new QPlainTextEdit(pages);
    sys->setReadOnly(true);
    net->setReadOnly(true);
    auto *hotspot = new HotspotPage(pages);
    auto *serial = new SerialPage(pages);

    auto *lcdMenu = new QWidget(pages);
    auto *lcdLayout = new QGridLayout(lcdMenu);
    auto *lcd = new LcdCanvas(stack);
    stack->addWidget(lcd);
    auto *paintReport = new QLabel(QObject::tr("Tap the test image to return"), lcdMenu);
    paintReport->setWordWrap(true);
    lcd->exitTest = [&] {
        paintReport->setText(lcd->metrics() + "\n" + QObject::tr("Panel refresh requires measurement."));
        stack->setCurrentWidget(shell);
    };
    const std::array<QString, 11> patterns = {
        "Black", "White", "Red", "Green", "Blue", "Grayscale",
        "Color ramp", "Checkerboard", "One-pixel lines", "Partial refresh", "Full refresh"
    };
    for (int index = 0; index < int(patterns.size()); ++index) {
        auto *item = new QPushButton(patterns.at(index), lcdMenu);
        lcdLayout->addWidget(item, index / 2, index % 2);
        QObject::connect(item, &QPushButton::clicked, &root, [&, index] {
            lcd->setPattern(static_cast<LcdCanvas::Pattern>(index));
            stack->setCurrentWidget(lcd);
        });
    }
    lcdLayout->addWidget(paintReport, 6, 0, 1, 2);

    auto *touchView = new QWidget(stack);
    stack->addWidget(touchView);
    auto *touchLayout = new QGridLayout(touchView);
    touchLayout->setContentsMargins(0, 0, 0, 0);
    auto *touch = new TouchCanvas(touchView);
    touchLayout->addWidget(touch, 0, 0);
    auto *touchExit = new QPushButton(QObject::tr("Back"), touchView);
    touchExit->setFocusPolicy(Qt::NoFocus);
    touchLayout->addWidget(touchExit, 0, 0, Qt::AlignTop | Qt::AlignHCenter);
    QObject::connect(touchExit, &QPushButton::clicked, &root, [&] {
        stack->setCurrentWidget(shell);
    });

    auto *settings = new QWidget(pages);
    auto *settingsLayout = new QVBoxLayout(settings);
    auto *keyboard = new QCheckBox(QObject::tr("Touch keyboard"), settings);
    keyboard->setChecked(QSettings().value("ui/keyboard", true).toBool());
    settingsLayout->addWidget(keyboard);
    settingsLayout->addStretch();
    QObject::connect(keyboard, &QCheckBox::toggled, &root, [](bool enabled) {
        QSettings().setValue("ui/keyboard", enabled);
    });

    auto *power = new QWidget(pages);
    auto *powerLayout = new QVBoxLayout(power);
    auto *powerStatus = new QLabel(power);
    powerStatus->setWordWrap(true);
    auto *confirm = new QPushButton(QObject::tr("Confirm"), power);
    confirm->setEnabled(false);
    auto *powerProcess = new QProcess(power);
    for (const auto &action : {QString("poweroff"), QString("reboot")}) {
        auto *button = new QPushButton(action == "reboot" ? QObject::tr("Reboot") :
                                      QObject::tr("Shut down"), power);
        powerLayout->addWidget(button);
        QObject::connect(button, &QPushButton::clicked, &root, [&, action] {
            confirm->setProperty("action", action);
            powerStatus->setText(action == "reboot" ? QObject::tr("Reboot the Orange Pi?") :
                                 QObject::tr("Shut down the Orange Pi?"));
            confirm->setEnabled(true);
        });
    }
    powerLayout->addWidget(powerStatus);
    powerLayout->addWidget(confirm);
    powerLayout->addStretch();
    QObject::connect(confirm, &QPushButton::clicked, &root, [&] {
        confirm->setEnabled(false);
        powerProcess->start("/usr/bin/sudo", {"-n", "/usr/libexec/opi-control",
                                             confirm->property("action").toString()});
    });
    QObject::connect(powerProcess, &QProcess::errorOccurred, &root, [=](QProcess::ProcessError) {
        powerStatus->setText(QObject::tr("Power service unavailable"));
    });
    QObject::connect(powerProcess, &QProcess::finished, &root, [=](int code, QProcess::ExitStatus) {
        if (code != 0)
            powerStatus->setText(QString::fromUtf8(powerProcess->readAllStandardError()).trimmed());
    });

    const std::array<std::pair<QString, QWidget *>, 8> entries = {{
        {"Serial Terminal", serial}, {"Wi-Fi Hotspot", hotspot}, {"LCD Test", lcdMenu},
        {"Touch Test", nullptr}, {"System Info", sys}, {"Network Info", net},
        {"Settings", settings}, {"Power", power},
    }};
    QList<QPushButton *> menuButtons;
    for (int index = 0; index < int(entries.size()); ++index) {
        const auto [label, page] = entries.at(index);
        auto *button = new QPushButton(label, home);
        menuButtons.append(button);
        button->setMinimumHeight(62);
        menu->addWidget(button, index / 2, index % 2);
        if (page)
            pages->addWidget(page);
        QObject::connect(button, &QPushButton::clicked, &root, [&, label, page] {
            root.setFocus();
            if (!page) {
                touch->clearTrace();
                stack->setCurrentWidget(touchView);
                return;
            }
            if (page == hotspot && !smoke)
                hotspot->refresh();
            pages->setCurrentWidget(page);
            title->setText(label);
            back->show();
        });
    }
    back->hide();
    QObject::connect(back, &QPushButton::clicked, &root, [&] {
        confirm->setEnabled(false);
        powerStatus->clear();
        pages->setCurrentWidget(home);
        title->setText(QObject::tr("Debug Terminal"));
        root.setFocus();
        back->hide();
    });
    const auto refresh = [=] {
        if (pages->currentWidget() == sys) sys->setPlainText(systemSummary());
        if (pages->currentWidget() == net) net->setPlainText(networkSummary());
    };
    QTimer updateInfo;
    updateInfo.setInterval(1800);
    QObject::connect(&updateInfo, &QTimer::timeout, &root, refresh);
    QObject::connect(pages, &QStackedWidget::currentChanged, &root, refresh);
    updateInfo.start();

    root.resize(320, 480);
    if (smoke) {
        root.show();
        QTimer::singleShot(0, [&] {
            for (auto *button : menuButtons) {
                button->click();
                if (stack->currentWidget() == touchView)
                    touchExit->click();
                else
                    back->click();
            }
            lcd->setPattern(LcdCanvas::Checkers);
            stack->setCurrentWidget(lcd);
            QTimer::singleShot(80, &app, [&] {
                app.exit(lcd->metrics().contains("Qt paint") ? 0 : 3);
            });
        });
    } else {
        root.showFullScreen();
    }
    return app.exec();
}
