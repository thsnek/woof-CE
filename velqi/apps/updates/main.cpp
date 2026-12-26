#include "VelqiIcon.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QTimer>
#include <QComboBox>
#include <QFile>
#include <QDir>
#include <QScrollArea>
#include <QVBoxLayout>

class UpdatesWindow : public Velqi::Window {
    Q_OBJECT
public:
    UpdatesWindow()
        : Velqi::Window(QStringLiteral("Software Updates"), QStringLiteral("updates"), QSize(760, 560)) {
        auto *logBtn = new Velqi::Button(QStringLiteral("Details"), Velqi::Button::Text, this);
        logBtn->setMinimumHeight(28);
        connect(logBtn, &QAbstractButton::clicked, this, [this]() { m_logWrap->setVisible(!m_logWrap->isVisible()); });
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(logBtn);

        auto *scroll = new QScrollArea(contentWidget());
        scroll->setWidgetResizable(true);
        scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *wrapLay = new QVBoxLayout(contentWidget());
        wrapLay->setContentsMargins(0, 0, 0, 0);
        wrapLay->addWidget(scroll);

        auto *outer = new QWidget(scroll);
        outer->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *ol = new QHBoxLayout(outer);
        ol->setContentsMargins(28, 22, 28, 24);

        auto *colHost = new QWidget(outer);
        colHost->setMaximumWidth(620);
        auto *col = new QVBoxLayout(colHost);
        col->setContentsMargins(0, 0, 0, 0);
        col->setSpacing(14);

        // Clean Restrained Status Header (no loud blue hero card!)
        auto *hero = new Velqi::Surface(Velqi::Surface::Low, 14, colHost);
        hero->setBordered(true);
        auto *hl = new QHBoxLayout(hero);
        hl->setContentsMargins(20, 18, 20, 18);
        hl->setSpacing(16);

        auto *ic = new QLabel(hero);
        ic->setFixedSize(48, 48);
        ic->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("updates"), 48));

        auto *htxt = new QVBoxLayout();
        htxt->setSpacing(4);
        m_headline = new QLabel(QStringLiteral("Software Updates"), hero);
        m_headline->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
        m_subline = new QLabel(QStringLiteral("Reading installed version…"), hero);
        m_subline->setObjectName(QStringLiteral("updMuted"));

        auto *btnRow = new QHBoxLayout();
        btnRow->setSpacing(8);
        auto *checkBtn = new Velqi::Button(QStringLiteral("Check for updates"), Velqi::Button::Filled, hero);
        m_applyBtn = new Velqi::Button(QStringLiteral("Install update"), Velqi::Button::Tonal, hero);
        m_applyBtn->setEnabled(false);
        btnRow->addWidget(checkBtn);
        btnRow->addWidget(m_applyBtn);
        btnRow->addStretch(1);

        htxt->addWidget(m_headline);
        htxt->addWidget(m_subline);
        htxt->addSpacing(6);
        htxt->addLayout(btnRow);
        hl->addWidget(ic, 0, Qt::AlignTop);
        hl->addLayout(htxt, 1);
        m_headline->setWordWrap(true);
        m_subline->setWordWrap(true);
        col->addWidget(hero);
        const auto &platform = Velqi::Platform::instance();
        const bool apk = platform.isStandaloneApk();
        if (apk) checkBtn->setText("Open Android updates");
        m_applyBtn->setVisible(!apk);
        if (platform.isAndroid() && !apk) {
            auto *channel = new QComboBox(colHost);
            channel->addItems({"stable","beta","development"});
            QDir().mkpath(QDir::homePath()+"/.config/velqi");
            const QString config = QDir::homePath()+"/.config/velqi/update-channel";
            QFile f(config);
            if (f.open(QIODevice::ReadOnly)) channel->setCurrentText(QString::fromUtf8(f.readAll()).trimmed());
            connect(channel, &QComboBox::currentTextChanged, this, [this,config](const QString &value) {
                QFile out(config);
                if (!out.open(QIODevice::WriteOnly)) { m_headline->setText(out.errorString()); return; }
                out.write(value.toUtf8()); out.close();
                m_applyBtn->setEnabled(false);
                checkUpdates();
            });
            col->addWidget(channel);
            QTimer::singleShot(300, this, &UpdatesWindow::checkUpdates);
        }

        // Dual System Partitions (clean consumer clarity)
        auto *secLbl = new QLabel(QStringLiteral("SYSTEM PARTITIONS"), colHost);
        secLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
        secLbl->setObjectName(QStringLiteral("updMuted"));
        secLbl->setContentsMargins(2, 4, 0, 0);
        col->addWidget(secLbl);

        auto *slotsRow = new QHBoxLayout();
        slotsRow->setSpacing(10);

        m_slotACard = new Velqi::Surface(Velqi::Surface::Low, 12, colHost);
        m_slotACard->setBordered(true);
        auto *sal = new QVBoxLayout(m_slotACard);
        sal->setContentsMargins(16, 14, 16, 14);
        sal->setSpacing(5);
        auto *saTop = new QHBoxLayout();
        auto *saTitle = new QLabel(QStringLiteral("System A"), m_slotACard);
        saTitle->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
        m_slotAChip = new Velqi::Chip(QStringLiteral("Active"), false, m_slotACard);
        saTop->addWidget(saTitle); saTop->addStretch(1); saTop->addWidget(m_slotAChip);
        auto *saDesc = new QLabel(QStringLiteral("Currently running operating system image."), m_slotACard);
        saDesc->setWordWrap(true);
        saDesc->setObjectName(QStringLiteral("updMuted"));
        sal->addLayout(saTop);
        sal->addWidget(saDesc);

        m_slotBCard = new Velqi::Surface(Velqi::Surface::Low, 12, colHost);
        m_slotBCard->setBordered(true);
        auto *sbl = new QVBoxLayout(m_slotBCard);
        sbl->setContentsMargins(16, 14, 16, 14);
        sbl->setSpacing(5);
        auto *sbTop = new QHBoxLayout();
        auto *sbTitle = new QLabel(QStringLiteral("System B"), m_slotBCard);
        sbTitle->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
        m_slotBChip = new Velqi::Chip(QStringLiteral("Standby"), false, m_slotBCard);
        sbTop->addWidget(sbTitle); sbTop->addStretch(1); sbTop->addWidget(m_slotBChip);
        auto *sbDesc = new QLabel(QStringLiteral("Used for seamless updates and instant rollback."), m_slotBCard);
        sbDesc->setWordWrap(true);
        sbDesc->setObjectName(QStringLiteral("updMuted"));
        sbl->addLayout(sbTop);
        sbl->addWidget(sbDesc);

        slotsRow->addWidget(m_slotACard, 1);
        slotsRow->addWidget(m_slotBCard, 1);
        col->addLayout(slotsRow);

        // Grouped Maintenance Controls
        auto *groupCol = new QVBoxLayout();
        groupCol->setSpacing(2);
        auto *dataRow = new Velqi::PreferenceRow(
            QStringLiteral("drive"), QStringLiteral("Personal files and settings"),
            QStringLiteral("Stored separately and preserved automatically across system updates"),
            Velqi::PreferenceRow::Top, colHost);
        auto *protChip = new Velqi::Chip(QStringLiteral("Protected"), false, dataRow);
        dataRow->setTrailingWidget(protChip);

        auto *appsRow = new Velqi::PreferenceRow(
            QStringLiteral("store"), QStringLiteral("Installed applications"),
            QStringLiteral("Check and update applications installed from Velqi Store"),
            Velqi::PreferenceRow::Middle, colHost);
        auto *appsBtn = new Velqi::Button(QStringLiteral("Update apps"), Velqi::Button::Tonal, appsRow);
        appsRow->setTrailingWidget(appsBtn);

        auto *rbRow = new Velqi::PreferenceRow(
            QStringLiteral("reboot"), QStringLiteral("System recovery"),
            QStringLiteral("Switch back to the previous verified system version on next restart"),
            Velqi::PreferenceRow::Bottom, colHost);
        auto *rbBtn = new Velqi::Button(QStringLiteral("Roll back"), Velqi::Button::Danger, rbRow);
        rbRow->setTrailingWidget(rbBtn);

        groupCol->addWidget(dataRow);
        groupCol->addWidget(appsRow);
        groupCol->addWidget(rbRow);
        if (platform.isAndroid()) {
            m_slotACard->hide(); m_slotBCard->hide(); secLbl->hide();
            rbRow->hide(); dataRow->hide();
            if (!apk) {
                rbBtn->setParent(colHost);
                rbBtn->setText("Restore desktop snapshot");
                groupCol->addWidget(rbBtn);
                rbBtn->show();
            }
        }
        col->addLayout(groupCol);

        m_logWrap = new Velqi::Surface(Velqi::Surface::Low, 10, colHost);
        m_logWrap->setBordered(true);
        m_logWrap->setFixedHeight(130);
        auto *ll = new QVBoxLayout(m_logWrap);
        ll->setContentsMargins(10, 8, 10, 8);
        m_log = new QPlainTextEdit(m_logWrap);
        m_log->setReadOnly(true);
        m_log->setFrameShape(QFrame::NoFrame);
        m_log->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));
        m_log->setStyleSheet(QStringLiteral("background: transparent; border: none; font-size: 11px;"));
        ll->addWidget(m_log);
        m_logWrap->hide();
        col->addWidget(m_logWrap);

        col->addStretch(1);
        ol->addWidget(colHost, 1);
        scroll->setWidget(outer);

        connect(checkBtn, &QAbstractButton::clicked, this, &UpdatesWindow::checkUpdates);
        connect(m_applyBtn, &QAbstractButton::clicked, this, &UpdatesWindow::applySystemUpdate);
        connect(appsBtn, &QAbstractButton::clicked, this, &UpdatesWindow::upgradeApps);
        connect(rbBtn, &QAbstractButton::clicked, this, &UpdatesWindow::rollbackSlot);

        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &UpdatesWindow::applyTheme);
        refreshStatus();
        applyTheme();
    }

