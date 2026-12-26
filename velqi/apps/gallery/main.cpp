#include "VelqiIpc.h"
#include "VelqiPerformance.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QCache>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QStackedWidget>
#include <QSvgRenderer>
#include <QTimer>
#include <QTransform>
#include <QVBoxLayout>

class GalleryWindow : public Velqi::Window {
    Q_OBJECT
public:
    explicit GalleryWindow(const QString &initialPath)
        : Velqi::Window(QStringLiteral("Gallery"), QStringLiteral("gallery"), QSize(900, 580)) {
        m_modeSeg = new Velqi::SegmentedControl({QStringLiteral("Photos"), QStringLiteral("Viewer")}, this);
        m_modeSeg->setFixedSize(166, 30);
        auto *folderBtn = new Velqi::Button(QStringLiteral("Open folder"), Velqi::Button::Tonal, this);
        folderBtn->setMinimumHeight(30);
        m_metaLbl = new QLabel(this);

        headerExtraLayout()->addWidget(m_modeSeg);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(m_metaLbl);
        headerExtraLayout()->addSpacing(8);
        headerExtraLayout()->addWidget(folderBtn);

        auto *root = new QVBoxLayout(contentWidget());
        root->setContentsMargins(16, 12, 16, 14);
        root->setSpacing(10);

        m_stack = new QStackedWidget(contentWidget());

        m_grid = new QListWidget(m_stack);
        m_grid->setViewMode(QListView::IconMode);
        m_grid->setIconSize(QSize(176, 118));
        m_grid->setGridSize(QSize(196, 152));
        m_grid->setResizeMode(QListView::Adjust);
        m_grid->setWrapping(true);
        m_grid->setSpacing(10);
        connect(m_grid, &QListWidget::itemActivated, this, [this](QListWidgetItem *it) {
            int row = m_grid->row(it);
            if (row >= 0) { showIndex(row); m_modeSeg->setCurrentIndex(1); }
        });
        connect(m_grid, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
            int row = m_grid->row(it);
            if (row >= 0) showIndex(row);
        });
        m_stack->addWidget(m_grid);

        // Cinema Viewer Stage
        auto *viewerPage = new QWidget(m_stack);
        auto *vl = new QVBoxLayout(viewerPage);
        vl->setContentsMargins(0, 0, 0, 0);
        vl->setSpacing(10);

        auto *stage = new Velqi::Surface(Velqi::Surface::Lowest, 12, viewerPage);
        stage->setBordered(true);
        auto *sl = new QVBoxLayout(stage);
        sl->setContentsMargins(12, 12, 12, 12);

        m_scroll = new QScrollArea(stage);
        m_scroll->setAlignment(Qt::AlignCenter);
        m_scroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
        m_imgLbl = new QLabel(m_scroll);
        m_imgLbl->setAlignment(Qt::AlignCenter);
        m_scroll->setWidget(m_imgLbl);
        sl->addWidget(m_scroll, 1);
        vl->addWidget(stage, 1);

        // Restrained Floating Toolbar
        auto *barWrap = new QHBoxLayout();
        barWrap->addStretch(1);
        auto *bar = new Velqi::Surface(Velqi::Surface::Low, 11, viewerPage);
        bar->setBordered(false);
        auto *bl = new QVBoxLayout(bar);
        bl->setContentsMargins(8, 5, 8, 5);
        bl->setSpacing(4);

