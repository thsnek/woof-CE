#pragma once

#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QList>
#include <QPair>
#include <QProgressBar>
#include <QStackedWidget>
#include <QVBoxLayout>

class AndroidSetupWizard : public Velqi::Window {
    Q_OBJECT
public:
    explicit AndroidSetupWizard();

private:
    QWidget *makeStepPage(const QString &title, const QString &desc, QVBoxLayout **outLay);
    void buildStep1Welcome();
    void buildStep2Language();
    void buildStep3Keyboard();
    void buildStep4Scaling();
    void buildStep5InputMode();
    void buildStep6Theme();
    void buildStep7Wallpaper();
    void buildStep8Performance();
    void buildStep9Storage();
    void buildStep10AppsAndFinish();

    void goTo(int idx);
    void onNext();
    void applyAllAndFinish();

    QStackedWidget *m_stack = nullptr;
    QLabel *m_stepLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    Velqi::Button *m_backBtn = nullptr;
    Velqi::Button *m_nextBtn = nullptr;

    QComboBox *m_localeCombo = nullptr;
    QComboBox *m_kbCombo = nullptr;
    QComboBox *m_scaleCombo = nullptr;
    Velqi::SegmentedControl *m_inputSeg = nullptr;
    QComboBox *m_perfCombo = nullptr;
    QCheckBox *m_reducedAnimCb = nullptr;
    QLabel *m_storageStatus = nullptr;
    QList<QPair<QString, QCheckBox *>> m_optApps;
};
