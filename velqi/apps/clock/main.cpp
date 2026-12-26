#include <QComboBox>
#include <QResizeEvent>
#include "VelqiIpc.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTime>
#include <QTimeZone>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

class ClockPages final : public QStackedWidget {
public:
    using QStackedWidget::QStackedWidget;
    QSize minimumSizeHint() const override {
        return currentWidget() ? currentWidget()->minimumSizeHint() : QSize(0,0);
    }
    QSize sizeHint() const override {
        return currentWidget() ? currentWidget()->sizeHint() : QSize(0,0);
    }
};

class PrecisionAnalogClock : public QWidget {
    Q_OBJECT
public:
    explicit PrecisionAnalogClock(QWidget *parent = nullptr) : QWidget(parent) {
        setFixedSize(224, 224);
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, QOverload<>::of(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        pt.setRenderHint(QPainter::Antialiasing, true);
        const auto &p = Velqi::Theme::instance().palette();
        const QTime t = QTime::currentTime();

        pt.scale(width() / 224.0, height() / 224.0);
        const QPointF c(112, 112);
        const qreal R = 98.0;

        // Clean circular precision dial with hairline bezel
        pt.setPen(QPen(p.outlineVariant, 1.5));
        pt.setBrush(p.surfaceContainerLow);
        pt.drawEllipse(c, R, R);

        // Minimalist baton hour markers
        for (int i = 0; i < 12; ++i) {
            const double a = (i * 30.0 - 90.0) * M_PI / 180.0;
            const bool cardinal = (i % 3 == 0);
            const qreal r0 = R - (cardinal ? 16.0 : 11.0);
            const qreal r1 = R - 6.0;
            pt.setPen(QPen(cardinal ? p.onSurface : p.outline, cardinal ? 2.2 : 1.3, Qt::SolidLine, Qt::RoundCap));
            pt.drawLine(QPointF(c.x() + std::cos(a) * r0, c.y() + std::sin(a) * r0),
                        QPointF(c.x() + std::cos(a) * r1, c.y() + std::sin(a) * r1));
        }

        auto drawHand = [&](double deg, qreal len, qreal w, const QColor &col) {
            double rad = (deg - 90.0) * M_PI / 180.0;
            pt.setPen(QPen(col, w, Qt::SolidLine, Qt::RoundCap));
            pt.drawLine(c, QPointF(c.x() + std::cos(rad) * len, c.y() + std::sin(rad) * len));
        };

        const double hrDeg = ((t.hour() % 12) + t.minute() / 60.0) * 30.0;
        const double mnDeg = (t.minute() + t.second() / 60.0) * 6.0;
        const double scDeg = t.second() * 6.0;

        drawHand(hrDeg, R * 0.48, 4.5, p.onSurface);
        drawHand(mnDeg, R * 0.68, 3.0, p.onSurface);
        drawHand(scDeg, R * 0.76, 1.5, p.primary);

        pt.setPen(Qt::NoPen);
        pt.setBrush(p.primary);
        pt.drawEllipse(c, 4.0, 4.0);
    }
};

class RadialDial : public QWidget {
    Q_OBJECT
public:
    explicit RadialDial(QWidget *parent = nullptr) : QWidget(parent) {
        setFixedSize(216, 216);
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, QOverload<>::of(&QWidget::update));
    }
    void setState(qreal frac, const QString &text) { m_frac = qBound(0.0, frac, 1.0); m_text = text; update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        pt.setRenderHint(QPainter::Antialiasing, true);
        const auto &p = Velqi::Theme::instance().palette();
        QRectF r(14, 14, width() - 28, height() - 28);

        pt.setPen(QPen(p.surfaceContainerHighest, 7.0, Qt::SolidLine, Qt::RoundCap));
        pt.drawArc(r, 0, 360 * 16);

        if (m_frac > 0.001) {
            pt.setPen(QPen(p.primary, 7.0, Qt::SolidLine, Qt::RoundCap));
            pt.drawArc(r, 90 * 16, -int(m_frac * 360.0 * 16.0));
        }

        QFont f = Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge);
        f.setPixelSize(30);
        pt.setFont(f);
        pt.setPen(p.onSurface);
        pt.drawText(rect(), Qt::AlignCenter, m_text);
    }

