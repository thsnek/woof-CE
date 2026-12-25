#include "VelqiIcon.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProcess>
#include <QStackedWidget>
#include <QVBoxLayout>

class ArchiveWindow : public Velqi::Window {
    Q_OBJECT
public:
    explicit ArchiveWindow(const QString &initialArchive)
        : Velqi::Window(QStringLiteral("Archive Manager"), QStringLiteral("archive"), QSize(780, 510)) {
        auto *openBtn = new Velqi::Button(QStringLiteral("Open"), Velqi::Button::Tonal, this);
        auto *createBtn = new Velqi::Button(QStringLiteral("Compress folder"), Velqi::Button::Tonal, this);
        m_extractBtn = new Velqi::Button(QStringLiteral("Extract all"), Velqi::Button::Filled, this);
        m_extractBtn->setEnabled(false);
        openBtn->setMinimumHeight(30);
        createBtn->setMinimumHeight(30);
        m_extractBtn->setMinimumHeight(30);

        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(openBtn);
        headerExtraLayout()->addWidget(createBtn);
        headerExtraLayout()->addWidget(m_extractBtn);

        auto *root = new QVBoxLayout(contentWidget());
        root->setContentsMargins(20, 16, 20, 16);

        m_stack = new QStackedWidget(contentWidget());

        // Centered Empty Stage
        auto *heroPage = new QWidget(m_stack);
        auto *hl = new QVBoxLayout(heroPage);
        hl->addStretch(1);

        auto *dropZone = new Velqi::Surface(Velqi::Surface::Low, 14, heroPage);
        dropZone->setBordered(true);
        dropZone->setFixedWidth(480);
        auto *dl = new QVBoxLayout(dropZone);
        dl->setContentsMargins(32, 32, 32, 32);
        dl->setSpacing(10);
        dl->setAlignment(Qt::AlignCenter);

        auto *ic = new QLabel(dropZone);
        ic->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("archive"), 52));
        ic->setAlignment(Qt::AlignCenter);

        auto *ht = new QLabel(QStringLiteral("Inspect, extract, or create archives"), dropZone);
        ht->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
        ht->setAlignment(Qt::AlignCenter);

        auto *hs = new QLabel(QStringLiteral("Supports .tar, .tar.xz, .tar.gz, .tar.bz2, .tar.zst, .zip, and .7z"), dropZone);
        hs->setAlignment(Qt::AlignCenter);
        hs->setObjectName(QStringLiteral("archMuted"));

        auto *fmtRow = new QHBoxLayout();
        fmtRow->setSpacing(6);
        fmtRow->addStretch(1);
        for (const QString &ext : {QStringLiteral(".tar.xz"), QStringLiteral(".tar.gz"), QStringLiteral(".tar.zst"), QStringLiteral(".zip")}) {
            auto *ch = new Velqi::Chip(ext, true, dropZone);
            ch->setChecked(ext == m_defaultExt);
            connect(ch, &QAbstractButton::clicked, this, [this, ext]() {
                m_defaultExt = ext;
                for (auto *o : m_fmtChips) o->setChecked(o->text() == ext);
            });
            m_fmtChips.append(ch);
            fmtRow->addWidget(ch);
        }
        fmtRow->addStretch(1);

        auto *ctaRow = new QHBoxLayout();
        ctaRow->setSpacing(8);
        ctaRow->addStretch(1);
        auto *heroOpen = new Velqi::Button(QStringLiteral("Open archive"), Velqi::Button::Filled, dropZone);
        heroOpen->setIconName(QStringLiteral("folder"), 15);
        auto *heroNew = new Velqi::Button(QStringLiteral("Compress folder"), Velqi::Button::Tonal, dropZone);
        heroNew->setIconName(QStringLiteral("plus"), 15);
        ctaRow->addWidget(heroOpen);
        ctaRow->addWidget(heroNew);
        ctaRow->addStretch(1);

        dl->addWidget(ic);
        dl->addWidget(ht);
        dl->addWidget(hs);
        dl->addSpacing(4);
        dl->addLayout(fmtRow);
        dl->addSpacing(8);
        dl->addLayout(ctaRow);

        hl->addWidget(dropZone, 0, Qt::AlignCenter);
        hl->addStretch(1);
        m_stack->addWidget(heroPage);

        // Loaded Archive Inspector
        auto *listPage = new QWidget(m_stack);
        auto *ll = new QVBoxLayout(listPage);
        ll->setContentsMargins(0, 0, 0, 0);
        ll->setSpacing(10);

        auto *topInfo = new QHBoxLayout();
        m_pathLbl = new QLabel(listPage);
        m_pathLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
        m_filter = new Velqi::SearchBar(QStringLiteral("Filter contents..."), listPage);
        m_filter->setFixedWidth(220);
        m_filter->setFixedHeight(32);
        connect(m_filter, &Velqi::SearchBar::textChanged, this, &ArchiveWindow::renderEntries);
        topInfo->addWidget(m_pathLbl, 1);
        topInfo->addWidget(m_filter);
        ll->addLayout(topInfo);

        auto *sheet = new Velqi::Surface(Velqi::Surface::Low, 12, listPage);
        sheet->setBordered(true);
        auto *sl = new QVBoxLayout(sheet);
        sl->setContentsMargins(8, 8, 8, 8);
        m_list = new QListWidget(sheet);
        m_list->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::Mono));
        sl->addWidget(m_list, 1);
        m_statusLbl = new QLabel(sheet);
        m_statusLbl->setContentsMargins(6, 4, 6, 2);
        sl->addWidget(m_statusLbl);
        ll->addWidget(sheet, 1);
        m_stack->addWidget(listPage);

        root->addWidget(m_stack, 1);

        auto pickOpen = [this]() {
            QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Open Archive"), QDir::homePath(),
                                                     QStringLiteral("Archives (*.tar *.tar.gz *.tgz *.tar.xz *.txz *.tar.bz2 *.tar.zst *.zip *.7z)"));
            if (!f.isEmpty()) openArchive(f);
        };
        connect(openBtn, &QAbstractButton::clicked, this, pickOpen);
        connect(heroOpen, &QAbstractButton::clicked, this, pickOpen);
        connect(createBtn, &QAbstractButton::clicked, this, &ArchiveWindow::createArchive);
        connect(heroNew, &QAbstractButton::clicked, this, &ArchiveWindow::createArchive);
        connect(m_extractBtn, &QAbstractButton::clicked, this, &ArchiveWindow::extractArchive);

        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &ArchiveWindow::applyTheme);
        applyTheme();

        if (!initialArchive.isEmpty() && QFileInfo::exists(initialArchive))
            openArchive(initialArchive);
    }

