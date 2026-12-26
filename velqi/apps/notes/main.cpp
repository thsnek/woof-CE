#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

class NotesWindow : public Velqi::Window {
    Q_OBJECT
public:
    explicit NotesWindow(const QString &initialFile)
        : Velqi::Window(QStringLiteral("Notes"), QStringLiteral("notes"), QSize(880, 570)) {
        m_notesDir = QDir::homePath() + QStringLiteral("/Notes");
        QDir().mkpath(m_notesDir);

        auto *newBtn = new Velqi::Button(QStringLiteral("New note"), Velqi::Button::Filled, this);
        newBtn->setIconName(QStringLiteral("plus"), 14);
        newBtn->setMinimumHeight(30);

        auto *monoChip = new Velqi::Chip(QStringLiteral("Mono"), true, this);
        auto *openBtn = new Velqi::Button(QStringLiteral("Open"), Velqi::Button::Text, this);
        openBtn->setMinimumHeight(28);
        auto *saveAsBtn = new Velqi::Button(QStringLiteral("Export"), Velqi::Button::Text, this);
        saveAsBtn->setMinimumHeight(28);

        m_toggle=new Velqi::IconButton("list",38,18,Velqi::IconButton::Standard,this);
        m_toggle->setToolTip("Show notes");
        connect(m_toggle,&QAbstractButton::clicked,this,[this]{m_listing=!m_listing;adaptEditor();});
        headerExtraLayout()->addWidget(m_toggle);
        headerExtraLayout()->addWidget(newBtn);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(monoChip);
        headerExtraLayout()->addWidget(openBtn);
        headerExtraLayout()->addWidget(saveAsBtn);

        auto *root = new QHBoxLayout(contentWidget());
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        auto *rail = new Velqi::Surface(Velqi::Surface::Low, 0, contentWidget());
        rail->setFixedWidth(246);
        auto *rl = new QVBoxLayout(rail);
        rl->setContentsMargins(12, 10, 12, 12);
        rl->setSpacing(8);

        m_search = new Velqi::SearchBar(QStringLiteral("Filter notes..."), rail);
        m_search->setFixedHeight(34);
        rl->addWidget(m_search);

        m_list = new QListWidget(rail);
        m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setWordWrap(false);
        m_list->setSpacing(2);
        rl->addWidget(m_list, 1);

        auto *delBtn = new Velqi::Button(QStringLiteral("Delete note"), Velqi::Button::Tonal, rail);
        delBtn->setIconName(QStringLiteral("trash"), 15);
        delBtn->setMinimumHeight(32);
        rl->addWidget(delBtn);
        root->addWidget(rail);

        auto *div = new QWidget(contentWidget());
        div->setObjectName(QStringLiteral("notesDiv"));
        div->setFixedWidth(1);
        root->addWidget(div);

        auto *studioWrap = new QWidget(contentWidget());
        auto *swl = new QVBoxLayout(studioWrap);
        swl->setContentsMargins(32, 22, 32, 16);
        swl->setSpacing(8);

        m_titleEdit = new QLineEdit(studioWrap);
        m_titleEdit->setFrame(false);
        m_titleEdit->setPlaceholderText(QStringLiteral("Untitled note"));
        m_titleEdit->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        m_titleEdit->setStyleSheet(QStringLiteral("background: transparent; border: none; padding: 2px 0;"));
        connect(m_titleEdit, &QLineEdit::editingFinished, this, &NotesWindow::renameCurrentFromTitle);
        swl->addWidget(m_titleEdit);

        m_metaLbl = new QLabel(studioWrap);
        swl->addWidget(m_metaLbl);

        m_editor = new QPlainTextEdit(studioWrap);
        m_editor->setFrameShape(QFrame::NoFrame);
        m_editor->setPlaceholderText(QStringLiteral("Start writing..."));
        QFont ef = Velqi::Theme::instance().font(Velqi::TypeRole::BodyLarge);
        ef.setPixelSize(14);
        m_editor->setFont(ef);
        m_editor->setStyleSheet(QStringLiteral("background: transparent; border: none; padding: 6px 0;"));
        swl->addWidget(m_editor, 1);

        m_metaLbl->setWordWrap(true);
        root->addWidget(studioWrap, 1);
        m_rail=rail;
        m_div=div;
        m_pane=studioWrap;
        connect(m_list,&QListWidget::itemClicked,this,[this]{m_listing=false;adaptEditor();});
        m_studio=swl;
        adaptEditor();

        connect(newBtn, &QAbstractButton::clicked, this, &NotesWindow::createNote);
        connect(delBtn, &QAbstractButton::clicked, this, &NotesWindow::deleteCurrent);
        connect(m_search, &Velqi::SearchBar::textChanged, this, &NotesWindow::refreshList);
        connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *cur) {
            if (cur) openFile(cur->data(Qt::UserRole).toString());
        });
        connect(m_editor, &QPlainTextEdit::textChanged, this, [this]() { updateStats(); m_saveTimer.start(500); });
        connect(openBtn, &QAbstractButton::clicked, this, [this]() {
            QString f = QFileDialog::getOpenFileName(this, QStringLiteral("Open File"), QDir::homePath());
            if (!f.isEmpty()) openFile(f);
        });
        connect(saveAsBtn, &QAbstractButton::clicked, this, [this]() {
            QString f = QFileDialog::getSaveFileName(this, QStringLiteral("Export Note"), m_notesDir);
            if (!f.isEmpty()) { m_currentPath = f; saveCurrent(); refreshList(); }
        });
        connect(monoChip, &QAbstractButton::toggled, this, [this](bool mono) {
            QFont f = Velqi::Theme::instance().font(mono ? Velqi::TypeRole::Mono : Velqi::TypeRole::BodyLarge);
            f.setPixelSize(14);
            m_editor->setFont(f);
        });

        m_saveTimer.setSingleShot(true);
        connect(&m_saveTimer, &QTimer::timeout, this, &NotesWindow::saveCurrent);
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &NotesWindow::applyTheme);
        applyTheme();

        refreshList();
        if (!initialFile.isEmpty() && QFile::exists(initialFile)) openFile(initialFile);
        else if (m_list->count() > 0) m_list->setCurrentRow(0);
        else createNote();
    }

