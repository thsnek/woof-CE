#include <QMenu>
#include "VelqiIcon.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmapCache>
#include <QProcess>
#include <QStorageInfo>
#include <QUrl>
#include <QVBoxLayout>

static QString formatSize(qint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024) return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

class StorageMeter : public QWidget {
    Q_OBJECT
public:
    explicit StorageMeter(QWidget *parent = nullptr) : QWidget(parent) {
        setFixedHeight(48);
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, QOverload<>::of(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        pt.setRenderHint(QPainter::Antialiasing, true);
        const auto &p = Velqi::Theme::instance().palette();

        QStorageInfo st(QDir::homePath());
        const qint64 tot = qMax<qint64>(1, st.bytesTotal());
        const qint64 used = qMax<qint64>(0, tot - st.bytesAvailable());
        const qreal ratio = qBound(0.03, double(used) / double(tot), 1.0);

        QFont f = Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium);
        pt.setFont(f);
        pt.setPen(p.onSurfaceVariant);
        pt.drawText(QRect(8, 4, width() - 16, 18), Qt::AlignLeft | Qt::AlignVCenter,
                    formatSize(st.bytesAvailable()) + QStringLiteral(" available"));

        QRectF bar(8, 28, width() - 16, 5);
        pt.setPen(Qt::NoPen);
        pt.setBrush(p.surfaceContainerHighest);
        pt.drawRoundedRect(bar, 2.5, 2.5);
        pt.setBrush(p.primary);
        pt.drawRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * ratio, bar.height()), 2.5, 2.5);
    }
};

