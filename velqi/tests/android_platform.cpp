#include "VelqiPlatform.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class AndroidPlatformTest : public QObject {
    Q_OBJECT
private slots:
    void detectsAndroidAndPersistsTouchMouseMode() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        qputenv("HOME", tmp.path().toUtf8());
        qputenv("VELQI_ANDROID", "1");
        qputenv("VELQI_RUNTIME", "termux-proot");

        // Create mock Android scoped storage structure
        const QString stRoot = tmp.path() + QStringLiteral("/storage");
        QDir().mkpath(stRoot + QStringLiteral("/shared"));
        QDir().mkpath(stRoot + QStringLiteral("/downloads"));
        QDir().mkpath(stRoot + QStringLiteral("/documents"));
        QDir().mkpath(stRoot + QStringLiteral("/pictures"));
        QDir().mkpath(stRoot + QStringLiteral("/music"));
        QDir().mkpath(stRoot + QStringLiteral("/movies"));
        qputenv("VELQI_ANDROID_STORAGE", stRoot.toUtf8());

        auto &plat = Velqi::Platform::instance();
        QVERIFY(plat.isAndroid());
        QCOMPARE(plat.runtimeKind(), Velqi::RuntimeKind::TermuxPRoot);

        // Test live Touch <-> Mouse switching + signal + metrics
        QSignalSpy spy(&plat, &Velqi::Platform::inputModeChanged);
        plat.setInputMode(Velqi::InputMode::Touch, true);
        QVERIFY(plat.isTouchMode());
        QVERIFY(plat.touchTargetMin() >= 44);
        QVERIFY(plat.shelfHeight() >= 54);
        QVERIFY(plat.resizeGripMargin() >= 12);
        QVERIFY(Velqi::Theme::instance().buildStyleSheet().contains(QStringLiteral("min-height: 36px")));

        plat.setInputMode(Velqi::InputMode::Mouse, true);
        QVERIFY(!plat.isTouchMode());
        QVERIFY(plat.shelfHeight() < 54);
        QVERIFY(spy.count() >= 1);

        // Verify persistence across reload()
        plat.setInputMode(Velqi::InputMode::Touch, true);
        plat.setDisplayScale(1.25, true);
        plat.reload();
        QVERIFY(plat.isTouchMode());
        QCOMPARE(qRound(plat.displayScale() * 100.0), 125);

        // Verify Android scoped storage folder discovery
        QVERIFY(plat.hasAndroidStorageAccess());
        const auto folders = plat.androidStorageFolders();
        int availCount = 0;
        for (const auto &f : folders)
            if (f.available) ++availCount;
        QVERIFY(availCount >= 6);
    }
};

QTEST_MAIN(AndroidPlatformTest)
#include "android_platform.moc"
