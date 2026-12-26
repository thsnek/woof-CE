#include "AndroidSetupWizard.h"
#include "VelqiIcon.h"
#include "VelqiIpc.h"
#include "VelqiPerformance.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"

#include <QDir>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>

AndroidSetupWizard::AndroidSetupWizard()
    : Velqi::Window(QStringLiteral("Velqi Desktop Setup"), QStringLiteral("setup"), QSize(720, 620)) {
    auto *root = new QVBoxLayout(contentWidget());
    root->setContentsMargins(20, 14, 20, 16);
    root->setSpacing(12);

    // Progress header
    auto *progRow = new QHBoxLayout();
    m_stepLabel = new QLabel(contentWidget());
    m_stepLabel->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelLarge));
    m_progress = new QProgressBar(contentWidget());
    m_progress->setRange(1, 10);
    m_progress->setValue(1);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(6);
    progRow->addWidget(m_stepLabel);
    progRow->addSpacing(12);
    progRow->addWidget(m_progress, 1);
    root->addLayout(progRow);

    m_stack = new QStackedWidget(contentWidget());
    root->addWidget(m_stack, 1);

    buildStep1Welcome();
    buildStep2Language();
    buildStep3Keyboard();
    buildStep4Scaling();
    buildStep5InputMode();
    buildStep6Theme();
    buildStep7Wallpaper();
    buildStep8Performance();
    buildStep9Storage();
    buildStep10AppsAndFinish();

    // Bottom navigation bar
    auto *nav = new QHBoxLayout();
    m_backBtn = new Velqi::Button(QStringLiteral("Back"), Velqi::Button::Outlined, contentWidget());
    m_nextBtn = new Velqi::Button(QStringLiteral("Get Started"), Velqi::Button::Filled, contentWidget());
    nav->addWidget(m_backBtn);
    nav->addStretch(1);
    nav->addWidget(m_nextBtn);
    root->addLayout(nav);

    connect(m_backBtn, &QAbstractButton::clicked, this, [this]() { goTo(m_stack->currentIndex() - 1); });
    connect(m_nextBtn, &QAbstractButton::clicked, this, &AndroidSetupWizard::onNext);

    QSettings progress(QDir::homePath()+"/.config/velqi/welcome.ini", QSettings::IniFormat);
    m_localeCombo->setCurrentText(progress.value("locale",m_localeCombo->currentText()).toString());
    m_kbCombo->setCurrentIndex(qMax(0,m_kbCombo->findData(progress.value("keyboard","us"))));
    m_perfCombo->setCurrentIndex(progress.value("profile",m_perfCombo->currentIndex()).toInt());
    m_reducedAnimCb->setChecked(progress.value("reduced",m_reducedAnimCb->isChecked()).toBool());
    for (const auto &app : m_optApps) app.second->setChecked(progress.value("apps/"+app.first,app.second->isChecked()).toBool());
    goTo(progress.value("step",0).toInt());
}

QWidget *AndroidSetupWizard::makeStepPage(const QString &title, const QString &desc, QVBoxLayout **outLay) {
    auto *sc = new QScrollArea(m_stack);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    sc->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sc->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    Velqi::Platform::installTouchScroll(sc);

    auto *w = new QWidget(sc);
    w->setObjectName("welcomePage");
    w->setStyleSheet("#welcomePage { background: transparent; }");
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(4, 4, 4, 12);
    l->setSpacing(12);
    l->setAlignment(Qt::AlignTop);

    auto *t = new QLabel(title, w);
    t->setWordWrap(true);
    t->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineMedium));
    auto *d = new QLabel(desc, w);
    d->setWordWrap(true);
    d->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::BodyMedium));
    auto paint = [t, d]() {
        const auto &p = Velqi::Theme::instance().palette();
        t->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurface.name()));
        d->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
    };
    connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, w, paint);
    paint();

    l->addWidget(t);
    l->addWidget(d);
    l->addSpacing(4);
    sc->setWidget(w);
    *outLay = l;
    m_stack->addWidget(sc);
    return sc;
}

