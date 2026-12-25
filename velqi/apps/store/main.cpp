#include "VelqiIcon.h"
#include "VelqiIpc.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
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
        : Velqi::Window(QStringLiteral("Store"), QStringLiteral("store"), QSize(900, 600)) {
        m_search = new Velqi::SearchBar(QStringLiteral("Search applications..."), this);
        m_search->setFixedWidth(250);
        m_search->setFixedHeight(32);
        connect(m_search, &Velqi::SearchBar::textChanged, this, &StoreWindow::renderCatalog);

        auto *refreshBtn = new Velqi::Button(QStringLiteral("Refresh"), Velqi::Button::Tonal, this);
        refreshBtn->setIconName(QStringLiteral("refresh"), 14);
        refreshBtn->setMinimumHeight(30);
        connect(refreshBtn, &QAbstractButton::clicked, this, &StoreWindow::refreshCatalog);

        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(m_search);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(refreshBtn);

        auto *root = new QVBoxLayout(contentWidget());
        root->setContentsMargins(24, 16, 24, 16);
        root->setSpacing(14);

        // Clean Editorial Header + Category Filter Strip
        auto *hdrRow = new QHBoxLayout();
        auto *hdrCol = new QVBoxLayout();
        hdrCol->setSpacing(2);
        auto *hTitle = new QLabel(QStringLiteral("Applications"), contentWidget());
        hTitle->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        auto *hSub = new QLabel(QStringLiteral("Verified packages built for Velqi OS"), contentWidget());
        hSub->setObjectName(QStringLiteral("storeMuted"));
        hdrCol->addWidget(hTitle);
        hdrCol->addWidget(hSub);
        hdrRow->addLayout(hdrCol, 1);

        auto *logBtn = new Velqi::Button(QStringLiteral("Activity"), Velqi::Button::Text, contentWidget());
        logBtn->setMinimumHeight(30);
        connect(logBtn, &QAbstractButton::clicked, this, [this]() {
            m_logWrap->setVisible(!m_logWrap->isVisible());
        });
        hdrRow->addWidget(logBtn, 0, Qt::AlignBottom);
        root->addLayout(hdrRow);

        auto *catRow = new QHBoxLayout();
        catRow->setSpacing(6);
        const QStringList cats = {
            QStringLiteral("All"), QStringLiteral("Installed"), QStringLiteral("Internet"),
            QStringLiteral("Productivity"), QStringLiteral("Media"), QStringLiteral("Developer")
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
        m_logWrap->setFixedHeight(110);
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
        m_log->appendPlainText(text.trimmed());
    }

    void loadLocalCatalog() {
        auto *p = new QProcess(this);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p](int, QProcess::ExitStatus) {
            m_pkgs.clear();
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
                    pkg.size = qint64(o.value(QStringLiteral("size")).toDouble());
                    if (!pkg.id.isEmpty()) m_pkgs.append(pkg);
                }
            }
            p->deleteLater();
            renderCatalog();
        });
        p->start(QStringLiteral("velqi-pkg"), {QStringLiteral("list-json")});
    }

    void runPkgCmd(const QStringList &args) {
        m_logWrap->show();
        appendLog(QStringLiteral("$ velqi-pkg ") + args.join(' '));
        auto *proc = new QProcess(this);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
            appendLog(QString::fromUtf8(proc->readAllStandardOutput()));
        });
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc](int code, QProcess::ExitStatus) {
            appendLog(code == 0 ? QStringLiteral("Completed.") : QStringLiteral("Finished with exit code %1.").arg(code));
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
            auto *nm = new QLabel(pkg.name, card);
            nm->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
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
                auto *inst = new Velqi::Button(QStringLiteral("Install"), Velqi::Button::Filled, card);
                inst->setMinimumHeight(30);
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

            info->addWidget(nm);
            info->addWidget(meta);
            info->addWidget(desc);
            info->addSpacing(4);
            info->addLayout(actions);
            cl->addLayout(info, 1);

            grid->addWidget(card, row, col);
            if (++col >= 2) { col = 0; ++row; }
            ++shown;
        }

        if (shown == 0) {
            auto *empty = new QLabel(QStringLiteral("No matching applications found."), m_catalogHost);
            empty->setAlignment(Qt::AlignCenter);
            empty->setStyleSheet(QStringLiteral("color: %1; padding: 42px; background: transparent;").arg(p.onSurfaceVariant.name()));
            m_catalogLay->addWidget(empty);
            gridHost->deleteLater();
        } else {
            m_catalogLay->addWidget(gridHost);
        }
    }

    QList<StorePkg> m_pkgs;
    QString m_category = QStringLiteral("All");
    Velqi::SearchBar *m_search = nullptr;
    QList<Velqi::Chip *> m_catChips;
    QWidget *m_catalogHost = nullptr;
    QVBoxLayout *m_catalogLay = nullptr;
    Velqi::Surface *m_logWrap = nullptr;
    QPlainTextEdit *m_log = nullptr;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-store"));
    StoreWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