private:
    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        for (auto *l : findChildren<QLabel *>(QStringLiteral("updMuted")))
            l->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
        updateSlotVisuals();
    }

    void updateSlotVisuals() {
        const auto &p = Velqi::Theme::instance().palette();
        const bool isA = (m_activeSlot != QStringLiteral("slot_b"));
        m_slotAChip->setText(isA ? QStringLiteral("Active") : QStringLiteral("Standby"));
        m_slotBChip->setText(isA ? QStringLiteral("Standby") : QStringLiteral("Active"));
        m_slotAChip->setToneColor(isA ? p.primaryContainer : p.surfaceContainerHigh,
                                  isA ? p.onPrimaryContainer : p.onSurfaceVariant);
        m_slotBChip->setToneColor(isA ? p.surfaceContainerHigh : p.primaryContainer,
                                  isA ? p.onSurfaceVariant : p.onPrimaryContainer);
    }

    void refreshStatus() {
        const bool android = Velqi::Platform::instance().isAndroid();
        const QString bin = android ? QStringLiteral("velqi-android-update") : QStringLiteral("velqi-sysupdate");
        auto *p = new QProcess(this);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p, android](int, QProcess::ExitStatus) {
            QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
            if (!o.isEmpty()) {
                const QString ver = o.value("version").toString(o.value("current_version").toString());
                m_activeSlot = o.value(QStringLiteral("active_slot")).toString(QStringLiteral("slot_a"));
                m_subline->setText(android ? QStringLiteral("Version %1  ·  Android Rootless Userspace").arg(ver)
                                           : QStringLiteral("Version %1  ·  Linux").arg(ver));
                updateSlotVisuals();
            }
            p->deleteLater();
        });
        p->start(bin, {QStringLiteral("status-json")});
    }

    void runTool(const QString &bin, const QStringList &args, std::function<void(int, const QString &)> done = nullptr) {
        m_logWrap->show();
        m_log->appendPlainText(QStringLiteral("$ %1 %2").arg(bin, args.join(' ')));
        auto *proc = new QProcess(this);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        auto *acc = new QString();
        connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, acc]() {
            QString chunk = QString::fromUtf8(proc->readAllStandardOutput());
            acc->append(chunk);
            m_log->appendPlainText(chunk.trimmed());
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [proc, acc, done](int code, QProcess::ExitStatus) {
            if (done) done(code, *acc);
            delete acc;
            proc->deleteLater();
        });
        proc->start(bin, args);
    }

    void checkUpdates() {
        if (Velqi::Platform::instance().isStandaloneApk()) {
            if (!Velqi::Platform::instance().openAndroidAppSettings("updates"))
                m_headline->setText("Open Updates in Android app settings");
            return;
        }
        m_headline->setText("Checking for updates…");
        const bool android = Velqi::Platform::instance().isAndroid();
        const QString bin = android ? QStringLiteral("velqi-android-update") : QStringLiteral("velqi-sysupdate");
        runTool(bin, {QStringLiteral("check")}, [this, android](int code, const QString &out) {
            if (code == 0 && out.contains(QStringLiteral("UPDATE_AVAILABLE"))) {
                m_headline->setText(android ? QStringLiteral("Velqi Desktop update available") : QStringLiteral("System update available"));
                m_applyBtn->setEnabled(true);
            } else if (code != 0) {
                m_headline->setText("Check failed · see details below");
                m_applyBtn->setEnabled(false);
            } else if (code == 0) {
                m_headline->setText(android ? QStringLiteral("Velqi Desktop is up to date") : QStringLiteral("Velqi OS is up to date"));
                m_applyBtn->setEnabled(false);
            }
            refreshStatus();
        });
    }

    void applySystemUpdate() {
        const bool android = Velqi::Platform::instance().isAndroid();
        if (QMessageBox::question(this, QStringLiteral("Install Update"),
                                  android ? QStringLiteral("Create a userspace backup snapshot and update Velqi Desktop in-place? Your personal files will be preserved.")
                                          : QStringLiteral("Download and stage the verified update onto the standby system partition?")) != QMessageBox::Yes)
            return;
        const QString bin = android ? QStringLiteral("velqi-android-update") : QStringLiteral("velqi-sysupdate");
        runTool(bin, {QStringLiteral("apply")}, [this, android](int code, const QString &) {
            if (code == 0) m_headline->setText(android ? QStringLiteral("Update installed — restart Velqi Desktop")
                                                       : QStringLiteral("Update ready — restart to apply"));
            refreshStatus();
        });
    }

    void upgradeApps() {
        runTool(QStringLiteral("velqi-pkg"), {QStringLiteral("upgrade")});
    }

    void rollbackSlot() {
        const bool android = Velqi::Platform::instance().isAndroid();
        if (QMessageBox::question(this, android ? QStringLiteral("Userspace Rollback") : QStringLiteral("System Recovery"),
                                  android ? QStringLiteral("Restore the previous Velqi Desktop snapshot from ~/.local/share/velqi/backups/?")
                                          : QStringLiteral("Switch default startup back to the previous system version?")) != QMessageBox::Yes)
            return;
        const QString bin = android ? QStringLiteral("velqi-android-update") : QStringLiteral("velqi-sysupdate");
        runTool(bin, {QStringLiteral("rollback")}, [this, android](int code, const QString &) {
            if (code == 0) m_headline->setText(android ? QStringLiteral("Snapshot restored — restart Velqi Desktop")
                                                       : QStringLiteral("Rollback prepared — restart to switch"));
            refreshStatus();
        });
    }

    QString m_activeSlot = QStringLiteral("slot_a");
    QLabel *m_headline = nullptr;
    QLabel *m_subline = nullptr;
    Velqi::Button *m_applyBtn = nullptr;
    Velqi::Surface *m_slotACard = nullptr;
    Velqi::Surface *m_slotBCard = nullptr;
    Velqi::Chip *m_slotAChip = nullptr;
    Velqi::Chip *m_slotBChip = nullptr;
    Velqi::Surface *m_logWrap = nullptr;
    QPlainTextEdit *m_log = nullptr;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-updates"));
    if (Velqi::Platform::instance().isAndroid())
        return QProcess::execute("velqi-settings",{"--page","updates"});
    UpdatesWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