void AndroidSetupWizard::buildStep1Welcome() {
    auto *sc = new QScrollArea(m_stack);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    sc->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    Velqi::Platform::installTouchScroll(sc);

    auto *w = new QWidget(sc);
    auto *l = new QVBoxLayout(w);
    l->setAlignment(Qt::AlignCenter);
    l->setContentsMargins(12, 16, 12, 16);
    l->setSpacing(14);

    auto *logo = new QLabel(w);
    logo->setAlignment(Qt::AlignCenter);
    logo->setPixmap(Velqi::Icon::appPixmap(QStringLiteral("velqi"), 72));

    auto *title = new QLabel(QStringLiteral("Welcome to Velqi Desktop"), w);
    title->setAlignment(Qt::AlignCenter);
    title->setWordWrap(true);
    title->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::DisplayMedium));

    auto *badge = new Velqi::StatusBadge(Velqi::Platform::instance().isStandaloneApk() ? QStringLiteral("Android · Xtigervnc · ARM64") : QStringLiteral("Android · Termux:X11 · ARM64"), Velqi::StatusBadge::Accent, w);

    auto *sub = new QLabel(QStringLiteral(
        "Configure language, keyboard, display scaling, Touch or Mouse mode, theme, wallpaper, "
        "battery preferences, and Android shared storage.\n\n"
        "Everything runs rootlessly on Android without CPU emulation and works offline."), w);
    sub->setAlignment(Qt::AlignCenter);
    sub->setWordWrap(true);
    sub->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::BodyLarge));

    l->addStretch(1);
    l->addWidget(logo);
    l->addWidget(title);
    l->addWidget(badge, 0, Qt::AlignCenter);
    l->addWidget(sub);
    l->addStretch(2);
    sc->setWidget(w);
    m_stack->addWidget(sc);
}

void AndroidSetupWizard::buildStep2Language() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Language & Region"),
                 QStringLiteral("Choose your preferred language and regional locale for Velqi Desktop."), &l);
    m_localeCombo = new QComboBox(contentWidget());
    const QStringList defaults = {
        QStringLiteral("en_US.UTF-8"), QStringLiteral("en_GB.UTF-8"), QStringLiteral("de_DE.UTF-8"),
        QStringLiteral("fr_FR.UTF-8"), QStringLiteral("es_ES.UTF-8"), QStringLiteral("ro_RO.UTF-8"),
        QStringLiteral("pt_BR.UTF-8"), QStringLiteral("ja_JP.UTF-8"), QStringLiteral("C.UTF-8")
    };
    m_localeCombo->addItems(defaults);
    l->addWidget(new QLabel(QStringLiteral("Locale"), contentWidget()));
    l->addWidget(m_localeCombo);
}

void AndroidSetupWizard::buildStep3Keyboard() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Keyboard Layout"),
                 QStringLiteral("Select the keyboard layout for hardware Bluetooth/USB keyboards and X11 input."), &l);
    m_kbCombo = new QComboBox(contentWidget());
    const QList<QPair<QString, QString>> layouts = {
        {QStringLiteral("us"), QStringLiteral("English (US)")},
        {QStringLiteral("gb"), QStringLiteral("English (UK)")},
        {QStringLiteral("ro"), QStringLiteral("Romanian (RO)")},
        {QStringLiteral("de"), QStringLiteral("German (DE)")},
        {QStringLiteral("fr"), QStringLiteral("French (FR)")},
        {QStringLiteral("es"), QStringLiteral("Spanish (ES)")},
        {QStringLiteral("it"), QStringLiteral("Italian (IT)")},
        {QStringLiteral("pt"), QStringLiteral("Portuguese (PT)")},
        {QStringLiteral("pl"), QStringLiteral("Polish (PL)")}
    };
    for (const auto &kv : layouts) m_kbCombo->addItem(kv.second, kv.first);
    l->addWidget(m_kbCombo);
    auto *hint = new QLabel(QStringLiteral(
        "Tip: Use the Android keyboard for text. External Bluetooth and USB keyboards follow this XKB layout."), contentWidget());
    hint->setWordWrap(true);
    l->addWidget(hint);
}