        auto *prevBtn = new Velqi::IconButton(QStringLiteral("chevron-left"), 32, 17, Velqi::IconButton::Standard, bar);
        auto *nextBtn = new Velqi::IconButton(QStringLiteral("chevron-right"), 32, 17, Velqi::IconButton::Standard, bar);
        auto *zOutBtn = new Velqi::IconButton(QStringLiteral("zoom-out"), 32, 16, Velqi::IconButton::Standard, bar);
        auto *fitBtn  = new Velqi::Button(QStringLiteral("Fit"), Velqi::Button::Tonal, bar);
        fitBtn->setMinimumHeight(30);
        auto *zInBtn  = new Velqi::IconButton(QStringLiteral("zoom-in"), 32, 16, Velqi::IconButton::Standard, bar);
        auto *rotLBtn = new Velqi::IconButton(QStringLiteral("rotate-left"), 32, 16, Velqi::IconButton::Standard, bar);
        auto *rotRBtn = new Velqi::IconButton(QStringLiteral("rotate-right"), 32, 16, Velqi::IconButton::Standard, bar);
        auto *wpBtn   = new Velqi::Button(QStringLiteral("Set wallpaper"), Velqi::Button::Filled, bar);
        wpBtn->setMinimumHeight(30);
        auto *delBtn  = new Velqi::IconButton(QStringLiteral("trash"), 32, 16, Velqi::IconButton::DangerHover, bar);

        auto *browse=new QHBoxLayout;
        auto *edit=new QHBoxLayout;
        for(auto *b:{prevBtn,nextBtn,zOutBtn}) browse->addWidget(b);
        browse->addWidget(fitBtn);
        browse->addWidget(zInBtn);
        edit->addWidget(rotLBtn);
        edit->addWidget(rotRBtn);
        edit->addWidget(wpBtn);
        edit->addWidget(delBtn);
        bl->addLayout(browse);
        bl->addLayout(edit);
        barWrap->addWidget(bar);
        barWrap->addStretch(1);
        vl->addLayout(barWrap);

        m_stack->addWidget(viewerPage);
        root->addWidget(m_stack, 1);

        connect(m_modeSeg, &Velqi::SegmentedControl::currentChanged, m_stack, &QStackedWidget::setCurrentIndex);
        connect(folderBtn, &QAbstractButton::clicked, this, [this]() {
            QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Open Image Folder"), m_currentDir);
            if (!d.isEmpty()) loadFolder(d, {});
        });
        connect(prevBtn, &QAbstractButton::clicked, this, [this]() { if (!m_files.isEmpty()) showIndex((m_idx - 1 + m_files.size()) % m_files.size()); });
        connect(nextBtn, &QAbstractButton::clicked, this, [this]() { if (!m_files.isEmpty()) showIndex((m_idx + 1) % m_files.size()); });
        connect(zOutBtn, &QAbstractButton::clicked, this, [this]() { m_zoom = qMax(0.2, m_zoom * 0.8); renderCurrent(); });
        connect(zInBtn,  &QAbstractButton::clicked, this, [this]() { m_zoom = qMin(4.0, m_zoom * 1.25); renderCurrent(); });
        connect(fitBtn,  &QAbstractButton::clicked, this, [this]() { fitToView(); });
        connect(rotLBtn, &QAbstractButton::clicked, this, [this]() { m_rot = (m_rot + 270) % 360; renderCurrent(); });
        connect(rotRBtn, &QAbstractButton::clicked, this, [this]() { m_rot = (m_rot + 90) % 360; renderCurrent(); });
        connect(wpBtn,   &QAbstractButton::clicked, this, [this]() {
            if (m_idx >= 0 && m_idx < m_files.size()) {
                Velqi::Theme::instance().setWallpaper(m_files[m_idx], true);
                Velqi::Ipc::notify(QStringLiteral("Gallery"), QStringLiteral("Wallpaper updated"),
                                   QFileInfo(m_files[m_idx]).fileName(), QStringLiteral("gallery"));
            }
        });
        connect(delBtn, &QAbstractButton::clicked, this, [this]() {
            if (m_idx < 0 || m_idx >= m_files.size()) return;
            const QString target = m_files[m_idx];
            if (QMessageBox::question(this, QStringLiteral("Delete Image"),
                                      QStringLiteral("Delete \"%1\"?").arg(QFileInfo(target).fileName())) == QMessageBox::Yes) {
                QFile::remove(target);
                loadFolder(m_currentDir, {});
            }
        });

        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &GalleryWindow::applyTheme);
        applyTheme();

        if (!initialPath.isEmpty() && QFileInfo(initialPath).isFile()) {
            loadFolder(QFileInfo(initialPath).absolutePath(), QFileInfo(initialPath).absoluteFilePath());
            m_modeSeg->setCurrentIndex(1);
        } else {
            QString start = !initialPath.isEmpty() && QDir(initialPath).exists()
                ? initialPath
                : (QDir(QDir::homePath() + QStringLiteral("/Pictures")).exists()
                   ? QDir::homePath() + QStringLiteral("/Pictures")
                   : QStringLiteral("/usr/share/velqi/wallpapers"));
            if (QDir(start).entryList({"*.png","*.jpg","*.jpeg","*.svg","*.webp"}, QDir::Files).isEmpty()) {
                QString sysWp = QStringLiteral("/usr/share/velqi/wallpapers");
                if (QDir(sysWp).exists()) start = sysWp;
            }
            loadFolder(start, {});
        }
    }