class FilesWindow : public Velqi::Window {
    Q_OBJECT
public:
    explicit FilesWindow(const QString &startDir)
        : Velqi::Window(QStringLiteral("Files"), QStringLiteral("files"), QSize(900, 580)) {
        m_sidebarBtn = new Velqi::IconButton(QStringLiteral("list"), 30, 16, Velqi::IconButton::Standard, this);
        m_sidebarBtn->setToolTip(QStringLiteral("Toggle sidebar"));
        m_sidebarBtn->hide();
        auto *backBtn = new Velqi::IconButton(QStringLiteral("chevron-left"), 30, 17, Velqi::IconButton::Standard, this);
        auto *fwdBtn  = new Velqi::IconButton(QStringLiteral("chevron-right"), 30, 17, Velqi::IconButton::Standard, this);
        backBtn->setToolTip(QStringLiteral("Back"));
        fwdBtn->setToolTip(QStringLiteral("Forward"));
        connect(backBtn, &QAbstractButton::clicked, this, &FilesWindow::goBack);
        connect(fwdBtn, &QAbstractButton::clicked, this, &FilesWindow::goForward);

        m_search = new Velqi::SearchBar(QStringLiteral("Search files..."), this);
        m_search->setFixedWidth(180);
        m_search->setFixedHeight(32);
        connect(m_search, &Velqi::SearchBar::textChanged, this, &FilesWindow::refreshList);

        m_viewSeg = new Velqi::SegmentedControl({QStringLiteral("List"), QStringLiteral("Grid")}, this);
        m_viewSeg->setFixedSize(112, 30);
        connect(m_viewSeg, &Velqi::SegmentedControl::currentChanged, this, &FilesWindow::setViewMode);

        auto *newDirBtn=new Velqi::IconButton("folder-add",38,20,Velqi::IconButton::Standard,this);
        newDirBtn->setToolTip("New folder");
        newDirBtn->setAccessibleName("New folder");
        connect(newDirBtn, &QAbstractButton::clicked, this, &FilesWindow::createFolder);

        headerExtraLayout()->addWidget(m_sidebarBtn);
        headerExtraLayout()->addWidget(backBtn);
        headerExtraLayout()->addWidget(fwdBtn);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(m_search);
        headerExtraLayout()->addWidget(m_viewSeg);
        headerExtraLayout()->addWidget(newDirBtn);

        auto *root = new QHBoxLayout(contentWidget());
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        m_navHost = new Velqi::Surface(Velqi::Surface::Low, 0, contentWidget());
        m_navHost->setFixedWidth(210);
        auto *navLay = new QVBoxLayout(m_navHost);
        navLay->setContentsMargins(10, 10, 10, 10);
        navLay->setSpacing(2);

        const QString home = QDir::homePath();
        addPlace(navLay, QStringLiteral("home"),     QStringLiteral("Velqi Home"), home);
        addPlace(navLay, QStringLiteral("folder"),   QStringLiteral("Documents"),  home + QStringLiteral("/Documents"));
        addPlace(navLay, QStringLiteral("download"), QStringLiteral("Downloads"),  home + QStringLiteral("/Downloads"));
        addPlace(navLay, QStringLiteral("gallery"),  QStringLiteral("Pictures"),   home + QStringLiteral("/Pictures"));
        addPlace(navLay, QStringLiteral("notes"),    QStringLiteral("Notes"),      home + QStringLiteral("/Notes"));

        auto &plat = Velqi::Platform::instance();
        if (plat.isAndroid()) {
            navLay->addSpacing(10);
            auto *andLbl = new QLabel(QStringLiteral("ANDROID STORAGE"), m_navHost);
            andLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
            andLbl->setObjectName(QStringLiteral("filesSec"));
            andLbl->setContentsMargins(10, 0, 0, 3);
            navLay->addWidget(andLbl);

            const auto folders = plat.androidStorageFolders();
            bool anyOk = false;
            for (const auto &sf : folders) {
                if (!sf.available) continue;
                anyOk = true;
                addPlace(navLay, sf.icon, sf.label, sf.path);
            }
            if (!anyOk) {
                auto *permBtn = new Velqi::Button(QStringLiteral("Grant Storage Access"), Velqi::Button::Tonal, m_navHost);
                permBtn->setToolTip(QStringLiteral("Run termux-setup-storage to link Android shared storage"));
                connect(permBtn, &QAbstractButton::clicked, this, []() {
                    Velqi::Platform::instance().requestAndroidStorageSetup();
                });
                navLay->addWidget(permBtn);
            }
        }

        navLay->addSpacing(10);
        auto *volLbl = new QLabel(QStringLiteral("LOCATIONS"), m_navHost);
        volLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
        volLbl->setObjectName(QStringLiteral("filesSec"));
        volLbl->setContentsMargins(10, 0, 0, 3);
        navLay->addWidget(volLbl);

        addPlace(navLay, QStringLiteral("drive"), QStringLiteral("System"), QStringLiteral("/"));
        for (const QStorageInfo &st : QStorageInfo::mountedVolumes()) {
            if (!st.isValid() || !st.isReady()) continue;
            const QString mp = st.rootPath();
            if ((mp.startsWith(QStringLiteral("/mnt/")) || mp.startsWith(QStringLiteral("/media/")))
                && !mp.contains(QStringLiteral("gcloud")) && !mp.contains(QStringLiteral("antigravity"))) {
                addPlace(navLay, QStringLiteral("drive"), st.name().isEmpty() ? QFileInfo(mp).fileName() : st.name(), mp);
            }
        }

        navLay->addStretch(1);
        navLay->addWidget(new StorageMeter(m_navHost));
        root->addWidget(m_navHost);

        m_navDiv = new QWidget(contentWidget());
        m_navDiv->setObjectName(QStringLiteral("filesDiv"));
        m_navDiv->setFixedWidth(1);
        root->addWidget(m_navDiv);

        connect(m_sidebarBtn, &QAbstractButton::clicked, this, [this]() {
            const bool vis = !m_navHost->isVisible();
            m_navHost->setVisible(vis);
            m_navDiv->setVisible(vis);
        });

        // Right Content Area (direct clean surface, no nested card-in-card!)
        auto *rightWrap = new QWidget(contentWidget());
        auto *rwLay = new QVBoxLayout(rightWrap);
        rwLay->setContentsMargins(14, 8, 14, 10);
        rwLay->setSpacing(6);

        auto *crumbRow = new QHBoxLayout();
        crumbRow->setSpacing(2);
        m_crumbHost = new QWidget(rightWrap);
        m_crumbLay = new QHBoxLayout(m_crumbHost);
        m_crumbLay->setContentsMargins(0, 0, 0, 0);
        m_crumbLay->setSpacing(2);
        auto *termBtn=new Velqi::IconButton("terminal",38,18,Velqi::IconButton::Standard,rightWrap);
        termBtn->setToolTip("Open in Terminal");
        termBtn->setAccessibleName("Open in Terminal");
        connect(termBtn, &QAbstractButton::clicked, this, [this]() {
            QProcess::startDetached(QStringLiteral("velqi-terminal"), {m_currentDir});
        });
        crumbRow->addWidget(m_crumbHost, 1);
        crumbRow->addWidget(termBtn);
        rwLay->addLayout(crumbRow);

        auto *hdiv = new QWidget(rightWrap);
        hdiv->setObjectName(QStringLiteral("filesDiv"));
        hdiv->setFixedHeight(1);
        rwLay->addWidget(hdiv);

        m_list = new QListWidget(rightWrap);
        m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_list->setContextMenuPolicy(Qt::CustomContextMenu);
        m_list->setIconSize(QSize(30, 30));
        m_list->setSpacing(1);
        connect(m_list, &QListWidget::itemActivated, this, &FilesWindow::openItem);
        connect(m_list, &QListWidget::customContextMenuRequested, this, &FilesWindow::showContextMenu);
        rwLay->addWidget(m_list, 1);

        m_footerLbl = new QLabel(rightWrap);
        m_footerLbl->setContentsMargins(4, 2, 4, 0);
        rwLay->addWidget(m_footerLbl);

        root->addWidget(rightWrap, 1);

        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &FilesWindow::applyTheme);
        applyTheme();
        navigate(QDir(startDir).exists() ? startDir : home, true);
    }

