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
        m_checkBtn = new Velqi::Button(QStringLiteral("Check for updates"), Velqi::Button::Filled, hero);
        m_applyBtn = new Velqi::Button(QStringLiteral("Install update"), Velqi::Button::Tonal, hero);
        m_cancelBtn = new Velqi::Button(QStringLiteral("Cancel"), Velqi::Button::Outlined, hero);
        m_apkBtn = new Velqi::Button(QStringLiteral("Update Android App"), Velqi::Button::Outlined, hero);
        m_applyBtn->setEnabled(false);
        m_cancelBtn->hide();
        m_apkBtn->hide();
        btnRow->addWidget(m_checkBtn);
        btnRow->addWidget(m_applyBtn);
        btnRow->addWidget(m_cancelBtn);
        btnRow->addWidget(m_apkBtn);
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
        if (platform.isAndroid()) {
            auto *chanRow = new Velqi::PreferenceRow(
                QStringLiteral("updates"), QStringLiteral("Release Channel"),
                QStringLiteral("Select which signed release channel to track"),
                Velqi::PreferenceRow::Single, colHost);
            auto *channel = new QComboBox(chanRow);
            channel->addItem(QStringLiteral("Stable"), QStringLiteral("stable"));
            channel->addItem(QStringLiteral("Beta"), QStringLiteral("beta"));
            channel->addItem(QStringLiteral("Development"), QStringLiteral("development"));
            QDir().mkpath(QDir::homePath() + QStringLiteral("/.config/velqi"));
            const QString config = QDir::homePath() + QStringLiteral("/.config/velqi/update-channel");
            QFile f(config);
            if (f.open(QIODevice::ReadOnly)) {
                const int idx = channel->findData(QString::fromUtf8(f.readAll()).trimmed());
                if (idx >= 0) channel->setCurrentIndex(idx);
            }
            connect(channel, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, channel, config](int idx) {
                const QString value = channel->itemData(idx).toString();
                QFile out(config);
                if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    m_headline->setText(out.errorString());
                    return;
                }
                out.write(value.toUtf8());
                out.close();
                m_applyBtn->setEnabled(false);
                checkUpdates();
            });
            chanRow->setTrailingWidget(channel);
            col->addWidget(chanRow);
        }

        // Dual System Partitions (PC A/B edition)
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

        m_repairRow = new Velqi::PreferenceRow(
            QStringLiteral("wrench"), QStringLiteral("Verify & repair installation"),
            QStringLiteral("Detect missing or corrupted desktop components and restore from signed releases"),
            Velqi::PreferenceRow::Middle, colHost);
        m_repairBtn = new Velqi::Button(QStringLiteral("Verify & repair"), Velqi::Button::Tonal, m_repairRow);
        m_repairRow->setTrailingWidget(m_repairBtn);

        m_rbRow = new Velqi::PreferenceRow(
            QStringLiteral("reboot"),
            platform.isAndroid() ? QStringLiteral("Userspace snapshot rollback") : QStringLiteral("System recovery"),
            platform.isAndroid() ? QStringLiteral("Checking available rollback snapshots…")
                                 : QStringLiteral("Switch back to the previous verified system version on next restart"),
            Velqi::PreferenceRow::Bottom, colHost);
        m_rbBtn = new Velqi::Button(platform.isAndroid() ? QStringLiteral("Restore snapshot") : QStringLiteral("Roll back"),
                                    Velqi::Button::Danger, m_rbRow);
        m_rbRow->setTrailingWidget(m_rbBtn);

        groupCol->addWidget(dataRow);
        groupCol->addWidget(appsRow);
        if (platform.isAndroid()) {
            m_slotACard->hide();
            m_slotBCard->hide();
            secLbl->hide();
            m_rbBtn->setEnabled(false);
            groupCol->addWidget(m_repairRow);
        } else {
            m_repairRow->hide();
        }
        groupCol->addWidget(m_rbRow);
        col->addLayout(groupCol);

        m_logWrap = new Velqi::Surface(Velqi::Surface::Low, 10, colHost);
        m_logWrap->setBordered(true);
        m_logWrap->setFixedHeight(150);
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

        connect(m_checkBtn, &QAbstractButton::clicked, this, &UpdatesWindow::checkUpdates);
        connect(m_applyBtn, &QAbstractButton::clicked, this, &UpdatesWindow::applySystemUpdate);
        connect(m_cancelBtn, &QAbstractButton::clicked, this, [this]() {
            if (m_activeProc) m_activeProc->kill();
        });
        connect(m_apkBtn, &QAbstractButton::clicked, this, []() {
            Velqi::Platform::instance().openAndroidAppSettings(QStringLiteral("updates"));
        });
        connect(appsBtn, &QAbstractButton::clicked, this, &UpdatesWindow::upgradeApps);
        connect(m_repairBtn, &QAbstractButton::clicked, this, &UpdatesWindow::repairInstallation);
        connect(m_rbBtn, &QAbstractButton::clicked, this, &UpdatesWindow::rollbackSlot);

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
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p, android](int rc, QProcess::ExitStatus) {
            QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
            p->deleteLater();
            if (rc == 0 && !o.isEmpty()) {
                const QString ver = o.value(QStringLiteral("version")).toString(o.value(QStringLiteral("current_version")).toString());
                const QString ch = o.value(QStringLiteral("channel")).toString(QStringLiteral("stable"));
                m_activeSlot = o.value(QStringLiteral("active_slot")).toString(QStringLiteral("slot_a"));
                m_subline->setText(android
                    ? QStringLiteral("Version %1  ·  %2 channel  ·  Android Rootless Userspace").arg(ver, ch)
                    : QStringLiteral("Version %1  ·  Linux").arg(ver));
                if (android) {
                    const int snaps = o.value(QStringLiteral("snapshots")).toInt(0);
                    const bool hasRb = o.value(QStringLiteral("has_rollback")).toBool(snaps > 0);
                    const QString latest = o.value(QStringLiteral("latest_snapshot")).toString(QStringLiteral("none"));
                    m_rbBtn->setEnabled(hasRb);
                    m_rbRow->setSubtitle(hasRb
                        ? QStringLiteral("%1 verified snapshot(s) ready · Latest: %2").arg(snaps).arg(latest)
                        : QStringLiteral("Disabled — no snapshot yet. Created automatically before your first update."));
                }
                updateSlotVisuals();
            }
        });
        p->start(bin, {QStringLiteral("status-json")});
    }

    void setBusy(bool busy) {
        m_checkBtn->setEnabled(!busy);
        if (m_repairBtn) m_repairBtn->setEnabled(!busy);
        if (busy) {
            m_applyBtn->setEnabled(false);
            if (m_rbBtn) m_rbBtn->setEnabled(false);
            m_cancelBtn->show();
        } else {
            m_cancelBtn->hide();
        }
    }

    void runTool(const QString &bin, const QStringList &args, std::function<void(int, const QString &)> done = nullptr) {
        if (m_activeProc) return;
        setBusy(true);
        m_logWrap->show();
        m_log->appendPlainText(QStringLiteral("$ %1 %2").arg(bin, args.join(' ')));
        auto *proc = new QProcess(this);
        m_activeProc = proc;
        proc->setProcessChannelMode(QProcess::MergedChannels);
        auto *acc = new QString();
        connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, acc]() {
            QString chunk = QString::fromUtf8(proc->readAllStandardOutput());
            acc->append(chunk);
            for (const QString &line : chunk.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                if (line.startsWith(QLatin1String("PROGRESS:"))) {
                    const QStringList parts = line.split(QLatin1Char(':'));
                    if (parts.size() >= 3)
                        m_subline->setText(parts.mid(2).join(QLatin1Char(':')).trimmed());
                } else {
                    m_log->appendPlainText(line);
                }
            }
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc, acc, done](int code, QProcess::ExitStatus es) {
            m_activeProc = nullptr;
            setBusy(false);
            const QString out = *acc;
            delete acc;
            proc->deleteLater();
            if (es == QProcess::CrashExit) {
                m_headline->setText(QStringLiteral("Operation interrupted — retry, or run Verify & repair"));
                refreshStatus();
                return;
            }
            if (done) done(code, out);
        });
        proc->start(bin, args);
    }

    void checkUpdates() {
        m_apkBtn->hide();
        m_headline->setText(QStringLiteral("Checking for updates…"));
        const bool android = Velqi::Platform::instance().isAndroid();
        const QString bin = android ? QStringLiteral("velqi-android-update") : QStringLiteral("velqi-sysupdate");
        runTool(bin, {QStringLiteral("check")}, [this, android](int code, const QString &out) {
            QString avail, apkNote;
            for (const QString &line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                if (line.startsWith(QLatin1String("UPDATE_AVAILABLE="))) avail = line.mid(17).trimmed();
                else if (line.startsWith(QLatin1String("APK_UPDATE_AVAILABLE="))) apkNote = line.mid(21).trimmed();
            }
            if (code == 0 && !avail.isEmpty()) {
                m_headline->setText(android
                    ? QStringLiteral("Velqi Desktop %1 available").arg(avail)
                    : QStringLiteral("System update %1 available").arg(avail));
                m_applyBtn->setEnabled(true);
            } else if (code != 0) {
                m_headline->setText(QStringLiteral("Check failed · see details below"));
                m_applyBtn->setEnabled(false);
            } else {
                m_headline->setText(android ? QStringLiteral("Velqi Desktop is up to date") : QStringLiteral("Velqi OS is up to date"));
                m_applyBtn->setEnabled(false);
            }
            if (!apkNote.isEmpty() && Velqi::Platform::instance().isStandaloneApk()) {
                m_apkBtn->setText(QStringLiteral("Update Android App (%1)").arg(apkNote));
                m_apkBtn->show();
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
            else m_headline->setText(QStringLiteral("Update failed · see details below"));
            refreshStatus();
        });
    }

    void repairInstallation() {
        runTool(QStringLiteral("velqi-android-update"), {QStringLiteral("repair")}, [this](int code, const QString &out) {
            if (code == 0) {
                m_headline->setText(out.contains(QStringLiteral("REPAIRED_VERSION="))
                    ? QStringLiteral("Installation repaired — restart Velqi Desktop")
                    : QStringLiteral("Installation integrity verified"));
            } else {
                m_headline->setText(QStringLiteral("Verification / repair failed · see details below"));
            }
            refreshStatus();
        });
    }

    void upgradeApps() {
        runTool(QStringLiteral("velqi-pkg"), {QStringLiteral("upgrade")}, [this](int, const QString &) {
            refreshStatus();
        });
    }

    void rollbackSlot() {
        const bool android = Velqi::Platform::instance().isAndroid();
        if (QMessageBox::question(this, android ? QStringLiteral("Userspace Rollback") : QStringLiteral("System Recovery"),
                                  android ? QStringLiteral("Restore the previous verified Velqi Desktop snapshot? Personal files will be preserved.")
                                          : QStringLiteral("Switch default startup back to the previous system version?")) != QMessageBox::Yes)
            return;
        const QString bin = android ? QStringLiteral("velqi-android-update") : QStringLiteral("velqi-sysupdate");
        runTool(bin, {QStringLiteral("rollback")}, [this, android](int code, const QString &) {
            if (code == 0) m_headline->setText(android ? QStringLiteral("Snapshot restored — restart Velqi Desktop")
                                                       : QStringLiteral("Rollback prepared — restart to switch"));
            else m_headline->setText(QStringLiteral("Rollback failed · see details below"));
            refreshStatus();
        });
    }

    QString m_activeSlot = QStringLiteral("slot_a");
    QProcess *m_activeProc = nullptr;
    QLabel *m_headline = nullptr;
    QLabel *m_subline = nullptr;
    Velqi::Button *m_checkBtn = nullptr;
    Velqi::Button *m_applyBtn = nullptr;
    Velqi::Button *m_cancelBtn = nullptr;
    Velqi::Button *m_apkBtn = nullptr;
    Velqi::PreferenceRow *m_repairRow = nullptr;
    Velqi::Button *m_repairBtn = nullptr;
    Velqi::PreferenceRow *m_rbRow = nullptr;
    Velqi::Button *m_rbBtn = nullptr;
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
    UpdatesWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