void AndroidSetupWizard::buildStep4Scaling() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Display Scaling"),
                 QStringLiteral("Adjust interface size for your phone screen, tablet, or external monitor."), &l);
    m_scaleCombo = new QComboBox(contentWidget());
    m_scaleCombo->addItems({QStringLiteral("100%"), QStringLiteral("115%"), QStringLiteral("125%"),
                            QStringLiteral("140%"), QStringLiteral("150%"), QStringLiteral("175%")});
    const int cur = qRound(Velqi::Platform::instance().displayScale() * 100.0);
    const QString curStr = QStringLiteral("%1%").arg(cur);
    if (m_scaleCombo->findText(curStr) < 0) m_scaleCombo->addItem(curStr);
    m_scaleCombo->setCurrentText(curStr);
    connect(m_scaleCombo, &QComboBox::currentTextChanged, this, [](const QString &txt) {
        QString n = txt; n.remove('%');
        const qreal sc = qBound(0.85, n.toDouble() / 100.0, 2.0);
        Velqi::Platform::instance().setDisplayScale(sc, true);
        Velqi::Theme::instance().setFontScale(qBound(0.85, sc, 1.40), true);
    });
    l->addWidget(m_scaleCombo);
    auto *info = new QLabel(QStringLiteral(
        "Velqi Desktop automatically adapts layouts when rotating between portrait and landscape orientations."), contentWidget());
    info->setWordWrap(true);
    l->addWidget(info);
}

void AndroidSetupWizard::buildStep5InputMode() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Touch or Mouse Mode"),
                 QStringLiteral("Choose how you primarily interact with Velqi. You can switch instantly anytime from Quick Settings."), &l);
    m_inputSeg = new Velqi::SegmentedControl({QStringLiteral("Touch Mode"), QStringLiteral("Mouse Mode")}, contentWidget());
    m_inputSeg->setCurrentIndex(Velqi::Platform::instance().isTouchMode() ? 0 : 1);
    l->addWidget(m_inputSeg);

    auto *descLbl = new QLabel(contentWidget());
    descLbl->setWordWrap(true);
    auto updateDesc = [descLbl](int idx) {
        if (idx == 0) {
            Velqi::Platform::instance().setInputMode(Velqi::InputMode::Touch, true);
            descLbl->setText(QStringLiteral(
                "Touch Mode: 44px+ touch targets, kinetic touch scrolling, wider window resize edges, "
                "long-press context menus, and an accessible on-screen keyboard toggle in the shelf."));
        } else {
            Velqi::Platform::instance().setInputMode(Velqi::InputMode::Mouse, true);
            descLbl->setText(QStringLiteral(
                "Mouse Mode: Compact traditional desktop layout, precise pointer hover states, "
                "right-click context menus, and full external keyboard/mouse shortcuts."));
        }
    };
    connect(m_inputSeg, &Velqi::SegmentedControl::currentChanged, this, updateDesc);
    updateDesc(m_inputSeg->currentIndex());
    l->addWidget(descLbl);
}

void AndroidSetupWizard::buildStep6Theme() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Appearance & Theme"),
                 QStringLiteral("Pick Light or Dark mode and your accent palette. Changes preview live."), &l);
    auto *seg = new Velqi::SegmentedControl({QStringLiteral("Dark"), QStringLiteral("Light")}, contentWidget());
    seg->setCurrentIndex(Velqi::Theme::instance().isDark() ? 0 : 1);
    connect(seg, &Velqi::SegmentedControl::currentChanged, this, [](int idx) {
        Velqi::Theme::instance().setDark(idx == 0, true);
    });
    l->addWidget(seg);

    auto *accRow = new QGridLayout();
    int swatch=0;
    accRow->setSpacing(10);
    for (const auto &pr : Velqi::Theme::curatedAccents()) {
        auto *dot = new QPushButton(contentWidget());
        dot->setFixedSize(36, 36);
        dot->setCursor(Qt::PointingHandCursor);
        dot->setToolTip(pr.name);
        dot->setStyleSheet(QStringLiteral("QPushButton { background: %1; border: 2px solid rgba(255,255,255,0.28); border-radius: 18px; }").arg(pr.hex));
        const QString hex = pr.hex;
        connect(dot, &QPushButton::clicked, this, [hex]() { Velqi::Theme::instance().setSeed(hex, true); });
        accRow->addWidget(dot,swatch/4,swatch%4);
        ++swatch;
    }
    accRow->setAlignment(Qt::AlignLeft);
    l->addLayout(accRow);
}