private:
    qreal m_frac = 0.0;
    QString m_text = QStringLiteral("00:00");
};

class ClockWindow : public Velqi::Window {
    Q_OBJECT
public:
    ClockWindow()
        : Velqi::Window(QStringLiteral("Clock"), QStringLiteral("clock"), QSize(740, 490)) {
        m_seg = new Velqi::SegmentedControl({
            QStringLiteral("Clock"), QStringLiteral("Alarms"),
            QStringLiteral("Stopwatch"), QStringLiteral("Timer")
        }, this);
        m_seg->setFixedSize(400, 38);
        m_modes=new QComboBox(this);
        m_modes->setAccessibleName("Clock mode");
        m_modes->addItems({"Clock","Alarms","Stopwatch","Timer"});
        headerExtraLayout()->addWidget(m_modes);
        connect(m_modes,QOverload<int>::of(&QComboBox::currentIndexChanged),m_seg,&Velqi::SegmentedControl::setCurrentIndex);
        connect(m_seg,&Velqi::SegmentedControl::currentChanged,m_modes,&QComboBox::setCurrentIndex);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(m_seg);
        headerExtraLayout()->addStretch(1);

        auto *root = new QVBoxLayout(contentWidget());
        root->setContentsMargins(10, 12, 10, 12);

        m_stack = new ClockPages(contentWidget());
        m_stack->addWidget(buildClockTab());
        m_stack->addWidget(buildAlarmsTab());
        m_stack->addWidget(buildStopwatchTab());
        m_stack->addWidget(buildTimerTab());
        root->addWidget(m_stack, 1);

        connect(m_seg, &Velqi::SegmentedControl::currentChanged, this, [this](int idx) {
            m_stack->setCurrentIndex(idx);
            m_stack->updateGeometry();
            updateTimerCadence();
            onTick();
        });

        m_tick = new QTimer(this);
        connect(m_tick, &QTimer::timeout, this, &ClockWindow::onTick);
        updateTimerCadence();
        onTick();
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &ClockWindow::applyTheme);
        applyTheme();
    }

protected:
    void onVisibilityChanged(bool active) override {
        m_windowActive = active;
        updateTimerCadence();
        if (active) onTick();
    }

