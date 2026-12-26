#include <QTemporaryDir>
#include "AndroidSetupWizard.h"
#include "VelqiTheme.h"
#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QDir>
#include <QSettings>
int main(int argc,char**argv){
 if(argc!=3 || !qEnvironmentVariableIsSet("VELQI_TEST_HOME"))return 1;
 QTemporaryDir home; if(!home.isValid()) return 1; qputenv("HOME",home.path().toUtf8()); qputenv("PATH","/nonexistent");
 QApplication app(argc,argv);
 Velqi::Theme::instance().applyToApplication();
 auto *wiz = new AndroidSetupWizard;
 for(int i=0;i<10;i++){
    if(i==3){delete wiz; wiz=new AndroidSetupWizard;}
    wiz->resize(atoi(argv[1]),atoi(argv[2]));
    wiz->show();app.processEvents();
    auto *bar=wiz->findChild<QProgressBar*>();
    if(!bar || bar->value()!=i+1) return 2;
    if(i==2) for(auto *c:wiz->findChildren<QComboBox*>()) if(c->isVisible()) {c->setCurrentIndex(1);qDebug()<<c->currentText()<<c->currentData();}
    bool clicked=false;
    for(auto *b:wiz->findChildren<QAbstractButton*>()){
      if(!b->isVisible() || !(b->text()=="Next"||b->text()=="Get Started"||b->text().startsWith("Finish"))) continue;
      QRect box(b->mapTo(wiz,QPoint()),b->size());
      qDebug()<<i+1<<wiz->size()<<box;
      if(!wiz->rect().contains(box))return 3;
      b->click();clicked=true;break;
    }
    if(!clicked)return 4;
 }
 QString d=QDir::homePath()+"/.config/velqi/";
 if(!QFile::exists(d+"welcome-complete")||QFile::exists(d+"welcome.ini")) return 5;
 QSettings keys(d+"input.conf",QSettings::IniFormat);
 qDebug()<<"Saved keyboard"<<keys.value("keyboard_layout");
 return keys.value("keyboard_layout").toString()=="gb"?0:6;
}