void AndroidSetupWizard::buildStep7Wallpaper() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Wallpaper"),
                 QStringLiteral("Select a Velqi wallpaper. You can also enable wallpaper-matched dynamic colors in Settings."), &l);

    auto *grid = new QGridLayout();
    grid->setSpacing(10);
    const QList<QPair<QString, QString>> wps = {
        {QStringLiteral("Obsidian Fold"),   QStringLiteral("velqi-obsidian-fold.jpg")},
        {QStringLiteral("Alabaster Fold"),  QStringLiteral("velqi-alabaster-fold.jpg")},
        {QStringLiteral("Sage Mist"),       QStringLiteral("velqi-sage-mist.jpg")},
        {QStringLiteral("Terracotta Arch"), QStringLiteral("velqi-terracotta-arch.jpg")},
        {QStringLiteral("Dusk Ridge"),      QStringLiteral("velqi-dusk-ridge.jpg")},
        {QStringLiteral("Sand Dunes"),      QStringLiteral("velqi-sand-dunes.jpg")}
    };
    int r = 0, c = 0;
    for (const auto &wp : wps) {
        const QString fullPath = Velqi::Theme::wallpaperPath(wp.second);
        auto *btn = new QPushButton(contentWidget());
        btn->setCursor(Qt::PointingHandCursor);
        btn->setMinimumSize(96, 78);
        btn->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        QPixmap pm(fullPath);
        if (!pm.isNull()) {
            btn->setIcon(QIcon(pm.scaled(124, 72, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)));
            btn->setIconSize(QSize(92, 60));
        } else {
            btn->setText(wp.first);
        }
        btn->setToolTip(wp.first);
        connect(btn, &QPushButton::clicked, this, [fullPath]() {
            Velqi::Theme::instance().setWallpaper(fullPath, true);
        });
        grid->addWidget(btn, r, c);
        if (++c >= 2) { c = 0; ++r; }
    }
    l->addLayout(grid);
}

void AndroidSetupWizard::buildStep8Performance() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Performance & Battery"),
                 QStringLiteral("Tune Velqi Desktop for smooth interaction while preserving Android battery life."), &l);
    m_perfCombo = new QComboBox(contentWidget());
    m_perfCombo->addItem(QStringLiteral("Automatic (Recommended for Mobile)"), int(Velqi::PerformanceMode::Automatic));
    m_perfCombo->addItem(QStringLiteral("Power Saver (Lower polling & battery use)"), int(Velqi::PerformanceMode::PowerSaver));
    m_perfCombo->addItem(QStringLiteral("Ultra Lite (Minimal animations & RAM)"), int(Velqi::PerformanceMode::UltraLite));
    m_perfCombo->addItem(QStringLiteral("Balanced"), int(Velqi::PerformanceMode::Balanced));
    m_perfCombo->addItem(QStringLiteral("Performance (Best for Tablets / External Display)"), int(Velqi::PerformanceMode::Performance));
    l->addWidget(m_perfCombo);

    m_reducedAnimCb = new QCheckBox(QStringLiteral("Enable Reduced Motion (minimizes visual transitions to save battery)"), contentWidget());
    m_reducedAnimCb->setChecked(Velqi::Theme::instance().reducedMotion());
    l->addWidget(m_reducedAnimCb);
}

void AndroidSetupWizard::buildStep9Storage() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Android Shared Storage"),
                 QStringLiteral("Velqi respects Android scoped storage and never accesses private data of other apps."), &l);

    const bool ok = Velqi::Platform::instance().hasAndroidStorageAccess();
    m_storageStatus = new QLabel(
        ok ? QStringLiteral("Connected: %1\nDownloads, Documents, Pictures, Music, and Videos will appear in Velqi Files.")
                 .arg(Velqi::Platform::instance().androidStorageRoot())
           : QStringLiteral("Android shared storage is not linked yet.\nTap the button below (or run 'termux-setup-storage' in Termux) to grant access to Downloads, Documents, Pictures, Music, and Videos."),
        contentWidget());
    m_storageStatus->setWordWrap(true);
    l->addWidget(m_storageStatus);

    if (!ok) {
        auto *grantBtn = new Velqi::Button(QStringLiteral("Grant Shared Storage Access"), Velqi::Button::Tonal, contentWidget());
        connect(grantBtn, &QAbstractButton::clicked, this, [this]() {
            Velqi::Platform::instance().requestAndroidStorageSetup();
            m_storageStatus->setText(QStringLiteral("Storage permission request sent to Termux. Approve the Android prompt if shown."));
        });
        l->addWidget(grantBtn, 0, Qt::AlignLeft);
    }
}

