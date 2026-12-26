#pragma once

#include "VelqiIcon.h"
#include "VelqiIpc.h"
#include "VelqiPerformance.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QList>
#include <QMap>
#include <QScrollArea>
#include <QStackedWidget>
#include <QString>
#include <QVBoxLayout>
#include <QWidget>

namespace VelqiSettings {

QString runCmd(const QString &prog, const QStringList &args = {}, int timeoutMs = 4000, int *exitCode = nullptr);
QString runShell(const QString &cmd, int timeoutMs = 4000, int *exitCode = nullptr);
QString readFirstLine(const QString &path);
QString readFileAll(const QString &path);
QString formatBytes(quint64 bytes);

QWidget *makeScrollPage(QWidget *parent, QVBoxLayout **outLayout);
QWidget *makePageTitle(const QString &title, const QString &subtitle, QWidget *parent);

class SettingsWindow : public Velqi::Window {
    Q_OBJECT
public:
    explicit SettingsWindow(const QString &initialPage = QString(), bool startInNav = false);
    void openPage(const QString &id);
    void showCategoryList();

protected:
    void onResponsiveChanged(bool compact) override;
    void resizeEvent(QResizeEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    struct PageDef {
        QString id;
        QString icon;
        QString label;
        QString keywords;
        QWidget *widget = nullptr;
        std::function<QWidget *()> builder;
        bool built = false;
        Velqi::NavItem *nav = nullptr;
    };

    void addCategory(const QString &id, const QString &icon, const QString &label,
                     const QString &keywords, std::function<QWidget *()> builder);
    void filterNav(const QString &query);
    int computeNavWidth() const;
    bool isNarrowMode() const;
    void updateResponsiveLayout();

    // Modular page builders
    QWidget *buildAppearancePage();
    QWidget *buildDesktopPage();
    QWidget *buildAccessibilityPage();
    QWidget *buildDisplayPage();

    QWidget *buildSoundPage();
    QWidget *buildNetworkPage();
    QWidget *buildBluetoothPage();
    QWidget *buildPowerPage();
    QWidget *buildStoragePage();
    QWidget *buildInputPage();

    QWidget *buildApplicationsPage();
    QWidget *buildUsersPage();
    QWidget *buildSecurityPage();
    QWidget *buildDateTimePage();
    QWidget *buildLocalePage();
    QWidget *buildHardwarePage();
    QWidget *buildUpdatesRecoveryPage();
    QWidget *buildAboutPage();

    // Android-specific page builders
    QWidget *buildAndroidInputModePage();
    QWidget *buildAndroidDisplayPage();
    QWidget *buildAndroidAudioPage();
    QWidget *buildAndroidStoragePage();
    QWidget *buildAndroidSessionPage();
    QWidget *buildAndroidUpdatesPage();

    QList<PageDef> m_pages;
    QMap<QString, int> m_pageIndex;
    QWidget *m_detailHost = nullptr;
    QWidget *m_compactBar = nullptr;
    Velqi::IconButton *m_compactBackBtn = nullptr;
    QLabel *m_compactTitle = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_navHost = nullptr;
    QWidget *m_navDiv = nullptr;
    Velqi::IconButton *m_menuBtn = nullptr;
    QVBoxLayout *m_navLayout = nullptr;
    Velqi::SearchBar *m_navSearch = nullptr;
    bool m_compactShowingNav = false;
    bool m_startInNav = false;
    int m_currentPageIdx = 0;
};

} // namespace VelqiSettings