private:
    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        for (auto *l : findChildren<QLabel *>(QStringLiteral("archMuted")))
            l->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
        m_statusLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
    }

    void openArchive(const QString &path) {
        m_current = path;
        m_entries.clear();
        m_pathLbl->setText(QFileInfo(path).fileName());
        m_extractBtn->setEnabled(true);
        m_stack->setCurrentIndex(1);
        m_statusLbl->setText(QStringLiteral("Reading archive…"));

        auto *p = new QProcess(this);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p](int code, QProcess::ExitStatus) {
            if (code == 0) {
                m_entries = QString::fromUtf8(p->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
                renderEntries();
            } else {
                m_statusLbl->setText(QStringLiteral("Unable to inspect archive"));
            }
            p->deleteLater();
        });
        const QString low = path.toLower();
        if (low.endsWith(QStringLiteral(".zip"))) p->start(QStringLiteral("unzip"), {QStringLiteral("-Z1"), path});
        else if (low.endsWith(QStringLiteral(".7z"))) p->start(QStringLiteral("7z"), {QStringLiteral("l"), QStringLiteral("-ba"), path});
        else p->start(QStringLiteral("tar"), {QStringLiteral("-tf"), path});
    }

    void renderEntries() {
        m_list->setUpdatesEnabled(false);
        m_list->clear();
        const QString q = m_filter->text().trimmed();
        int shown = 0;
        for (const QString &ln : m_entries) {
            if (!q.isEmpty() && !ln.contains(q, Qt::CaseInsensitive)) continue;
            m_list->addItem(ln);
            ++shown;
        }
        m_list->setUpdatesEnabled(true);
        m_statusLbl->setText(QStringLiteral("%1 entries  ·  %2").arg(shown).arg(m_current));
    }

    void extractArchive() {
        if (m_current.isEmpty()) return;
        QString dest = QFileDialog::getExistingDirectory(this, QStringLiteral("Extract To"), QFileInfo(m_current).absolutePath());
        if (dest.isEmpty()) return;
        m_statusLbl->setText(QStringLiteral("Extracting…"));
        auto *p = new QProcess(this);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p, dest](int code, QProcess::ExitStatus) {
            m_statusLbl->setText(code == 0 ? (QStringLiteral("Extracted to ") + dest) : QStringLiteral("Extraction failed"));
            p->deleteLater();
        });
        const QString low = m_current.toLower();
        if (low.endsWith(QStringLiteral(".zip"))) p->start(QStringLiteral("unzip"), {QStringLiteral("-o"), m_current, QStringLiteral("-d"), dest});
        else if (low.endsWith(QStringLiteral(".7z"))) p->start(QStringLiteral("7z"), {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o") + dest, m_current});
        else p->start(QStringLiteral("tar"), {QStringLiteral("-xf"), m_current, QStringLiteral("-C"), dest});
    }

    void createArchive() {
        QString srcDir = QFileDialog::getExistingDirectory(this, QStringLiteral("Select Folder to Compress"), QDir::homePath());
        if (srcDir.isEmpty()) return;
        QString outFile = QFileDialog::getSaveFileName(this, QStringLiteral("Save Archive"),
                                                       srcDir + m_defaultExt,
                                                       QStringLiteral("Compressed Archives (*.tar.xz *.tar.gz *.tar.zst *.zip)"));
        if (outFile.isEmpty()) return;

        m_statusLbl->setText(QStringLiteral("Creating archive…"));
        QFileInfo fi(srcDir);
        auto *p = new QProcess(this);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p, outFile](int code, QProcess::ExitStatus) {
            if (code == 0) openArchive(outFile);
            else QMessageBox::warning(this, QStringLiteral("Archive Manager"), QStringLiteral("Failed to create archive."));
            p->deleteLater();
        });
        if (outFile.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive)) {
            p->setWorkingDirectory(fi.absolutePath());
            p->start(QStringLiteral("zip"), {QStringLiteral("-r"), outFile, fi.fileName()});
        } else {
            p->start(QStringLiteral("tar"), {QStringLiteral("-caf"), outFile, QStringLiteral("-C"), fi.absolutePath(), fi.fileName()});
        }
    }

    QString m_current;
    QString m_defaultExt = QStringLiteral(".tar.xz");
    QStringList m_entries;
    QList<Velqi::Chip *> m_fmtChips;
    Velqi::Button *m_extractBtn = nullptr;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_pathLbl = nullptr;
    Velqi::SearchBar *m_filter = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_statusLbl = nullptr;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-archive"));
    QString f = (argc > 1) ? QString::fromUtf8(argv[1]) : QString();
    ArchiveWindow w(f);
    w.show();
    return app.exec();
}

#include "main.moc"
