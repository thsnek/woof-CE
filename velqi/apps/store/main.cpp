#include "VelqiIcon.h"
#include "VelqiIpc.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QScrollArea>
#include <QVBoxLayout>

struct StorePkg {
    QString id;
    QString name;
    QString version;
    QString installedVersion;
    QString category;
    QString icon;
    QString description;
    QString arch;
    bool archCompatible = true;
    qint64 size = 0;
};

static QString fmtPkgSize(qint64 b) {
    if (b <= 0) return {};
    if (b < 1024 * 1024) return QStringLiteral("%1 KB").arg(b / 1024);
    return QStringLiteral("%1 MB").arg(b / (1024.0 * 1024.0), 0, 'f', 1);
}

class StoreWindow : public Velqi::Window {
    Q_OBJECT
public:
    StoreWindow()
        : Velqi::Window(QStringLiteral("Velqi Store"), QStringLiteral("store"), QSize(920, 620)) {
        m_search = new Velqi::SearchBar(QStringLiteral("Search applications & drivers..."), this);
        m_search->setFixedWidth(250);
        m_search->setFixedHeight(32);
        connect(m_search, &Velqi::SearchBar::textChanged, this, &StoreWindow::renderCatalog);

        m_updateAllBtn = new Velqi::Button(QStringLiteral("Update All"), Velqi::Button::Tonal, this);
        m_updateAllBtn->setMinimumHeight(30);
        m_updateAllBtn->hide();
        connect(m_updateAllBtn, &QAbstractButton::clicked, this, [this]() { runPkgCmd({QStringLiteral("upgrade")}); });

        auto *repoBtn = new Velqi::Button(QStringLiteral("Repositories"), Velqi::Button::Outlined, this);
        repoBtn->setMinimumHeight(30);
        connect(repoBtn, &QAbstractButton::clicked, this, &StoreWindow::openRepoDialog);

        auto *refreshBtn = new Velqi::Button(QStringLiteral("Refresh"), Velqi::Button::Tonal, this);
        refreshBtn->setIconName(QStringLiteral("refresh"), 14);
        refreshBtn->setMinimumHeight(30);
        connect(refreshBtn, &QAbstractButton::clicked, this, &StoreWindow::refreshCatalog);

        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(m_search);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(m_updateAllBtn);
        headerExtraLayout()->addWidget(repoBtn);
        headerExtraLayout()->addWidget(refreshBtn);

        auto *root = new QVBoxLayout(contentWidget());
        root->setContentsMargins(24, 14, 24, 14);
        root->setSpacing(12);

        // Header + Activity toggle
        auto *hdrRow = new QHBoxLayout();
        auto *hdrCol = new QVBoxLayout();
        hdrCol->setSpacing(2);
        auto *hTitle = new QLabel(QStringLiteral("Applications & Drivers"), contentWidget());
        hTitle->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        auto *hSub = new QLabel(QStringLiteral("Signed Velqi packages, alternative browsers, and optional hardware firmware packs"), contentWidget());
        hSub->setObjectName(QStringLiteral("storeMuted"));
        hdrCol->addWidget(hTitle);
        hdrCol->addWidget(hSub);
        hdrRow->addLayout(hdrCol, 1);

        auto *logBtn = new Velqi::Button(QStringLiteral("Activity Log"), Velqi::Button::Text, contentWidget());
        logBtn->setMinimumHeight(30);
        connect(logBtn, &QAbstractButton::clicked, this, [this]() {
            m_logWrap->setVisible(!m_logWrap->isVisible());
        });
        hdrRow->addWidget(logBtn, 0, Qt::AlignBottom);
        root->addLayout(hdrRow);

        // Live progress banner (shown during install/remove/update)
        m_progWrap = new Velqi::Surface(Velqi::Surface::High, 10, contentWidget());
        auto *pl = new QVBoxLayout(m_progWrap);
        pl->setContentsMargins(14, 10, 14, 10);
        pl->setSpacing(6);
        m_progLbl = new QLabel(QStringLiteral("Working..."), m_progWrap);
        m_progBar = new QProgressBar(m_progWrap);
        m_progBar->setRange(0, 100);
        m_progBar->setFixedHeight(6);
        m_progBar->setTextVisible(false);
        pl->addWidget(m_progLbl);
        pl->addWidget(m_progBar);
        m_progWrap->hide();
        root->addWidget(m_progWrap);

        // Category filter strip
        auto *catRow = new QHBoxLayout();
        catRow->setSpacing(6);
        const QStringList cats = {
            QStringLiteral("All"), QStringLiteral("Installed"), QStringLiteral("Internet"),
            QStringLiteral("Productivity"), QStringLiteral("Media"), QStringLiteral("Developer"),
            QStringLiteral("Drivers")
        };
        for (const QString &c : cats) {
            auto *ch = new Velqi::Chip(c, true, contentWidget());
            ch->setChecked(c == QStringLiteral("All"));
            connect(ch, &QAbstractButton::clicked, this, [this, c]() {
                m_category = c;
                for (auto *o : m_catChips) o->setChecked(o->text() == c);
                renderCatalog();
            });
            m_catChips.append(ch);
            catRow->addWidget(ch);
        }
        catRow->addStretch(1);
        root->addLayout(catRow);

        auto *scroll = new QScrollArea(contentWidget());
        scroll->setWidgetResizable(true);
        scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
        m_catalogHost = new QWidget(scroll);
        m_catalogHost->setStyleSheet(QStringLiteral("background: transparent;"));
        m_catalogLay = new QVBoxLayout(m_catalogHost);
        m_catalogLay->setContentsMargins(0, 2, 4, 8);
        m_catalogLay->setSpacing(12);
        m_catalogLay->setAlignment(Qt::AlignTop);
        scroll->setWidget(m_catalogHost);
        root->addWidget(scroll, 1);

        m_logWrap = new Velqi::Surface(Velqi::Surface::Low, 10, contentWidget());
        m_logWrap->setBordered(true);
        m_logWrap->setFixedHeight(115);
        auto *ll = new QVBoxLayout(m_logWrap);
        ll->setContentsMargins(10, 8, 10, 8);
        m_log = new QPlainTextEdit(m_logWrap);
        m_log->setReadOnly(true);
        m_log->setFrameShape(QFrame::NoFrame);
        m_log->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));
        m_log->setStyleSheet(QStringLiteral("background: transparent; border: none; font-size: 11px;"));
        ll->addWidget(m_log);
        m_logWrap->hide();
        root->addWidget(m_logWrap);

        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &StoreWindow::applyTheme);
        applyTheme();
        loadLocalCatalog();
    }