private:
    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        for (auto *d : findChildren<QWidget *>(QStringLiteral("filesDiv")))
            d->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
        if (auto *lbl = findChild<QLabel *>(QStringLiteral("filesSec")))
            lbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
        m_footerLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
        refreshList();
    }

    void addPlace(QVBoxLayout *lay, const QString &icon, const QString &label, const QString &path) {
        auto *item = new Velqi::NavItem(icon, label, contentWidget());
        connect(item, &QAbstractButton::clicked, this, [this, path]() {
            QDir().mkpath(path);
            navigate(path, true);
        });
        m_navItems.append({item, path});
        lay->addWidget(item);
    }

    QIcon badgeIcon(const QString &sym, const QColor &bg, const QColor &fg, int size) {
        const QString key = QStringLiteral("fb:%1:%2:%3:%4")
                                .arg(sym).arg(size)
                                .arg(bg.rgba(), 8, 16, QLatin1Char('0'))
                                .arg(fg.rgba(), 8, 16, QLatin1Char('0'));
        QPixmap pm;
        if (QPixmapCache::find(key, &pm))
            return QIcon(pm);
        pm = QPixmap(size, size);
        pm.fill(Qt::transparent);
        QPainter pt(&pm);
        pt.setRenderHint(QPainter::Antialiasing, true);
        pt.setPen(Qt::NoPen);
        pt.setBrush(bg);
        pt.drawRoundedRect(QRectF(1, 1, size - 2, size - 2), 8, 8);
        int g = int(size * 0.56);
        pt.drawPixmap((size - g) / 2, (size - g) / 2, Velqi::Icon::pixmap(sym, g, fg));
        pt.end();
        QPixmapCache::insert(key, pm);
        return QIcon(pm);
    }

    void rebuildBreadcrumbs() {
        while (QLayoutItem *it = m_crumbLay->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        auto addCrumb = [&](const QString &label, const QString &target, bool current) {
            auto *b = new Velqi::Button(label, current ? Velqi::Button::Tonal : Velqi::Button::Text, m_crumbHost);
            b->setMinimumHeight(28);
            connect(b, &QAbstractButton::clicked, this, [this, target]() { navigate(target, true); });
            m_crumbLay->addWidget(b);
        };
        auto addSep = [&]() {
            auto *sep = new QLabel(m_crumbHost);
            sep->setPixmap(Velqi::Icon::pixmap("chevron-right",14,Velqi::Theme::instance().palette().onSurfaceVariant));
            sep->setStyleSheet(QStringLiteral("color: %1; padding: 0 3px; background: transparent;")
                                   .arg(Velqi::Theme::instance().palette().onSurfaceVariant.name()));
            m_crumbLay->addWidget(sep);
        };

        const QString home = QDir::homePath();
        QString rootLabel = QStringLiteral("System");
        QString base = QStringLiteral("/");
        QString rel = m_currentDir;
        if (m_currentDir == home || m_currentDir.startsWith(home + QLatin1Char('/'))) {
            rootLabel = QStringLiteral("My Files");
            base = home;
            rel = m_currentDir.mid(home.size());
        }

        const QStringList parts = rel.split('/', Qt::SkipEmptyParts);
        int needed=160;
        for(const auto &part:parts) needed+=fontMetrics().horizontalAdvance(part)+60;
        if(!parts.isEmpty() && needed>width()-285){
            auto *ancestors=new Velqi::IconButton("up",36,18,Velqi::IconButton::Standard,m_crumbHost);
            ancestors->setToolTip("Parent folders");
            auto *menu=new QMenu(ancestors);
            QString path=base;
            for(int i=0;i<parts.size();++i){
                menu->addAction(i?parts[i-1]:rootLabel,this,[this,path]{navigate(path,true);});
                path=QDir(path).filePath(parts[i]);
            }
            connect(ancestors,&QAbstractButton::clicked,this,[ancestors,menu]{menu->popup(ancestors->mapToGlobal(QPoint(0,36)));});
            m_crumbLay->addWidget(ancestors);
            auto *leaf=new QLabel(parts.last(),m_crumbHost);
            leaf->setTextFormat(Qt::PlainText);
            leaf->setToolTip(m_currentDir);
            leaf->setWordWrap(true);
            leaf->setMinimumWidth(0);
            m_crumbLay->addWidget(leaf,1);
            return;
        }
        addCrumb(rootLabel, base, parts.isEmpty());

        int startIdx = 0;
        if (parts.size() > 3) {
            addSep();
            auto *dots = new QLabel(QStringLiteral("…"), m_crumbHost);
            dots->setStyleSheet(QStringLiteral("color: %1; padding: 0 3px; background: transparent;")
                                    .arg(Velqi::Theme::instance().palette().onSurfaceVariant.name()));
            m_crumbLay->addWidget(dots);
            startIdx = parts.size() - 3;
        }
        QString accum = base;
        for (int i = 0; i < parts.size(); ++i) {
            accum = (accum == QStringLiteral("/")) ? (QStringLiteral("/") + parts[i]) : (accum + QLatin1Char('/') + parts[i]);
            if (i < startIdx) continue;
            addSep();
            addCrumb(parts[i], accum, i + 1 == parts.size());
        }
        m_crumbLay->addStretch(1);
    }

    void navigate(const QString &path, bool record) {
        QDir d(path);
        if (!d.exists()) return;
        const QString abs = d.absolutePath();
        if (record && abs != m_currentDir) {
            while (m_histIdx + 1 < m_history.size()) m_history.removeLast();
            m_history.append(abs);
            m_histIdx = m_history.size() - 1;
        }
        m_currentDir = abs;
        for (const auto &pair : m_navItems) pair.first->setSelected(pair.second == abs);
        rebuildBreadcrumbs();
        refreshList();
    }

    void goBack() { if (m_histIdx > 0) navigate(m_history[--m_histIdx], false); }
    void goForward() { if (m_histIdx + 1 < m_history.size()) navigate(m_history[++m_histIdx], false); }

    void setViewMode(int idx) {
        m_gridMode = (idx == 1);
        if (m_gridMode) {
            m_list->setViewMode(QListView::IconMode);
            m_list->setGridSize(QSize(114, 98));
            m_list->setIconSize(QSize(44, 44));
            m_list->setResizeMode(QListView::Adjust);
            m_list->setWrapping(true);
        } else {
            m_list->setViewMode(QListView::ListMode);
            m_list->setGridSize(QSize());
            m_list->setIconSize(QSize(30, 30));
            m_list->setWrapping(false);
        }
        refreshList();
    }

    void refreshList() {
        m_list->clear();
        QDir d(m_currentDir);
        const QString filter = m_search->text().trimmed();
        const auto entries = d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                             QDir::DirsFirst | QDir::IgnoreCase | QDir::Name);
        const auto &p = Velqi::Theme::instance().palette();
        const int isz = m_gridMode ? 44 : 30;
        const QIcon folderIc = Velqi::Icon::appIcon(QStringLiteral("files"), isz);
        const QIcon fileIc   = badgeIcon(QStringLiteral("file"), p.surfaceContainerHigh, p.onSurfaceVariant, isz);
        const QIcon imgIc    = badgeIcon(QStringLiteral("gallery"), p.tertiaryContainer, p.onTertiaryContainer, isz);
        const QIcon archIc   = badgeIcon(QStringLiteral("archive"), p.secondaryContainer, p.onSecondaryContainer, isz);

        int shown = 0;
        for (const QFileInfo &fi : entries) {
            if (!filter.isEmpty() && !fi.fileName().contains(filter, Qt::CaseInsensitive)) continue;
            QIcon ic = fileIc;
            if (fi.isDir()) ic = folderIc;
            else {
                const QString ext = fi.suffix().toLower();
                if (QStringList{"png","jpg","jpeg","svg","bmp","webp","gif"}.contains(ext)) ic = imgIc;
                else if (QStringList{"zip","tar","gz","xz","bz2","zst","7z"}.contains(ext)) ic = archIc;
            }
            QString label = m_gridMode
                ? fi.fileName()
                : QStringLiteral("%1\n%2  ·  %3")
                      .arg(fi.fileName(),
                           fi.isDir() ? QStringLiteral("Folder") : formatSize(fi.size()),
                           fi.lastModified().toString(QStringLiteral("MMM d, HH:mm")));
            auto *item = new QListWidgetItem(ic, label);
            item->setData(Qt::UserRole, fi.absoluteFilePath());
            if (!m_gridMode) item->setSizeHint(QSize(0, 48));
            m_list->addItem(item);
            ++shown;
        }
        const QString dispName = (m_currentDir == QDir::homePath()) ? QStringLiteral("My Files") : QFileInfo(m_currentDir).fileName();
        m_footerLbl->setText(QStringLiteral("%1 items in %2").arg(shown).arg(dispName.isEmpty() ? QStringLiteral("/") : dispName));
    }

    void openItem(QListWidgetItem *item) {
        if (!item) return;
        const QString path = item->data(Qt::UserRole).toString();
        QFileInfo fi(path);
        if (fi.isDir()) { navigate(path, true); return; }
        const QString ext = fi.suffix().toLower();
        if (QStringList{"png","jpg","jpeg","svg","bmp","webp","gif"}.contains(ext))
            QProcess::startDetached(QStringLiteral("velqi-gallery"), {path});
        else if (QStringList{"zip","tar","gz","xz","bz2","zst","7z"}.contains(ext))
            QProcess::startDetached(QStringLiteral("velqi-archive"), {path});
        else if (QStringList{"txt","md","conf","json","sh","c","cpp","h","py","log","ini","xml","yml"}.contains(ext))
            QProcess::startDetached(QStringLiteral("velqi-notes"), {path});
        else
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }

    void createFolder() {
        bool ok = false;
        QString name = QInputDialog::getText(this, QStringLiteral("New Folder"), QStringLiteral("Folder name:"), QLineEdit::Normal, {}, &ok);
        if (ok && !name.trimmed().isEmpty()) {
            QDir(m_currentDir).mkpath(name.trimmed());
            refreshList();
        }
    }

    void showContextMenu(const QPoint &pos) {
        QListWidgetItem *it = m_list->itemAt(pos);
        QMenu menu(this);
        if (it) {
            const QString path = it->data(Qt::UserRole).toString();
            menu.addAction(QStringLiteral("Open"), this, [this, it]() { openItem(it); });
            menu.addAction(QStringLiteral("Copy"), this, [this, path]() { m_clipPath = path; m_clipCut = false; });
            menu.addAction(QStringLiteral("Cut"), this, [this, path]() { m_clipPath = path; m_clipCut = true; });
            menu.addAction(QStringLiteral("Rename"), this, [this, path]() {
                QFileInfo fi(path);
                bool ok = false;
                QString n = QInputDialog::getText(this, QStringLiteral("Rename"), QStringLiteral("New name:"), QLineEdit::Normal, fi.fileName(), &ok);
                if (ok && !n.trimmed().isEmpty()) {
                    QFile::rename(path, fi.dir().filePath(n.trimmed()));
                    refreshList();
                }
            });
            if (Velqi::Platform::instance().isAndroid() && Velqi::Platform::instance().hasAndroidStorageAccess()) {
                for (const auto &sf : Velqi::Platform::instance().androidStorageFolders()) {
                    if (sf.id == QLatin1String("downloads") && sf.available) {
                        const QString dlDir = sf.path;
                        menu.addAction(QStringLiteral("Export to Android Downloads"), this, [path, dlDir]() {
                            QProcess::execute(QStringLiteral("cp"), {QStringLiteral("-a"), path, QDir(dlDir).filePath(QFileInfo(path).fileName())});
                        });
                        break;
                    }
                }
            }
            menu.addSeparator();
            menu.addAction(QStringLiteral("Delete"), this, [this, path]() {
                if (QMessageBox::question(this, QStringLiteral("Delete"), QStringLiteral("Delete \"%1\"?").arg(QFileInfo(path).fileName())) == QMessageBox::Yes) {
                    QFileInfo fi(path);
                    if (fi.isDir()) QDir(path).removeRecursively();
                    else QFile::remove(path);
                    refreshList();
                }
            });
        }
        if (!m_clipPath.isEmpty()) {
            if (!menu.isEmpty()) menu.addSeparator();
            menu.addAction(QStringLiteral("Paste here"), this, [this]() {
                QString dst = QDir(m_currentDir).filePath(QFileInfo(m_clipPath).fileName());
                if (m_clipCut) { QFile::rename(m_clipPath, dst); m_clipPath.clear(); }
                else { QProcess::execute(QStringLiteral("cp"), {QStringLiteral("-a"), m_clipPath, dst}); }
                refreshList();
            });
        }
        menu.exec(m_list->viewport()->mapToGlobal(pos));
    }