private:
    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        if (auto *d = findChild<QWidget *>(QStringLiteral("notesDiv")))
            d->setStyleSheet(QStringLiteral("background: %1;").arg(p.outlineVariant.name()));
        updateStats();
    }

    void refreshList() {
        m_list->blockSignals(true);
        m_list->clear();
        const QString q = m_search->text().trimmed();
        for (const QFileInfo &fi : QDir(m_notesDir).entryInfoList(QDir::Files, QDir::Time)) {
            if (!q.isEmpty() && !fi.fileName().contains(q, Qt::CaseInsensitive)) continue;
            QFile f(fi.absoluteFilePath());
            QString preview;
            if (f.open(QIODevice::ReadOnly))
                preview = QString::fromUtf8(f.read(80)).simplified().left(24);
            auto *it = new QListWidgetItem(
                QStringLiteral("%1\n%2  ·  %3")
                    .arg(fi.completeBaseName(),
                         fi.lastModified().toString(QStringLiteral("MMM d")),
                         preview.isEmpty() ? QStringLiteral("Empty note") : preview));
            it->setData(Qt::UserRole, fi.absoluteFilePath());
            it->setSizeHint(QSize(0, 50));
            m_list->addItem(it);
            if (fi.absoluteFilePath() == m_currentPath)
                m_list->setCurrentItem(it);
        }
        m_list->blockSignals(false);
    }

    void openFile(const QString &path) {
        if (m_saveTimer.isActive()) { m_saveTimer.stop(); saveCurrent(); }
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
        m_currentPath = path;
        m_editor->blockSignals(true);
        m_editor->setPlainText(QString::fromUtf8(f.readAll()));
        m_editor->blockSignals(false);
        m_titleEdit->setText(QFileInfo(path).completeBaseName());
        m_titleEdit->setCursorPosition(0);
        m_listing=false;
        adaptEditor();
        updateStats();
    }

    void saveCurrent() {
        if (m_currentPath.isEmpty()) return;
        QSaveFile f(m_currentPath);
        const auto bytes = m_editor->toPlainText().toUtf8();
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes)!=bytes.size() || !f.commit()) {
            m_metaLbl->setText(f.errorString());
            return;
        }
        m_editor->document()->setModified(false);
        for (int i=0;i<m_list->count();++i) {
            auto *item=m_list->item(i);
            if (item->data(Qt::UserRole).toString()!=m_currentPath) continue;
            const auto preview=QString::fromUtf8(bytes.left(80)).simplified().left(24);
            item->setText(QFileInfo(m_currentPath).completeBaseName()+"\n"+QDate::currentDate().toString("MMM d")+"  ·  "+(preview.isEmpty()?QString("Empty note"):preview));
        }
        updateStats();
    }

    void renameCurrentFromTitle() {
        if (m_currentPath.isEmpty()) return;
        QString nt = m_titleEdit->text().trimmed();
        if (nt.isEmpty()) return;
        nt.remove('/').remove('\\');
        QFileInfo fi(m_currentPath);
        const QString ext = fi.suffix().isEmpty() ? QStringLiteral("md") : fi.suffix();
        const QString newPath = fi.dir().filePath(nt + QLatin1Char('.') + ext);
        if (newPath != m_currentPath && !QFile::exists(newPath)) {
            if (QFile::rename(m_currentPath, newPath)) {
                m_currentPath = newPath;
                setWindowTitle(nt);
                refreshList();
            }
        }
    }

    void createNote() {
        const QString base = QStringLiteral("Note ") + QDateTime::currentDateTime().toString(QStringLiteral("MMM d HH-mm-ss"));
        const QString p = m_notesDir + QLatin1Char('/') + base + QStringLiteral(".md");
        QFile f(p);
        if (f.open(QIODevice::WriteOnly)) f.write("");
        refreshList();
        openFile(p);
        m_titleEdit->setFocus();
        m_titleEdit->selectAll();
    }

    void deleteCurrent() {
        if (m_currentPath.isEmpty()) return;
        if (QMessageBox::question(this, QStringLiteral("Delete Note"),
                                  QStringLiteral("Delete \"%1\"?").arg(QFileInfo(m_currentPath).completeBaseName())) != QMessageBox::Yes)
            return;
        QFile::remove(m_currentPath);
        m_currentPath.clear();
        m_titleEdit->clear();
        m_editor->clear();
        refreshList();
        if (m_list->count() > 0) m_list->setCurrentRow(0);
    }

    void updateStats() {
        const QString txt = m_editor->toPlainText();
        const int words = txt.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts).size();
        const auto &p = Velqi::Theme::instance().palette();
        m_metaLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
        m_metaLbl->setText(QStringLiteral("%1 words · %2 characters · %3").arg(words).arg(txt.size()).arg(m_editor->document()->isModified() ? "Editing" : "Saved"));
    }

    QString m_notesDir;
    QString m_currentPath;
    Velqi::SearchBar *m_search = nullptr;
    Velqi::IconButton *m_toggle=nullptr;
    QWidget *m_pane=nullptr,*m_div=nullptr;
    bool m_listing=false;
    QWidget *m_rail=nullptr;
    QVBoxLayout *m_studio=nullptr;
    void adaptEditor() {
        if(!m_rail) return;
        const bool narrow=width()<640;
        m_toggle->setVisible(narrow);
        m_toggle->setIconName(m_listing?"back":"list");
        m_toggle->setToolTip(m_listing?"Return to note":"Show notes");
        m_pane->setVisible(!narrow || !m_listing);
        m_rail->setVisible(!narrow || m_listing);
        m_div->setVisible(!narrow);
        m_rail->setFixedWidth(narrow?qMax(1,contentWidget()->width()):246);
        const int inset=narrow ? 12 : 32;
        m_studio->setContentsMargins(inset,14,inset,12);
    }
    void resizeEvent(QResizeEvent *event) override {
        Velqi::Window::resizeEvent(event);
        adaptEditor();
    }
    QListWidget *m_list = nullptr;
    QLineEdit *m_titleEdit = nullptr;
    QLabel *m_metaLbl = nullptr;
    QPlainTextEdit *m_editor = nullptr;
    QTimer m_saveTimer;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-notes"));
    QString init = (argc > 1) ? QString::fromUtf8(argv[1]) : QString();
    NotesWindow w(init);
    w.show();
    return app.exec();
}

#include "main.moc"