private:
    void updateTimerCadence() {
        if (!m_tick) return;
        if (!m_windowActive) {
            // While minimized/hidden, only check once every 10s if alarms or countdown timer are active
            if (m_tmRunning || !m_alarms.isEmpty())
                m_tick->start(m_tmRunning ? 1000 : 10000);
            else
                m_tick->stop();
            return;
        }
        if (m_swRunning && m_stack->currentIndex() == 2)
            m_tick->start(100);
        else
            m_tick->start(1000);
    }
    QWidget *buildClockTab() {
        auto *w = new QWidget();
        auto *hl = new QHBoxLayout(w);
        m_face=hl;
        hl->setSpacing(20);
        hl->addStretch(1);

        m_analog = new PrecisionAnalogClock(w);
        hl->addWidget(m_analog, 0, Qt::AlignCenter);

        auto *col = new QVBoxLayout();
        col->setSpacing(6);
        col->addStretch(1);
        m_timeLbl = new QLabel(w);
        QFont tf = Velqi::Theme::instance().font(Velqi::TypeRole::DisplayLarge);
        tf.setPixelSize(52);
        m_timeLbl->setFont(tf);

        m_dateLbl = new QLabel(w);
        m_dateLbl->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));

        m_tzChip = new Velqi::Chip(QTimeZone::systemTimeZone().displayName(QDateTime::currentDateTime()), false, w);

        col->addWidget(m_timeLbl);
        col->addWidget(m_dateLbl);
        col->addSpacing(8);
        col->addWidget(m_tzChip, 0, Qt::AlignLeft);
        col->addStretch(1);
        hl->addLayout(col);
        hl->addStretch(1);
        return w;
    }

    QWidget *buildAlarmsTab() {
        auto *w = new QWidget();
        auto *l = new QVBoxLayout(w);
        l->setSpacing(12);

        auto *barCard = new Velqi::Surface(Velqi::Surface::Low, 12, w);
        barCard->setBordered(true);
        auto *bar = new QHBoxLayout(barCard);
        bar->setContentsMargins(14, 10, 14, 10);
        bar->setSpacing(8);
        auto *hrSpin = new QSpinBox(barCard); hrSpin->setRange(0, 23); hrSpin->setValue(7); hrSpin->setSuffix(QStringLiteral(" h"));
        auto *mnSpin = new QSpinBox(barCard); mnSpin->setRange(0, 59); mnSpin->setValue(30); mnSpin->setSuffix(QStringLiteral(" m"));
        auto *lblEdit = new QLineEdit(barCard); lblEdit->setPlaceholderText(QStringLiteral("Alarm label"));
        auto *addBtn = new Velqi::Button(QStringLiteral("Add"), Velqi::Button::Filled, barCard);
        bar->addWidget(hrSpin); bar->addWidget(mnSpin); bar->addWidget(lblEdit, 1); bar->addWidget(addBtn);
        l->addWidget(barCard);

        m_alarmList = new QListWidget(w);
        m_alarmList->setSpacing(3);
        l->addWidget(m_alarmList, 1);

        auto *delBtn = new Velqi::Button(QStringLiteral("Delete selected"), Velqi::Button::Tonal, w);
        l->addWidget(delBtn, 0, Qt::AlignRight);

        loadAlarms();
        connect(addBtn, &QAbstractButton::clicked, this, [this, hrSpin, mnSpin, lblEdit]() {
            const QString t = QStringLiteral("%1:%2").arg(hrSpin->value(), 2, 10, QLatin1Char('0')).arg(mnSpin->value(), 2, 10, QLatin1Char('0'));
            const QString lbl = lblEdit->text().trimmed().isEmpty() ? QStringLiteral("Alarm") : lblEdit->text().trimmed();
            m_alarms.append({t, lbl, true});
            saveAlarms(); refreshAlarmList(); lblEdit->clear();
        });
        connect(delBtn, &QAbstractButton::clicked, this, [this]() {
            int r = m_alarmList->currentRow();
            if (r >= 0 && r < m_alarms.size()) { m_alarms.removeAt(r); saveAlarms(); refreshAlarmList(); }
        });
        return w;
    }

    QWidget *buildStopwatchTab() {
        auto *w = new QWidget();
        auto *l = new QVBoxLayout(w);
        l->setSpacing(14);
        m_swDial = new RadialDial(w);
        m_swDial->setState(0.0, QStringLiteral("00:00.0"));
        l->addWidget(m_swDial, 0, Qt::AlignCenter);

        auto *btns = new QHBoxLayout();
        btns->setSpacing(8);
        btns->addStretch(1);
        m_swStartBtn = new Velqi::Button(QStringLiteral("Start"), Velqi::Button::Filled, w);
        auto *lapBtn = new Velqi::Button(QStringLiteral("Lap"), Velqi::Button::Tonal, w);
        auto *rstBtn = new Velqi::Button(QStringLiteral("Reset"), Velqi::Button::Tonal, w);
        btns->addWidget(m_swStartBtn); btns->addWidget(lapBtn); btns->addWidget(rstBtn);
        btns->addStretch(1);
        l->addLayout(btns);

        m_laps = new QListWidget(w);
        m_laps->setMaximumHeight(110);
        l->addWidget(m_laps);

        connect(m_swStartBtn, &QAbstractButton::clicked, this, [this]() {
            if (m_swRunning) { m_swAccumMs += m_swElapsed.elapsed(); m_swRunning = false; m_swStartBtn->setText(QStringLiteral("Resume")); }
            else { m_swElapsed.start(); m_swRunning = true; m_swStartBtn->setText(QStringLiteral("Pause")); }
            updateTimerCadence();
        });
        connect(lapBtn, &QAbstractButton::clicked, this, [this]() {
            qint64 ms = m_swAccumMs + (m_swRunning ? m_swElapsed.elapsed() : 0);
            m_laps->insertItem(0, QStringLiteral("Lap %1  ·  %2").arg(m_laps->count() + 1).arg(formatMs(ms)));
        });
        connect(rstBtn, &QAbstractButton::clicked, this, [this]() {
            m_swRunning = false; m_swAccumMs = 0; m_swStartBtn->setText(QStringLiteral("Start"));
            m_laps->clear(); m_swDial->setState(0.0, QStringLiteral("00:00.0"));
            updateTimerCadence();
        });
        return w;
    }

    QWidget *buildTimerTab() {
        auto *w = new QWidget();
        auto *l = new QVBoxLayout(w);
        l->setSpacing(14);
        m_tmDial = new RadialDial(w);
        m_tmDial->setState(1.0, QStringLiteral("05:00"));
        l->addWidget(m_tmDial, 0, Qt::AlignCenter);

        auto *pick = new QHBoxLayout();
        pick->setSpacing(8);
        pick->addStretch(1);
        m_tmMin = new QSpinBox(w); m_tmMin->setRange(0, 180); m_tmMin->setValue(5); m_tmMin->setSuffix(QStringLiteral(" min"));
        m_tmSec = new QSpinBox(w); m_tmSec->setRange(0, 59);  m_tmSec->setValue(0); m_tmSec->setSuffix(QStringLiteral(" sec"));
        pick->addWidget(m_tmMin); pick->addWidget(m_tmSec);
        pick->addStretch(1);
        l->addLayout(pick);

        auto *btns = new QHBoxLayout();
        btns->setSpacing(8);
        btns->addStretch(1);
        auto *startBtn = new Velqi::Button(QStringLiteral("Start timer"), Velqi::Button::Filled, w);
        auto *stopBtn  = new Velqi::Button(QStringLiteral("Reset"), Velqi::Button::Tonal, w);
        btns->addWidget(startBtn); btns->addWidget(stopBtn);
        btns->addStretch(1);
        l->addLayout(btns);
        l->addStretch(1);

        connect(startBtn, &QAbstractButton::clicked, this, [this]() {
            m_tmTotalSec = m_tmMin->value() * 60 + m_tmSec->value();
            if (m_tmTotalSec > 0) { m_tmEnd = QDateTime::currentDateTime().addSecs(m_tmTotalSec); m_tmRunning = true; updateTimerCadence(); }
        });
        connect(stopBtn, &QAbstractButton::clicked, this, [this]() {
            m_tmRunning = false;
            updateTimerCadence();
            m_tmDial->setState(1.0, QStringLiteral("%1:%2").arg(m_tmMin->value(), 2, 10, QLatin1Char('0')).arg(m_tmSec->value(), 2, 10, QLatin1Char('0')));
        });
        return w;
    }

    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        m_dateLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(p.onSurfaceVariant.name()));
    }

    static QString formatMs(qint64 ms) {
        qint64 tenths = (ms / 100) % 10;
        qint64 secs = (ms / 1000) % 60;
        qint64 mins = (ms / 60000);
        return QStringLiteral("%1:%2.%3").arg(mins, 2, 10, QLatin1Char('0')).arg(secs, 2, 10, QLatin1Char('0')).arg(tenths);
    }

    void onTick() {
        const auto now = QDateTime::currentDateTime();
        if (m_windowActive && m_stack->currentIndex() == 0) {
            m_timeLbl->setText(now.toString(QStringLiteral("HH:mm:ss")));
            m_dateLbl->setText(now.toString(QStringLiteral("dddd, MMMM d")));
            m_analog->update();
        }

        const QString hhmm = now.toString(QStringLiteral("HH:mm"));
        if (hhmm != m_lastAlarmMin) {
            for (const auto &a : m_alarms) {
                if (a.enabled && a.time == hhmm) {
                    m_lastAlarmMin = hhmm;
                    Velqi::Ipc::notify(QStringLiteral("Clock"), QStringLiteral("Alarm: ") + a.label, a.time, QStringLiteral("clock"));
                }
            }
        }
        if (m_swRunning && m_windowActive && m_stack->currentIndex() == 2) {
            qint64 ms = m_swAccumMs + m_swElapsed.elapsed();
            m_swDial->setState((ms % 60000) / 60000.0, formatMs(ms));
        }
        if (m_tmRunning) {
            qint64 rem = QDateTime::currentDateTime().secsTo(m_tmEnd);
            if (rem <= 0) {
                m_tmRunning = false;
                m_tmDial->setState(0.0, QStringLiteral("00:00"));
                Velqi::Ipc::notify(QStringLiteral("Clock"), QStringLiteral("Timer finished"), QStringLiteral("Countdown complete."), QStringLiteral("clock"));
                updateTimerCadence();
            } else if (m_windowActive && m_stack->currentIndex() == 3) {
                m_tmDial->setState(double(rem) / qMax(1, m_tmTotalSec),
                                   QStringLiteral("%1:%2").arg(rem / 60, 2, 10, QLatin1Char('0')).arg(rem % 60, 2, 10, QLatin1Char('0')));
            }
        }
    }

    struct AlarmEntry { QString time; QString label; bool enabled; };
    void loadAlarms() {
        QSettings s(QDir::homePath() + QStringLiteral("/.config/velqi/alarms.conf"), QSettings::IniFormat);
        int n = s.beginReadArray(QStringLiteral("alarms"));
        for (int i = 0; i < n; ++i) {
            s.setArrayIndex(i);
            m_alarms.append({s.value("time").toString(), s.value("label").toString(), s.value("enabled", true).toBool()});
        }
        s.endArray();
        refreshAlarmList();
    }
    void saveAlarms() {
        QSettings s(QDir::homePath() + QStringLiteral("/.config/velqi/alarms.conf"), QSettings::IniFormat);
        s.beginWriteArray(QStringLiteral("alarms"));
        for (int i = 0; i < m_alarms.size(); ++i) {
            s.setArrayIndex(i);
            s.setValue("time", m_alarms[i].time); s.setValue("label", m_alarms[i].label); s.setValue("enabled", m_alarms[i].enabled);
        }
        s.endArray();
    }
    void refreshAlarmList() {
        m_alarmList->clear();
        for (const auto &a : m_alarms) m_alarmList->addItem(QStringLiteral("%1   —   %2").arg(a.time, a.label));
    }

    QComboBox *m_modes=nullptr;
    QBoxLayout *m_face=nullptr;
    void resizeEvent(QResizeEvent *e) override {
        Velqi::Window::resizeEvent(e);
        if(!m_face) return;
        bool compact=width()<620;
        m_modes->setVisible(width()<440);
        m_seg->setVisible(width()>=440);
        m_face->setDirection(compact?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);
        const int diameter = qBound(116, height()-154, 224);
        m_analog->setFixedSize(diameter, diameter);
        m_analog->setVisible(!compact || height()>590);
        auto font=m_timeLbl->font();
        font.setPixelSize(compact?38:52);
        m_timeLbl->setFont(font);
    }
    Velqi::SegmentedControl *m_seg = nullptr;
    QStackedWidget *m_stack = nullptr;
    PrecisionAnalogClock *m_analog = nullptr;
    QLabel *m_timeLbl = nullptr;
    QLabel *m_dateLbl = nullptr;
    Velqi::Chip *m_tzChip = nullptr;
    QList<AlarmEntry> m_alarms;
    QListWidget *m_alarmList = nullptr;
    QString m_lastAlarmMin;
    QTimer *m_tick = nullptr;
    bool m_windowActive = true;

    RadialDial *m_swDial = nullptr;
    Velqi::Button *m_swStartBtn = nullptr;
    QListWidget *m_laps = nullptr;
    QElapsedTimer m_swElapsed;
    qint64 m_swAccumMs = 0;
    bool m_swRunning = false;

    RadialDial *m_tmDial = nullptr;
    QSpinBox *m_tmMin = nullptr;
    QSpinBox *m_tmSec = nullptr;
    QDateTime m_tmEnd;
    int m_tmTotalSec = 300;
    bool m_tmRunning = false;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-clock"));
    ClockWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
