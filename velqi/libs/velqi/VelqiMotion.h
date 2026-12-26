#pragma once
#include "VelqiDesign.h"
#include "VelqiPerformance.h"
#include <QPropertyAnimation>
#include <QWidget>
namespace Velqi::Motion {
// Translate the live surface a few pixels. No cached window images or opacity layers.
inline void enter(QWidget *w,QPoint offset) {
    if(!Performance::instance().settings().animationsEnabled) return;
    if(auto *old=w->findChild<QPropertyAnimation*>("velqiMotion",Qt::FindDirectChildrenOnly)){
        old->stop();
        old->deleteLater();
    }
    auto *anim=new QPropertyAnimation(w,"pos",w);
    anim->setObjectName("velqiMotion");
    anim->setDuration(Design::transition);
    anim->setEasingCurve(Design::easing);
    anim->setStartValue(w->pos()+offset);
    anim->setEndValue(w->pos());
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}
}
