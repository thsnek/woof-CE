#include "VelqiIcon.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QRadioButton>
#include <QStackedWidget>
#include <QVBoxLayout>

static QString formatSize(quint64 b) {
    const char *u[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double v = static_cast<double>(b);
    int i = 0;
    while (v >= 1024.0 && i < 4) { v /= 1024.0; ++i; }
    return QStringLiteral("%1 %2").arg(QString::number(v, 'f', i >= 2 ? 1 : 0), QLatin1String(u[i]));
}

class InstallerWindow : public Velqi::Window {
    Q_OBJECT
public:
    InstallerWindow()
        : Velqi::Window(QStringLiteral("Install Velqi OS 0.2.1"), QStringLiteral("installer"), QSize(820, 590)) {
        auto *root = new QVBoxLayout(contentWidget());
        root->setContentsMargins(24, 16, 24, 18);
        root->setSpacing(12);

        auto *top = new QHBoxLayout();
        m_stepLbl = new QLabel(contentWidget());
        m_stepLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelLarge));
        m_stepBar = new QProgressBar(contentWidget());
        m_stepBar->setRange(1, 5);
        m_stepBar->setTextVisible(false);
        m_stepBar->setFixedHeight(6);
        top->addWidget(m_stepLbl);
        top->addSpacing(12);
        top->addWidget(m_stepBar, 1);
        root->addLayout(top);

        m_stack = new QStackedWidget(contentWidget());
        root->addWidget(m_stack, 1);

        buildPage1Checks();
        buildPage2Disks();
        buildPage3UserReview();
        buildPage4Progress();
        buildPage5Done();

        auto *nav = new QHBoxLayout();
        m_backBtn = new Velqi::Button(QStringLiteral("Back"), Velqi::Button::Outlined, contentWidget());
        m_nextBtn = new Velqi::Button(QStringLiteral("Continue"), Velqi::Button::Filled, contentWidget());
        nav->addWidget(m_backBtn);
        nav->addStretch(1);
        nav->addWidget(m_nextBtn);
        root->addLayout(nav);

        connect(m_backBtn, &QAbstractButton::clicked, this, [this]() { goTo(m_stack->currentIndex() - 1); });
        connect(m_nextBtn, &QAbstractButton::clicked, this, &InstallerWindow::onNext);

        probeSystem();
        goTo(0);
    }