private:
    void applyTheme() {
        m_metaLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;")
                                     .arg(Velqi::Theme::instance().palette().onSurfaceVariant.name()));
    }

    QPixmap loadAnyPixmap(const QString &path, const QSize &targetSize = QSize(1280, 720)) {
        if (path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)) {
            QSvgRenderer r(path);
            if (!r.isValid()) return {};
            QPixmap pm(targetSize);
            pm.fill(Qt::transparent);
            QPainter pt(&pm);
            r.render(&pt, pm.rect());
            return pm;
        }
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const QSize orig = reader.size();
        if (orig.isValid() && targetSize.isValid() &&
            (orig.width() > targetSize.width() * 2 || orig.height() > targetSize.height() * 2)) {
            reader.setScaledSize(orig.scaled(targetSize, Qt::KeepAspectRatioByExpanding));
        }
        return QPixmap::fromImage(reader.read());
    }

    QPixmap makeThumbnail(const QString &path) {
        const int maxItems = Velqi::Performance::instance().settings().thumbnailCacheItems;
        if (m_thumbCache.maxCost() != maxItems)
            m_thumbCache.setMaxCost(maxItems);
        if (const QPixmap *cached = m_thumbCache.object(path))
            return *cached;

        QPixmap raw = loadAnyPixmap(path, QSize(176, 118));
        if (raw.isNull()) return {};
        const bool smooth = Velqi::Performance::instance().settings().smoothScaling;
        QPixmap thumb = raw.scaled(176, 118, Qt::KeepAspectRatioByExpanding,
                                   smooth ? Qt::SmoothTransformation : Qt::FastTransformation);
        QPixmap rounded(176, 118);
        rounded.fill(Qt::transparent);
        QPainter pt(&rounded);
        pt.setRenderHint(QPainter::Antialiasing, Velqi::Performance::instance().settings().antialiasing);
        QPainterPath clip; clip.addRoundedRect(rounded.rect(), 9, 9);
        pt.setClipPath(clip);
        pt.drawPixmap((176 - thumb.width()) / 2, (118 - thumb.height()) / 2, thumb);
        pt.end();
        m_thumbCache.insert(path, new QPixmap(rounded), 1);
        return rounded;
    }

    void loadFolder(const QString &dirPath, const QString &selectFile) {
        ++m_loadGen;
        m_currentDir = dirPath;
        m_files.clear();
        m_grid->clear();
        QDir d(dirPath);
        const auto list = d.entryInfoList({"*.png","*.jpg","*.jpeg","*.webp","*.bmp","*.gif","*.svg"}, QDir::Files, QDir::Name);
        int selIdx = 0;
        QPixmap placeholder(176, 118);
        placeholder.fill(Velqi::Theme::instance().palette().surfaceContainerHigh);
        QIcon placeholderIcon(placeholder);
        for (const QFileInfo &fi : list) {
            m_files.append(fi.absoluteFilePath());
            auto *item = new QListWidgetItem(placeholderIcon, fi.completeBaseName());
            m_grid->addItem(item);
            if (fi.absoluteFilePath() == selectFile) selIdx = m_files.size() - 1;
        }
        if (!m_files.isEmpty()) {
            showIndex(selIdx);
            m_thumbCursor = 0;
            const int gen = m_loadGen;
            QTimer::singleShot(0, this, [this, gen]() { loadNextThumbBatch(gen); });
        } else {
            m_idx = -1;
            m_imgLbl->setText(QStringLiteral("No images in this folder"));
            m_metaLbl->clear();
        }
    }

    void loadNextThumbBatch(int gen) {
        if (gen != m_loadGen || m_thumbCursor >= m_files.size()) return;
        const int batchEnd = qMin(m_files.size(), m_thumbCursor + 3);
        for (; m_thumbCursor < batchEnd; ++m_thumbCursor) {
            if (auto *item = m_grid->item(m_thumbCursor)) {
                QPixmap pm = makeThumbnail(m_files[m_thumbCursor]);
                if (!pm.isNull()) item->setIcon(QIcon(pm));
            }
        }
        if (m_thumbCursor < m_files.size()) {
            QTimer::singleShot(10, this, [this, gen]() { loadNextThumbBatch(gen); });
        }
    }

    void showIndex(int idx) {
        if (idx < 0 || idx >= m_files.size()) return;
        m_idx = idx;
        m_rot = 0;
        m_original = loadAnyPixmap(m_files[idx], QSize(1920, 1080));
        m_grid->setCurrentRow(idx);
        fitToView();
    }

    void fitToView() {
        if (m_original.isNull()) return;
        QSize vp = m_scroll->viewport()->size() - QSize(24, 24);
        if (vp.width() < 120) vp = QSize(780, 400);
        m_zoom = qMin(double(vp.width()) / qMax(1, m_original.width()),
                      double(vp.height()) / qMax(1, m_original.height()));
        m_zoom = qBound(0.1, m_zoom, 1.0);
        renderCurrent();
    }

    void renderCurrent() {
        if (m_original.isNull()) return;
        const auto mode = Velqi::Performance::instance().settings().smoothScaling
                              ? Qt::SmoothTransformation : Qt::FastTransformation;
        QPixmap pm = m_original;
        if (m_rot != 0) pm = pm.transformed(QTransform().rotate(m_rot), mode);
        QSize target(qMax(1, int(pm.width() * m_zoom)), qMax(1, int(pm.height() * m_zoom)));
        m_imgLbl->setPixmap(pm.scaled(target, Qt::KeepAspectRatio, mode));
        m_imgLbl->resize(target);
        m_metaLbl->setText(QStringLiteral("%1  ·  %2 × %3")
                               .arg(QFileInfo(m_files[m_idx]).fileName())
                               .arg(m_original.width()).arg(m_original.height()));
    }

    QString m_currentDir;
    QStringList m_files;
    int m_idx = -1;
    double m_zoom = 1.0;
    int m_rot = 0;
    int m_loadGen = 0;
    int m_thumbCursor = 0;
    QPixmap m_original;
    QCache<QString, QPixmap> m_thumbCache{96};

    Velqi::SegmentedControl *m_modeSeg = nullptr;
    QLabel *m_metaLbl = nullptr;
    QStackedWidget *m_stack = nullptr;
    QListWidget *m_grid = nullptr;
    QScrollArea *m_scroll = nullptr;
    QLabel *m_imgLbl = nullptr;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-gallery"));
    QString p = (argc > 1) ? QString::fromUtf8(argv[1]) : QString();
    GalleryWindow w(p);
    w.show();
    return app.exec();
}

#include "main.moc"