protected:
    void onResponsiveChanged(bool compact) override {
        m_sidebarBtn->setVisible(compact);
        m_search->setFixedWidth(compact ? 148 : 180);
        if(!m_currentDir.isEmpty()) rebuildBreadcrumbs();
        m_navHost->setVisible(!compact);
        m_navDiv->setVisible(!compact);
        if (m_list) Velqi::Platform::installTouchScroll(m_list);
    }

private:
    QString m_currentDir;
    QStringList m_history;
    int m_histIdx = -1;
    bool m_gridMode = false;
    QString m_clipPath;
    bool m_clipCut = false;

    Velqi::IconButton *m_sidebarBtn = nullptr;
    Velqi::Surface *m_navHost = nullptr;
    QWidget *m_navDiv = nullptr;
    Velqi::SearchBar *m_search = nullptr;
    Velqi::SegmentedControl *m_viewSeg = nullptr;
    QWidget *m_crumbHost = nullptr;
    QHBoxLayout *m_crumbLay = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_footerLbl = nullptr;
    QList<QPair<Velqi::NavItem *, QString>> m_navItems;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-files"));
    QString dir = (argc > 1) ? QString::fromUtf8(argv[1]) : QDir::homePath();
    FilesWindow w(dir);
    w.show();
    return app.exec();
}

#include "main.moc"