private:
    void buildPage1Checks() {
        auto *w = new QWidget(m_stack);
        auto *l = new QVBoxLayout(w);
        l->setSpacing(12);

        auto *hdr = new QHBoxLayout();
        auto *ic = new QLabel(w);
        ic->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("velqi"), 44));
        auto *col = new QVBoxLayout();
        auto *t = new QLabel(QStringLiteral("Install Velqi OS 0.2.1 to Disk"), w);
        t->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        auto *s = new QLabel(QStringLiteral("Creates an immutable A/B system partition with persistent personal storage and hybrid BIOS + UEFI GRUB2 boot."), w);
        s->setWordWrap(true);
        col->addWidget(t);
        col->addWidget(s);
        hdr->addWidget(ic);
        hdr->addSpacing(10);
        hdr->addLayout(col, 1);
        l->addLayout(hdr);

        m_checksCard = new Velqi::Surface(Velqi::Surface::Default, 10, w);
        m_checksLay = new QVBoxLayout(m_checksCard);
        m_checksLay->setContentsMargins(16, 14, 16, 14);
        m_checksLay->setSpacing(8);
        l->addWidget(m_checksCard);

        auto *refBtn = new Velqi::Button(QStringLiteral("Re-check Hardware"), Velqi::Button::Outlined, w);
        connect(refBtn, &QAbstractButton::clicked, this, &InstallerWindow::probeSystem);
        l->addWidget(refBtn, 0, Qt::AlignLeft);
        l->addStretch(1);
        m_stack->addWidget(w);
    }

    void buildPage2Disks() {
        auto *w = new QWidget(m_stack);
        auto *l = new QVBoxLayout(w);
        l->setSpacing(10);

        auto *t = new QLabel(QStringLiteral("Storage & Partitioning"), w);
        t->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
        l->addWidget(t);

        m_modeGuided = new QRadioButton(QStringLiteral("Guided — Erase entire disk and install Velqi OS (Hybrid GPT BIOS + UEFI + A/B slots)"), w);
        m_modeExisting = new QRadioButton(QStringLiteral("Existing Partitions — Install into pre-existing System & Data partitions"), w);
        m_modeGuided->setChecked(true);
        l->addWidget(m_modeGuided);
        l->addWidget(m_modeExisting);

        // Guided target disk combo
        auto *diskRow = new QHBoxLayout();
        diskRow->addWidget(new QLabel(QStringLiteral("Target disk:"), w));
        m_diskCombo = new QComboBox(w);
        auto *partMgrBtn = new Velqi::Button(QStringLiteral("Manual Partition Tool..."), Velqi::Button::Outlined, w);
        diskRow->addWidget(m_diskCombo, 1);
        diskRow->addWidget(partMgrBtn);
        l->addLayout(diskRow);

        // Existing partition pickers
        m_existingBox = new Velqi::Surface(Velqi::Surface::Default, 10, w);
        auto *el = new QVBoxLayout(m_existingBox);
        el->setContentsMargins(14, 12, 14, 12);
        el->setSpacing(8);
        auto *r1 = new QHBoxLayout();
        r1->addWidget(new QLabel(QStringLiteral("System partition (VELQI_SYS, >= 2.5 GiB):"), m_existingBox));
        m_sysPartCombo = new QComboBox(m_existingBox);
        r1->addWidget(m_sysPartCombo, 1);
        auto *r2 = new QHBoxLayout();
        r2->addWidget(new QLabel(QStringLiteral("Data partition (VELQI_DATA, persistent):"), m_existingBox));
        m_dataPartCombo = new QComboBox(m_existingBox);
        r2->addWidget(m_dataPartCombo, 1);
        auto *r3 = new QHBoxLayout();
        r3->addWidget(new QLabel(QStringLiteral("EFI partition (optional, FAT32 for UEFI):"), m_existingBox));
        m_espPartCombo = new QComboBox(m_existingBox);
        r3->addWidget(m_espPartCombo, 1);
        el->addLayout(r1);
        el->addLayout(r2);
        el->addLayout(r3);
        m_existingBox->setVisible(false);
        l->addWidget(m_existingBox);

        connect(m_modeGuided, &QRadioButton::toggled, w, [this](bool g) {
            m_existingBox->setVisible(!g);
        });

        // Live partition layout view
        m_partList = new QListWidget(w);
        l->addWidget(m_partList, 1);

        // Manual parted helper dialog (create/delete/format partitions cleanly)
        connect(partMgrBtn, &QAbstractButton::clicked, this, [this]() {
            const QString disk = m_diskCombo->currentData().toString();
            if (disk.isEmpty()) return;
            const QStringList acts = {
                QStringLiteral("Create GPT partition table (wipes disk)"),
                QStringLiteral("Create ext4 partition (specify MiB range)"),
                QStringLiteral("Create FAT32 EFI partition (1MiB to 129MiB)"),
                QStringLiteral("Delete partition by number")
            };
            bool ok = false;
            const QString choice = QInputDialog::getItem(this, QStringLiteral("Manual Partitioning — ") + disk,
                                                         QStringLiteral("Partition action:"), acts, 0, false, &ok);
            if (!ok) return;
            if (choice.startsWith(QLatin1String("Create GPT"))) {
                if (!Velqi::ConfirmDialog::ask(this, QStringLiteral("Create GPT Table"),
                                               QStringLiteral("Erase partition table on %1 and create a new GPT label?").arg(disk),
                                               QStringLiteral("Create GPT"), true)) return;
                QProcess::execute(QStringLiteral("parted"), {QStringLiteral("-s"), disk, QStringLiteral("mklabel"), QStringLiteral("gpt")});
            } else if (choice.startsWith(QLatin1String("Create ext4"))) {
                const QString start = QInputDialog::getText(this, QStringLiteral("Start"), QStringLiteral("Start (e.g. 129MiB):"), QLineEdit::Normal, QStringLiteral("129MiB"), &ok);
                if (!ok) return;
                const QString end = QInputDialog::getText(this, QStringLiteral("End"), QStringLiteral("End (e.g. 2048MiB or 100%):"), QLineEdit::Normal, QStringLiteral("2048MiB"), &ok);
                if (!ok) return;
                QProcess::execute(QStringLiteral("parted"), {QStringLiteral("-s"), disk, QStringLiteral("mkpart"), QStringLiteral("primary"), QStringLiteral("ext4"), start, end});
            } else if (choice.startsWith(QLatin1String("Create FAT32"))) {
                QProcess::execute(QStringLiteral("parted"), {QStringLiteral("-s"), disk, QStringLiteral("mkpart"), QStringLiteral("ESP"), QStringLiteral("fat32"), QStringLiteral("1MiB"), QStringLiteral("129MiB")});
                QProcess::execute(QStringLiteral("parted"), {QStringLiteral("-s"), disk, QStringLiteral("set"), QStringLiteral("1"), QStringLiteral("esp"), QStringLiteral("on")});
            } else if (choice.startsWith(QLatin1String("Delete"))) {
                const int num = QInputDialog::getInt(this, QStringLiteral("Delete Partition"), QStringLiteral("Partition number:"), 1, 1, 16, 1, &ok);
                if (!ok) return;
                if (!Velqi::ConfirmDialog::ask(this, QStringLiteral("Delete Partition"),
                                               QStringLiteral("Delete partition %1 on %2?").arg(num).arg(disk),
                                               QStringLiteral("Delete"), true)) return;
                QProcess::execute(QStringLiteral("parted"), {QStringLiteral("-s"), disk, QStringLiteral("rm"), QString::number(num)});
            }
            QProcess::execute(QStringLiteral("partprobe"), {disk});
            probeSystem();
        });

        m_stack->addWidget(w);
    }

    void buildPage3UserReview() {
        auto *w = new QWidget(m_stack);
        auto *l = new QVBoxLayout(w);
        l->setSpacing(10);

        auto *t = new QLabel(QStringLiteral("Account & Installation Confirmation"), w);
        t->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
        l->addWidget(t);

        m_userEdit = new QLineEdit(w);
        m_userEdit->setPlaceholderText(QStringLiteral("Username (optional — can also be created during first-time setup)"));
        m_passEdit = new QLineEdit(w);
        m_passEdit->setEchoMode(QLineEdit::Password);
        m_passEdit->setPlaceholderText(QStringLiteral("Password (optional)"));
        m_hostEdit = new QLineEdit(QStringLiteral("velqi"), w);

        l->addWidget(new QLabel(QStringLiteral("Hostname"), w));
        l->addWidget(m_hostEdit);
        l->addWidget(new QLabel(QStringLiteral("Initial user account (optional)"), w));
        l->addWidget(m_userEdit);
        l->addWidget(m_passEdit);

        m_summaryBox = new QPlainTextEdit(w);
        m_summaryBox->setReadOnly(true);
        m_summaryBox->setMaximumHeight(135);
        m_summaryBox->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));
        l->addWidget(m_summaryBox);

        m_confirmCheck = new QCheckBox(QStringLiteral("I understand that the selected disk/partitions listed above will be formatted and existing data on them erased."), w);
        l->addWidget(m_confirmCheck);
        l->addStretch(1);
        m_stack->addWidget(w);
    }

    void buildPage4Progress() {
        auto *w = new QWidget(m_stack);
        auto *l = new QVBoxLayout(w);
        l->setSpacing(10);

        auto *t = new QLabel(QStringLiteral("Installing Velqi OS..."), w);
        t->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
        m_instStatus = new QLabel(QStringLiteral("Preparing installation..."), w);
        m_instBar = new QProgressBar(w);
        m_instBar->setRange(0, 100);
        m_instBar->setValue(0);
        m_instLog = new QPlainTextEdit(w);
        m_instLog->setReadOnly(true);
        m_instLog->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));

        l->addWidget(t);
        l->addWidget(m_instStatus);
        l->addWidget(m_instBar);
        l->addWidget(m_instLog, 1);
        m_stack->addWidget(w);
    }

    void buildPage5Done() {
        auto *w = new QWidget(m_stack);
        auto *l = new QVBoxLayout(w);
        l->setAlignment(Qt::AlignCenter);
        l->setSpacing(14);
        m_doneTitle = new QLabel(QStringLiteral("Velqi OS Installed Successfully"), w);
        m_doneTitle->setAlignment(Qt::AlignCenter);
        m_doneTitle->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        m_doneSub = new QLabel(QStringLiteral("Remove installation media and reboot to launch your installed Velqi OS with first-time setup."), w);
        m_doneSub->setAlignment(Qt::AlignCenter);
        m_doneSub->setWordWrap(true);
        auto *btns = new QHBoxLayout();
        auto *rebootBtn = new Velqi::Button(QStringLiteral("Reboot Now"), Velqi::Button::Filled, w);
        auto *closeBtn = new Velqi::Button(QStringLiteral("Continue Live Session"), Velqi::Button::Outlined, w);
        connect(rebootBtn, &QAbstractButton::clicked, w, []() {
            Velqi::PowerMenuDialog::executeAction(Velqi::PowerMenuDialog::Reboot);
        });
        connect(closeBtn, &QAbstractButton::clicked, this, &QWidget::close);
        btns->addStretch(1);
        btns->addWidget(closeBtn);
        btns->addWidget(rebootBtn);
        btns->addStretch(1);
        l->addStretch(1);
        l->addWidget(m_doneTitle);
        l->addWidget(m_doneSub);
        l->addLayout(btns);
        l->addStretch(2);
        m_stack->addWidget(w);
    }

    void probeSystem() {
        QProcess p;
        p.start(QStringLiteral("velqi-install-backend"), {QStringLiteral("--probe")});
        p.waitForFinished(5000);
        const QJsonObject obj = QJsonDocument::fromJson(p.readAllStandardOutput()).object();
        m_firmware = obj.value(QStringLiteral("firmware")).toString(QStringLiteral("Unavailable"));
        m_ramMb = obj.value(QStringLiteral("ram_mb")).toInt();
        m_sourceDir = obj.value(QStringLiteral("source_dir")).toString();
        m_arch = obj.value(QStringLiteral("arch")).toString();

        while (QLayoutItem *it = m_checksLay->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        auto addChk = [this](const QString &k, const QString &v, bool ok) {
            auto *row = new QHBoxLayout();
            auto *lbl = new QLabel(QStringLiteral("%1: %2").arg(k, v), m_checksCard);
            auto *badge = new Velqi::StatusBadge(ok ? QStringLiteral("Ready") : QStringLiteral("Warning"),
                                                 ok ? Velqi::StatusBadge::Positive : Velqi::StatusBadge::Warning, m_checksCard);
            row->addWidget(lbl, 1);
            row->addWidget(badge);
            auto *wrap = new QWidget(m_checksCard);
            wrap->setLayout(row);
            m_checksLay->addWidget(wrap);
        };

        m_diskCombo->clear();
        m_sysPartCombo->clear();
        m_dataPartCombo->clear();
        m_espPartCombo->clear();
        m_espPartCombo->addItem(QStringLiteral("None (Legacy BIOS only)"), QString());
        m_partList->clear();

        int diskCount = 0;
        const QJsonArray devs = obj.value(QStringLiteral("lsblk")).toObject().value(QStringLiteral("blockdevices")).toArray();
        for (const QJsonValue &dv : devs) {
            const QJsonObject d = dv.toObject();
            const QString name = d.value(QStringLiteral("name")).toString();
            const QString type = d.value(QStringLiteral("type")).toString();
            if (type != QLatin1String("disk") || name.startsWith(QLatin1String("loop")) || name.startsWith(QLatin1String("zram")))
                continue;
            const quint64 sz = static_cast<quint64>(d.value(QStringLiteral("size")).toDouble());
            if (sz < 3ULL * 1024ULL * 1024ULL * 1024ULL) continue;
            ++diskCount;
            const QString devPath = QStringLiteral("/dev/") + name;
            const QString label = QStringLiteral("%1  (%2%3)").arg(devPath, formatSize(sz),
                d.value(QStringLiteral("model")).toString().trimmed().isEmpty() ? QString() : QStringLiteral(" — ") + d.value(QStringLiteral("model")).toString().trimmed());
            m_diskCombo->addItem(label, devPath);
            m_partList->addItem(QStringLiteral("DISK: ") + label);

            for (const QJsonValue &pv : d.value(QStringLiteral("children")).toArray()) {
                const QJsonObject part = pv.toObject();
                const QString pn = QStringLiteral("/dev/") + part.value(QStringLiteral("name")).toString();
                const quint64 psz = static_cast<quint64>(part.value(QStringLiteral("size")).toDouble());
                const QString pfs = part.value(QStringLiteral("fstype")).toString();
                const QString plbl = QStringLiteral("%1 (%2, %3)").arg(pn, formatSize(psz), pfs.isEmpty() ? QStringLiteral("unformatted") : pfs);
                m_partList->addItem(QStringLiteral("   └─ ") + plbl);
                m_sysPartCombo->addItem(plbl, pn);
                m_dataPartCombo->addItem(plbl, pn);
                if (pfs.contains(QLatin1String("fat"), Qt::CaseInsensitive) || pfs == QLatin1String("vfat"))
                    m_espPartCombo->addItem(plbl, pn);
            }
        }

        addChk(QStringLiteral("System Memory"), QStringLiteral("%1 MiB (minimum 256 MiB)").arg(m_ramMb), m_ramMb >= 240);
        addChk(QStringLiteral("Architecture & Firmware"), QStringLiteral("%1 · %2").arg(m_arch, m_firmware.toUpper()), true);
        addChk(QStringLiteral("Detected Target Disks"), QStringLiteral("%1 disk(s) of at least 3 GiB").arg(diskCount), diskCount > 0);
        addChk(QStringLiteral("Installation Source"), m_sourceDir.isEmpty() ? QStringLiteral("Live media not mounted") : m_sourceDir, !m_sourceDir.isEmpty());
    }

    void updateSummary() {
        QString s;
        s += QStringLiteral("Firmware mode: %1 (hybrid BIOS + UEFI GRUB2 will be installed)\n").arg(m_firmware.toUpper());
        s += QStringLiteral("Live source:   %1\n").arg(m_sourceDir.isEmpty() ? QStringLiteral("(auto-detect)") : m_sourceDir);
        if (m_modeGuided->isChecked()) {
            s += QStringLiteral("Mode:          GUIDED ERASE ENTIRE DISK\n");
            s += QStringLiteral("Target disk:   %1\n").arg(m_diskCombo->currentData().toString());
            s += QStringLiteral("Layout:        2 MiB BIOS-GRUB + 128 MiB ESP (FAT32) + 2.5 GiB VELQI_SYS (A/B) + VELQI_DATA (ext4)\n");
        } else {
            s += QStringLiteral("Mode:          EXISTING PARTITIONS\n");
            s += QStringLiteral("System part:   %1 (formatted ext4 as VELQI_SYS)\n").arg(m_sysPartCombo->currentData().toString());
            s += QStringLiteral("Data part:     %1 (formatted ext4 as VELQI_DATA)\n").arg(m_dataPartCombo->currentData().toString());
            s += QStringLiteral("EFI part:      %1\n").arg(m_espPartCombo->currentData().toString());
        }
        s += QStringLiteral("Hostname:      %1\n").arg(m_hostEdit->text().trimmed());
        m_summaryBox->setPlainText(s);
    }

    void startInstall() {
        goTo(3);
        m_backBtn->setEnabled(false);
        m_nextBtn->setEnabled(false);
        m_instLog->clear();
        m_instBar->setValue(2);

        QStringList args = {QStringLiteral("--install"), QStringLiteral("--confirm-erase"),
                            QStringLiteral("--hostname"), m_hostEdit->text().trimmed()};
        if (!m_sourceDir.isEmpty()) args << QStringLiteral("--source") << m_sourceDir;
        if (!m_userEdit->text().trimmed().isEmpty()) {
            args << QStringLiteral("--username") << m_userEdit->text().trimmed();
            if (!m_passEdit->text().isEmpty()) args << QStringLiteral("--password") << m_passEdit->text();
        }
        if (m_modeGuided->isChecked()) {
            args << QStringLiteral("--mode") << QStringLiteral("guided")
                 << QStringLiteral("--disk") << m_diskCombo->currentData().toString();
        } else {
            args << QStringLiteral("--mode") << QStringLiteral("existing")
                 << QStringLiteral("--sys-part") << m_sysPartCombo->currentData().toString()
                 << QStringLiteral("--data-part") << m_dataPartCombo->currentData().toString();
            if (!m_espPartCombo->currentData().toString().isEmpty())
                args << QStringLiteral("--esp-part") << m_espPartCombo->currentData().toString();
        }

        auto *proc = new QProcess(this);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
            const QString chunk = QString::fromUtf8(proc->readAllStandardOutput());
            for (const QString &ln : chunk.split('\n', Qt::SkipEmptyParts)) {
                if (ln.startsWith(QLatin1String("PROGRESS:"))) {
                    const int pct = ln.section(':', 1, 1).toInt();
                    const QString msg = ln.section(':', 2);
                    m_instBar->setValue(qBound(0, pct, 100));
                    m_instStatus->setText(msg);
                }
                m_instLog->appendPlainText(ln);
            }
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc](int code, QProcess::ExitStatus) {
            proc->deleteLater();
            if (code == 0) {
                m_instBar->setValue(100);
                goTo(4);
            } else {
                m_instStatus->setText(QStringLiteral("Installation failed (exit code %1). Review log above.").arg(code));
                m_backBtn->setEnabled(true);
            }
        });
        proc->start(QStringLiteral("velqi-install-backend"), args);
    }

    void goTo(int idx) {
        idx = qBound(0, idx, m_stack->count() - 1);
        m_stack->setCurrentIndex(idx);
        m_stepBar->setValue(idx + 1);
        m_stepLbl->setText(QStringLiteral("Step %1 of %2").arg(idx + 1).arg(m_stack->count()));
        m_backBtn->setVisible(idx > 0 && idx < 4);
        m_nextBtn->setVisible(idx < 3);
        if (idx == 2) {
            updateSummary();
            m_nextBtn->setText(QStringLiteral("Install Velqi OS"));
        } else {
            m_nextBtn->setText(QStringLiteral("Continue"));
        }
    }

    void onNext() {
        const int cur = m_stack->currentIndex();
        if (cur == 2) {
            if (!m_confirmCheck->isChecked()) {
                m_summaryBox->appendPlainText(QStringLiteral("\nPlease check the confirmation box before starting installation."));
                return;
            }
            const QString target = m_modeGuided->isChecked() ? m_diskCombo->currentData().toString()
                                                             : (m_sysPartCombo->currentData().toString() + QStringLiteral(" & ") + m_dataPartCombo->currentData().toString());
            if (!Velqi::ConfirmDialog::ask(this, QStringLiteral("Confirm Disk Write"),
                                           QStringLiteral("Proceed with formatting %1 and installing Velqi OS 0.2.1?").arg(target),
                                           QStringLiteral("Format & Install"), true)) {
                return;
            }
            startInstall();
            return;
        }
        goTo(cur + 1);
    }

    QStackedWidget *m_stack = nullptr;
    QLabel *m_stepLbl = nullptr;
    QProgressBar *m_stepBar = nullptr;
    Velqi::Button *m_backBtn = nullptr;
    Velqi::Button *m_nextBtn = nullptr;

    Velqi::Surface *m_checksCard = nullptr;
    QVBoxLayout *m_checksLay = nullptr;
    QRadioButton *m_modeGuided = nullptr;
    QRadioButton *m_modeExisting = nullptr;
    QComboBox *m_diskCombo = nullptr;
    Velqi::Surface *m_existingBox = nullptr;
    QComboBox *m_sysPartCombo = nullptr;
    QComboBox *m_dataPartCombo = nullptr;
    QComboBox *m_espPartCombo = nullptr;
    QListWidget *m_partList = nullptr;
    QLineEdit *m_userEdit = nullptr;
    QLineEdit *m_passEdit = nullptr;
    QLineEdit *m_hostEdit = nullptr;
    QPlainTextEdit *m_summaryBox = nullptr;
    QCheckBox *m_confirmCheck = nullptr;
    QLabel *m_instStatus = nullptr;
    QProgressBar *m_instBar = nullptr;
    QPlainTextEdit *m_instLog = nullptr;
    QLabel *m_doneTitle = nullptr;
    QLabel *m_doneSub = nullptr;

    QString m_firmware;
    QString m_sourceDir;
    QString m_arch;
    int m_ramMb = 0;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-installer"));
    Velqi::Theme::instance().applyToApplication();
    InstallerWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