private:
    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        for (auto *l : findChildren<QLabel *>(QStringLiteral("storeMuted")))
            l->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
        renderCatalog();
    }

    void appendLog(const QString &text) {
        for (const QString &ln : text.split('\n', Qt::SkipEmptyParts)) {
            if (ln.startsWith(QLatin1String("PROGRESS:"))) {
                m_progBar->setValue(qBound(0, ln.section(':', 1, 1).toInt(), 100));
                m_progLbl->setText(ln.section(':', 2));
            }
            m_log->appendPlainText(ln);
        }
    }

    void openRepoDialog() {
        QProcess p;
        p.start(QStringLiteral("velqi-pkg"), {QStringLiteral("repo-get")});
        p.waitForFinished(3000);
        const QJsonObject obj = QJsonDocument::fromJson(p.readAllStandardOutput()).object();

        QDialog dlg(this);
        dlg.setWindowTitle(QStringLiteral("Repository Configuration"));
        dlg.setMinimumWidth(460);
        auto *lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(18, 16, 18, 16);
        lay->setSpacing(10);
        lay->addWidget(new QLabel(QStringLiteral("Velqi Package Repository Base URL:"), &dlg));
        auto *urlEdit = new QLineEdit(obj.value(QStringLiteral("repo_base_url")).toString(), &dlg);
        lay->addWidget(urlEdit);
        auto *verCb = new QCheckBox(QStringLiteral("Require Ed25519 cryptographic signature verification (recommended)"), &dlg);
        verCb->setChecked(obj.value(QStringLiteral("verify_signatures")).toBool(true));
        lay->addWidget(verCb);
        lay->addWidget(new QLabel(QStringLiteral("Detected host architecture: ") + obj.value(QStringLiteral("host_arch")).toString(), &dlg));

        auto *btns = new QHBoxLayout();
        auto *cancelBtn = new Velqi::Button(QStringLiteral("Cancel"), Velqi::Button::Outlined, &dlg);
        auto *saveBtn = new Velqi::Button(QStringLiteral("Save"), Velqi::Button::Filled, &dlg);
        btns->addStretch(1);
        btns->addWidget(cancelBtn);
        btns->addWidget(saveBtn);
        lay->addLayout(btns);
        connect(cancelBtn, &QAbstractButton::clicked, &dlg, &QDialog::reject);
        connect(saveBtn, &QAbstractButton::clicked, &dlg, &QDialog::accept);

        if (dlg.exec() == QDialog::Accepted && !urlEdit->text().trimmed().isEmpty()) {
            runPkgCmd({QStringLiteral("repo-set"), urlEdit->text().trimmed(), verCb->isChecked() ? QStringLiteral("1") : QStringLiteral("0")});
        }
    }

    void loadLocalCatalog() {
        auto *p = new QProcess(this);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p](int, QProcess::ExitStatus) {
            m_pkgs.clear();
            int pendingUpdates = 0;
            QJsonDocument doc = QJsonDocument::fromJson(p->readAllStandardOutput());
            if (doc.isArray()) {
                for (const QJsonValue &v : doc.array()) {
                    QJsonObject o = v.toObject();
                    StorePkg pkg;
                    pkg.id = o.value(QStringLiteral("id")).toString();
                    pkg.name = o.value(QStringLiteral("name")).toString(pkg.id);
                    pkg.version = o.value(QStringLiteral("version")).toString();
                    pkg.installedVersion = o.value(QStringLiteral("installed_version")).toString();
                    pkg.category = o.value(QStringLiteral("category")).toString(QStringLiteral("Utilities"));
                    pkg.icon = o.value(QStringLiteral("icon")).toString(QStringLiteral("store"));
                    pkg.description = o.value(QStringLiteral("description")).toString();
                    pkg.arch = o.value(QStringLiteral("arch")).toString(QStringLiteral("all"));
                    pkg.archCompatible = o.value(QStringLiteral("arch_compatible")).toBool(true);
                    pkg.size = qint64(o.value(QStringLiteral("size")).toDouble());
                    if (!pkg.installedVersion.isEmpty() && pkg.installedVersion != pkg.version)
                        ++pendingUpdates;
                    if (!pkg.id.isEmpty()) m_pkgs.append(pkg);
                }
            }
            m_updateAllBtn->setVisible(pendingUpdates > 0);
            if (pendingUpdates > 0) m_updateAllBtn->setText(QStringLiteral("Update All (%1)").arg(pendingUpdates));
            p->deleteLater();
            renderCatalog();
        });
        p->start(QStringLiteral("velqi-pkg"), {QStringLiteral("list-json")});
    }

    void runPkgCmd(const QStringList &args) {
        m_progWrap->show();
        m_progBar->setValue(10);
        m_progLbl->setText(QStringLiteral("Running velqi-pkg %1...").arg(args.join(' ')));
        m_logWrap->show();
        appendLog(QStringLiteral("$ velqi-pkg ") + args.join(' '));
        auto *proc = new QProcess(this);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
            appendLog(QString::fromUtf8(proc->readAllStandardOutput()));
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc](int code, QProcess::ExitStatus) {
            if (code == 0) {
                m_progBar->setValue(100);
                m_progLbl->setText(QStringLiteral("Operation completed successfully."));
            } else {
                m_progLbl->setText(QStringLiteral("Operation failed (exit code %1) — check Activity Log below.").arg(code));
            }
            proc->deleteLater();
            Velqi::Ipc::notifyAppsChanged();
            loadLocalCatalog();
        });
        proc->start(QStringLiteral("velqi-pkg"), args);
    }

    void refreshCatalog() { runPkgCmd({QStringLiteral("update")}); }

    void renderCatalog() {
        while (QLayoutItem *it = m_catalogLay->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        const auto &p = Velqi::Theme::instance().palette();
        const QString q = m_search->text().trimmed();

        auto *gridHost = new QWidget(m_catalogHost);
        gridHost->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *grid = new QGridLayout(gridHost);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(12);

        int col = 0, row = 0, shown = 0;
        for (const auto &pkg : m_pkgs) {
            if (m_category == QStringLiteral("Installed") && pkg.installedVersion.isEmpty()) continue;
            if (m_category != QStringLiteral("All") && m_category != QStringLiteral("Installed")
                && pkg.category.compare(m_category, Qt::CaseInsensitive) != 0) continue;
            if (!q.isEmpty() && !pkg.name.contains(q, Qt::CaseInsensitive)
                && !pkg.description.contains(q, Qt::CaseInsensitive)) continue;

            auto *card = new Velqi::Surface(Velqi::Surface::Low, 12, gridHost);
            card->setBordered(true);
            auto *cl = new QHBoxLayout(card);
            cl->setContentsMargins(16, 14, 16, 14);
            cl->setSpacing(14);

            auto *ic = new QLabel(card);
            ic->setFixedSize(44, 44);
            ic->setPixmap(Velqi::Icon::appPixmap(pkg.icon, 44));
            cl->addWidget(ic, 0, Qt::AlignTop);

            auto *info = new QVBoxLayout();
            info->setSpacing(4);
            auto *nmRow = new QHBoxLayout();
            auto *nm = new QLabel(pkg.name, card);
            nm->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
            auto *archBadge = new Velqi::StatusBadge(
                pkg.archCompatible ? pkg.arch : QStringLiteral("Unsupported (%1)").arg(pkg.arch),
                pkg.archCompatible ? Velqi::StatusBadge::Neutral : Velqi::StatusBadge::Warning, card);
            nmRow->addWidget(nm);
            nmRow->addStretch(1);
            nmRow->addWidget(archBadge);

            const QString szStr = fmtPkgSize(pkg.size);
            QString metaTxt = QStringLiteral("v%1  ·  %2").arg(pkg.version, pkg.category);
            if (!szStr.isEmpty()) metaTxt += QStringLiteral("  ·  ") + szStr;
            auto *meta = new QLabel(metaTxt, card);
            meta->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; background: transparent;").arg(p.onSurfaceVariant.name()));
            auto *desc = new QLabel(pkg.description, card);
            desc->setWordWrap(true);
            desc->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));

            auto *actions = new QHBoxLayout();
            actions->setSpacing(8);
            QString id = pkg.id;
            if (pkg.installedVersion.isEmpty()) {
                auto *inst = new Velqi::Button(pkg.archCompatible ? QStringLiteral("Install") : QStringLiteral("Incompatible"),
                                               Velqi::Button::Filled, card);
                inst->setMinimumHeight(30);
                inst->setEnabled(pkg.archCompatible);
                connect(inst, &QAbstractButton::clicked, this, [this, id]() { runPkgCmd({QStringLiteral("install"), id}); });
                actions->addWidget(inst);
            } else {
                if (pkg.installedVersion != pkg.version) {
                    auto *upd = new Velqi::Button(QStringLiteral("Update"), Velqi::Button::Filled, card);
                    upd->setMinimumHeight(30);
                    connect(upd, &QAbstractButton::clicked, this, [this, id]() { runPkgCmd({QStringLiteral("install"), id}); });
                    actions->addWidget(upd);
                }
                auto *rem = new Velqi::Button(QStringLiteral("Remove"), Velqi::Button::Tonal, card);
                rem->setMinimumHeight(30);
                connect(rem, &QAbstractButton::clicked, this, [this, id]() { runPkgCmd({QStringLiteral("remove"), id}); });
                actions->addWidget(rem);
            }
            actions->addStretch(1);

            info->addLayout(nmRow);
            info->addWidget(meta);
            info->addWidget(desc);
            info->addSpacing(4);
            info->addLayout(actions);
            cl->addLayout(info, 1);

            grid->addWidget(card, row, col);
            ++shown;
            if (++col >= 2) { col = 0; ++row; }
        }

        if (shown == 0) {
            auto *empty = new QLabel(QStringLiteral("No matching packages found. Click Refresh to fetch the latest catalog."), gridHost);
            empty->setAlignment(Qt::AlignCenter);
            empty->setStyleSheet(QStringLiteral("color: %1; padding: 36px; background: transparent;").arg(p.onSurfaceVariant.name()));
            grid->addWidget(empty, 0, 0, 1, 2);
        }
        m_catalogLay->addWidget(gridHost);
    }

    Velqi::SearchBar *m_search = nullptr;
    Velqi::Button *m_updateAllBtn = nullptr;
    Velqi::Surface *m_progWrap = nullptr;
    QLabel *m_progLbl = nullptr;
    QProgressBar *m_progBar = nullptr;
    QList<Velqi::Chip *> m_catChips;
    QWidget *m_catalogHost = nullptr;
    QVBoxLayout *m_catalogLay = nullptr;
    Velqi::Surface *m_logWrap = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QString m_category = QStringLiteral("All");
    QList<StorePkg> m_pkgs;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-store"));
    Velqi::Theme::instance().applyToApplication();
    StoreWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