void AndroidSetupWizard::buildStep10AppsAndFinish() {
    QVBoxLayout *l = nullptr;
    makeStepPage(QStringLiteral("Optional Apps & Finish"),
                 QStringLiteral("Select optional ARM64 applications or lightweight games to install via Velqi Store, then enter Velqi Desktop."), &l);

    const QList<QPair<QString, QString>> apps = {
        {QStringLiteral("gnome-2048"),   QStringLiteral("2048 — Touch-friendly sliding puzzle game")},
        {QStringLiteral("gnome-mines"),  QStringLiteral("Minesweeper — Classic logic game")},
        {QStringLiteral("gnome-sudoku"), QStringLiteral("Sudoku — Number puzzle game")},
        {QStringLiteral("featherpad"),   QStringLiteral("FeatherPad — Lightweight Qt5 text & code editor")},
        {QStringLiteral("mpv"),          QStringLiteral("mpv — Hardware/software media player")}
    };
    for (const auto &a : apps) {
        auto *cb = new QCheckBox(a.second, contentWidget());
        l->addWidget(cb);
        m_optApps.append({a.first, cb});
    }
    auto *ready = new QLabel(QStringLiteral(
        "\nYou're ready! All preferences are saved persistently in ~/.config/velqi and this setup will not run again."), contentWidget());
    ready->setWordWrap(true);
    l->addWidget(ready);
}

void AndroidSetupWizard::goTo(int idx) {
    idx = qBound(0, idx, m_stack->count() - 1);
    QSettings progress(QDir::homePath()+"/.config/velqi/welcome.ini", QSettings::IniFormat);
    progress.setValue("step",idx);
    progress.setValue("locale",m_localeCombo->currentText());
    progress.setValue("keyboard",m_kbCombo->currentData());
    progress.setValue("profile",m_perfCombo->currentIndex());
    progress.setValue("reduced",m_reducedAnimCb->isChecked());
    for (const auto &app : m_optApps) progress.setValue("apps/"+app.first,app.second->isChecked());
    m_stack->setCurrentIndex(idx);
    m_progress->setValue(idx + 1);
    m_stepLabel->setText(QStringLiteral("Step %1 of %2").arg(idx + 1).arg(m_stack->count()));
    m_backBtn->setVisible(idx > 0);
    if (idx == 0) m_nextBtn->setText(QStringLiteral("Get Started"));
    else if (idx == m_stack->count() - 1) m_nextBtn->setText(QStringLiteral("Finish & Start Desktop"));
    else m_nextBtn->setText(QStringLiteral("Next"));
}

void AndroidSetupWizard::onNext() {
    if (m_stack->currentIndex() == m_stack->count() - 1) applyAllAndFinish();
    else goTo(m_stack->currentIndex() + 1);
}

void AndroidSetupWizard::applyAllAndFinish() {
    // 1. Locale & Keyboard
    const QString loc = m_localeCombo->currentText().trimmed();
    const QString kb = m_kbCombo->currentData().toString();
    QSettings locS(QDir::homePath() + QStringLiteral("/.config/velqi/locale.conf"), QSettings::IniFormat);
    locS.setValue(QStringLiteral("locale"), loc);
    locS.sync();

    QSettings inS(QDir::homePath() + QStringLiteral("/.config/velqi/input.conf"), QSettings::IniFormat);
    inS.setValue(QStringLiteral("keyboard_layout"), kb);
    inS.sync();
    QProcess::startDetached(QStringLiteral("setxkbmap"), {kb});

    // 2. Performance & Reduced Motion
    const auto pm = static_cast<Velqi::PerformanceMode>(m_perfCombo->currentData().toInt());
    Velqi::Performance::instance().setMode(pm, true);
    Velqi::Theme::instance().setReducedMotion(m_reducedAnimCb->isChecked(), true);

    // 3. Optional apps (background non-blocking)
    for (const auto &pair : m_optApps) {
        if (pair.second->isChecked())
            QProcess::startDetached(QStringLiteral("velqi-pkg"), {QStringLiteral("install"), pair.first});
    }

    // 4. Persist completion marker so OOBE never repeats
    QDir().mkpath(QDir::homePath() + QStringLiteral("/.config/velqi"));
    QFile done(QDir::homePath() + QStringLiteral("/.config/velqi/setup-done"));
    if (!done.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    done.write("0.2.3-android\n");
    done.close();
    QFile::remove(QDir::homePath()+"/.config/velqi/welcome.ini");
    QFile::copy(done.fileName(), QDir::homePath()+"/.config/velqi/welcome-complete");

    Velqi::Ipc::notifyDesktopChanged();
    close();
}
