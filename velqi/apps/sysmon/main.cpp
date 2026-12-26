#include "VelqiIcon.h"
#include "VelqiPerformance.h"
#include "VelqiPlatform.h"
#include "VelqiTheme.h"
#include "VelqiWidgets.h"
#include "VelqiWindow.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QStackedWidget>
#include <QStorageInfo>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <deque>
#include <signal.h>

class TelemetryGraph : public QWidget {
    Q_OBJECT
public:
    TelemetryGraph(const QString &title, const QString &icon, QWidget *parent = nullptr)
        : QWidget(parent), m_title(title), m_icon(icon) {
        setMinimumHeight(190);
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, QOverload<>::of(&QWidget::update));
    }

    void setAccentRole(bool secondary) { m_useTertiary = secondary; }
    void push(double pct, const QString &bigStat, const QString &detail) {
        m_vals.push_back(qBound(0.0, pct, 100.0));
        while (m_vals.size() > 60) m_vals.pop_front();
        m_bigStat = bigStat;
        m_detail = detail;
        if (isVisible())
            update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter pt(this);
        pt.setRenderHint(QPainter::Antialiasing, Velqi::Performance::instance().settings().antialiasing);
        const auto &p = Velqi::Theme::instance().palette();
        const QColor accent = m_useTertiary ? p.tertiary : p.primary;

        pt.setPen(QPen(p.outlineVariant, 1.0));
        pt.setBrush(p.surfaceContainerLow);
        pt.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);

        pt.drawPixmap(16, 17, Velqi::Icon::pixmap(m_icon, 18, p.onSurfaceVariant));

        pt.setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
        pt.setPen(p.onSurface);
        pt.drawText(QRect(42, 14, 200, 20), Qt::AlignLeft | Qt::AlignVCenter, m_title);

        pt.setFont(Velqi::Theme::instance().font(Velqi::TypeRole::LabelMedium));
        pt.setPen(p.onSurfaceVariant);
        pt.drawText(QRect(42, 34, 250, 16), Qt::AlignLeft | Qt::AlignVCenter, m_detail);

        pt.setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        pt.setPen(accent);
        pt.drawText(QRect(16, 12, width() - 32, 34), Qt::AlignRight | Qt::AlignVCenter, m_bigStat);

        QRectF plot(16, 62, width() - 32, height() - 78);
        QColor gridCol = p.outlineVariant;
        gridCol.setAlpha(110);
        pt.setPen(QPen(gridCol, 1.0, Qt::DashLine));
        for (int g = 1; g <= 3; ++g) {
            qreal gy = plot.top() + plot.height() * g / 4.0;
            pt.drawLine(QPointF(plot.left(), gy), QPointF(plot.right(), gy));
        }

        if (m_vals.size() < 2) return;
        QPainterPath line, area;
        QList<QPointF> pts;
        pts.reserve(int(m_vals.size()));
        const double denom = double(qMax<size_t>(2, m_vals.size()) - 1);
        for (size_t i = 0; i < m_vals.size(); ++i) {
            qreal x = plot.left() + plot.width() * double(i) / denom;
            qreal y = plot.bottom() - plot.height() * qMax(1.5, m_vals[i]) / 100.0;
            pts.append(QPointF(x, y));
        }
        line.moveTo(pts.first());
        area.moveTo(pts.first().x(), plot.bottom());
        area.lineTo(pts.first());
        for (int i = 1; i < pts.size(); ++i) {
            QPointF mid = (pts[i - 1] + pts[i]) * 0.5;
            line.quadTo(pts[i - 1], mid);
            area.quadTo(pts[i - 1], mid);
        }
        line.lineTo(pts.last());
        area.lineTo(pts.last());
        area.lineTo(pts.last().x(), plot.bottom());
        area.closeSubpath();

        QLinearGradient grad(0, plot.top(), 0, plot.bottom());
        QColor topC = accent; topC.setAlpha(68);
        QColor botC = accent; botC.setAlpha(4);
        grad.setColorAt(0.0, topC);
        grad.setColorAt(1.0, botC);
        pt.fillPath(area, grad);

        pt.setPen(QPen(accent, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        pt.drawPath(line);

        pt.setPen(Qt::NoPen);
        pt.setBrush(accent);
        pt.drawEllipse(pts.last(), 3.8, 3.8);
    }

private:
    QString m_title, m_icon, m_bigStat = QStringLiteral("0%"), m_detail;
    bool m_useTertiary = false;
    std::deque<double> m_vals;
};

class SysMonWindow : public Velqi::Window {
    Q_OBJECT
public:
    SysMonWindow()
        : Velqi::Window(QStringLiteral("System Monitor"), QStringLiteral("sysmon"), QSize(880, 580)) {
        m_seg = new Velqi::SegmentedControl({QStringLiteral("Resources"), QStringLiteral("Processes")}, this);
        m_seg->setFixedSize(200, 30);
        headerExtraLayout()->addStretch(1);
        headerExtraLayout()->addWidget(m_seg);
        headerExtraLayout()->addStretch(1);

        auto *root = new QVBoxLayout(contentWidget());
        root->setContentsMargins(20, 16, 20, 18);

        m_stack = new QStackedWidget(contentWidget());
        m_stack->addWidget(buildResourcesPage());
        m_stack->addWidget(buildProcessesPage());
        root->addWidget(m_stack, 1);

        connect(m_seg, &Velqi::SegmentedControl::currentChanged, this, [this](int idx) {
            m_stack->setCurrentIndex(idx);
            if (idx == 1) refreshProcesses();
        });

        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, &SysMonWindow::sampleAll);
        connect(&Velqi::Performance::instance(), &Velqi::Performance::changed, this, [this]() {
            if (m_timer->isActive())
                m_timer->setInterval(Velqi::Performance::instance().settings().sysmonIntervalMs);
        });
        m_netElapsed.start();
        m_timer->start(Velqi::Performance::instance().settings().sysmonIntervalMs);
        sampleAll();
        connect(&Velqi::Theme::instance(), &Velqi::Theme::changed, this, &SysMonWindow::applyTheme);
        applyTheme();
    }

protected:
    void onVisibilityChanged(bool active) override {
        if (!m_timer) return;
        if (active) {
            m_timer->start(Velqi::Performance::instance().settings().sysmonIntervalMs);
            sampleAll();
        } else {
            m_timer->stop();
        }
    }

private:
    QBoxLayout *m_top = nullptr, *m_bottom = nullptr;
    void resizeEvent(QResizeEvent *e) override {
        Velqi::Window::resizeEvent(e);
        for (auto *row : {m_top,m_bottom}) if (row)
            row->setDirection(width()<720 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    }

    QWidget *buildResourcesPage() {
        auto *w = new QWidget();
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(12);

        auto *top = new QHBoxLayout();
        top->setSpacing(12);
        m_top = top;
        m_cpuGraph = new TelemetryGraph(QStringLiteral("Processor"), QStringLiteral("cpu"), w);
        m_memGraph = new TelemetryGraph(QStringLiteral("Memory"), QStringLiteral("memory"), w);
        m_memGraph->setAccentRole(true);
        top->addWidget(m_cpuGraph, 1);
        top->addWidget(m_memGraph, 1);
        l->addLayout(top, 2);

        auto *bot = new QHBoxLayout();
        bot->setSpacing(12);
        m_bottom = bot;

        auto *diskCard = new Velqi::Surface(Velqi::Surface::Low, 12, w);
        diskCard->setBordered(true);
        auto *dl = new QVBoxLayout(diskCard);
        dl->setContentsMargins(18, 16, 18, 16);
        dl->setSpacing(4);
        auto *dh = new QLabel(QStringLiteral("Storage"), diskCard);
        dh->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
        m_diskBig = new QLabel(QStringLiteral("—"), diskCard);
        m_diskBig->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        m_diskSub = new QLabel(diskCard);
        dl->addWidget(dh);
        dl->addWidget(m_diskBig);
        dl->addWidget(m_diskSub);
        bot->addWidget(diskCard, 1);

        auto *netCard = new Velqi::Surface(Velqi::Surface::Low, 12, w);
        netCard->setBordered(true);
        auto *nl = new QVBoxLayout(netCard);
        nl->setContentsMargins(18, 16, 18, 16);
        nl->setSpacing(4);
        auto *nh = new QLabel(QStringLiteral("Network"), netCard);
        nh->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::TitleMedium));
        m_netBig = new QLabel(QStringLiteral("↓ 0.0 KB/s   ↑ 0.0 KB/s"), netCard);
        m_netBig->setFont(Velqi::Theme::instance().font(Velqi::TypeRole::HeadlineLarge));
        m_netSub = new QLabel(QStringLiteral("Active network interface throughput"), netCard);
        for (auto *label : {m_netBig,m_netSub,m_diskBig,m_diskSub}) label->setWordWrap(true);
        nl->addWidget(nh);
        nl->addWidget(m_netBig);
        nl->addWidget(m_netSub);
        bot->addWidget(netCard, 1);

        l->addLayout(bot, 1);
        return w;
    }

    QWidget *buildProcessesPage() {
        auto *w = new QWidget();
        auto *l = new QVBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(10);

        auto *bar = new QHBoxLayout();
        bar->setSpacing(8);
        m_search = new Velqi::SearchBar(QStringLiteral("Filter processes..."), w);
        auto *termBtn = new Velqi::Button(QStringLiteral("End process"), Velqi::Button::Tonal, w);
        auto *killBtn = new Velqi::Button(QStringLiteral("Force kill"), Velqi::Button::Danger, w);
        connect(m_search, &Velqi::SearchBar::textChanged, this, &SysMonWindow::refreshProcesses);
        connect(termBtn, &QAbstractButton::clicked, this, [this]() { signalSelected(SIGTERM); });
        connect(killBtn, &QAbstractButton::clicked, this, [this]() { signalSelected(SIGKILL); });
        bar->addWidget(m_search, 1);
        bar->addWidget(termBtn);
        bar->addWidget(killBtn);
        l->addLayout(bar);

        auto *sheet = new Velqi::Surface(Velqi::Surface::Low, 12, w);
        sheet->setBordered(true);
        auto *sl = new QVBoxLayout(sheet);
        sl->setContentsMargins(6, 4, 6, 6);
        m_table = new QTableWidget(0, 4, sheet);
        m_table->setHorizontalHeaderLabels({QStringLiteral("PID"), QStringLiteral("Process"),
                                            QStringLiteral("State"), QStringLiteral("Memory")});
        m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        m_table->setSelectionMode(QAbstractItemView::SingleSelection);
        m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_table->setAlternatingRowColors(true);
        m_table->verticalHeader()->setVisible(false);
        m_table->setShowGrid(false);
        Velqi::Platform::installTouchScroll(m_table);
        sl->addWidget(m_table);
        l->addWidget(sheet, 1);
        return w;
    }

    void applyTheme() {
        const auto &p = Velqi::Theme::instance().palette();
        m_diskSub->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
        m_netSub->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(p.onSurfaceVariant.name()));
    }

    void sampleAll() {
        const bool android = Velqi::Platform::instance().isAndroid();
        QFile sf(QStringLiteral("/proc/stat"));
        if (sf.open(QIODevice::ReadOnly)) {
            QString first = QString::fromUtf8(sf.readLine());
            QStringList toks = first.split(' ', Qt::SkipEmptyParts);
            if (toks.size() >= 5) {
                quint64 user = toks[1].toULongLong(), nice = toks[2].toULongLong(),
                        sys = toks[3].toULongLong(), idle = toks[4].toULongLong(),
                        iow = toks.value(5).toULongLong();
                quint64 tot = user + nice + sys + idle + iow;
                quint64 idl = idle + iow;
                double cpuPct = 0.0;
                if (m_prevCpuTot > 0 && tot > m_prevCpuTot)
                    cpuPct = 100.0 * double((tot - m_prevCpuTot) - (idl - m_prevCpuIdle)) / double(tot - m_prevCpuTot);
                m_prevCpuTot = tot; m_prevCpuIdle = idl;
                m_cpuGraph->push(cpuPct, QStringLiteral("%1%").arg(cpuPct, 0, 'f', 1),
                                 android ? QStringLiteral("Android host CPU load (accessible)")
                                         : QStringLiteral("System and user load"));
            }
        } else if (android) {
            m_cpuGraph->push(0.0, QStringLiteral("N/A"),
                             QStringLiteral("Global /proc/stat restricted by Android SELinux"));
        }

        QFile mf(QStringLiteral("/proc/meminfo"));
        if (mf.open(QIODevice::ReadOnly)) {
            quint64 totalKb = 0, availKb = 0;
            for (const QByteArray &line : mf.read(2048).split('\n')) {
                if (line.startsWith("MemTotal:"))
                    totalKb = line.simplified().split(' ').value(1).toULongLong();
                else if (line.startsWith("MemAvailable:")) {
                    availKb = line.simplified().split(' ').value(1).toULongLong();
                    break;
                }
            }
            if (totalKb > 0) {
                quint64 usedKb = (totalKb > availKb) ? (totalKb - availKb) : 0;
                double pct = 100.0 * double(usedKb) / double(totalKb);
                m_memGraph->push(pct, QStringLiteral("%1%").arg(pct, 0, 'f', 0),
                                 QStringLiteral("%1 %2 MB of %3 MB used")
                                     .arg(android ? QStringLiteral("Host RAM:") : QString(),
                                          QString::number(usedKb / 1024),
                                          QString::number(totalKb / 1024)).trimmed());
            }
        }

        if (m_diskTick % 5 == 0) {
            QStorageInfo st(android ? QDir::homePath() : QStringLiteral("/"));
            double freeGb = st.bytesAvailable() / (1024.0 * 1024.0 * 1024.0);
            double totGb  = st.bytesTotal() / (1024.0 * 1024.0 * 1024.0);
            m_diskBig->setText(QStringLiteral("%1 GB free").arg(freeGb, 0, 'f', 1));
            m_diskSub->setText(QStringLiteral("%1%2 GB used of %3 GB total")
                .arg(android ? QStringLiteral("Velqi Home · ") : QString())
                .arg(totGb - freeGb, 0, 'f', 1).arg(totGb, 0, 'f', 1));
        }
        ++m_diskTick;

        QFile nf(QStringLiteral("/proc/net/dev"));
        if (nf.open(QIODevice::ReadOnly)) {
            quint64 rx = 0, tx = 0;
            const QList<QByteArray> lines = nf.readAll().split('\n');
            for (int i = 2; i < lines.size(); ++i) {
                const QByteArray &ln = lines[i];
                int colon = ln.indexOf(':');
                if (colon < 0) continue;
                if (ln.left(colon).trimmed() == "lo") continue;
                const QList<QByteArray> cols = ln.mid(colon + 1).simplified().split(' ');
                if (cols.size() >= 9) { rx += cols[0].toULongLong(); tx += cols[8].toULongLong(); }
            }
            const double sec = qMax(0.2, m_netElapsed.restart() / 1000.0);
            if (m_prevRx > 0 || m_prevTx > 0) {
                double rxKb = (rx >= m_prevRx ? (rx - m_prevRx) : 0) / (1024.0 * sec);
                double txKb = (tx >= m_prevTx ? (tx - m_prevTx) : 0) / (1024.0 * sec);
                m_netBig->setText(QStringLiteral("↓ %1 KB/s   ↑ %2 KB/s").arg(rxKb, 0, 'f', 1).arg(txKb, 0, 'f', 1));
            }
            m_prevRx = rx; m_prevTx = tx;
        } else if (android) {
            m_netBig->setText(QStringLiteral("Managed by Android"));
            m_netSub->setText(QStringLiteral("Per-interface /proc/net/dev restricted on Android"));
        }

        // Only scan /proc/<pid>/status when the Processes tab is visible!
        if (m_stack->currentIndex() == 1 && (++m_procTick % 2 == 1))
            refreshProcesses();
    }

    void refreshProcesses() {
        const QString filter = m_search->text().trimmed();
        int selPid = -1;
        if (m_table->currentRow() >= 0 && m_table->item(m_table->currentRow(), 0))
            selPid = m_table->item(m_table->currentRow(), 0)->text().toInt();

        struct ProcRow { int pid; QString name; QString state; qint64 rssKb; };
        QList<ProcRow> rows;
        for (const QString &entry : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            bool ok = false;
            int pid = entry.toInt(&ok);
            if (!ok) continue;
            QFile st(QStringLiteral("/proc/%1/status").arg(pid));
            if (!st.open(QIODevice::ReadOnly)) continue;
            ProcRow r{pid, {}, {}, 0};
            const QByteArray raw = st.read(1536);
            for (const QByteArray &ln : raw.split('\n')) {
                if (ln.startsWith("Name:")) r.name = QString::fromUtf8(ln.mid(5).trimmed());
                else if (ln.startsWith("State:")) r.state = QString::fromUtf8(ln.mid(6).trimmed().split(' ').value(0));
                else if (ln.startsWith("VmRSS:")) { r.rssKb = ln.mid(6).trimmed().split(' ').value(0).toLongLong(); break; }
            }
            if (!filter.isEmpty() && !r.name.contains(filter, Qt::CaseInsensitive) && !QString::number(pid).contains(filter))
                continue;
            rows.append(r);
        }
        std::sort(rows.begin(), rows.end(), [](const ProcRow &a, const ProcRow &b) { return a.rssKb > b.rssKb; });
        m_table->setUpdatesEnabled(false);
        m_table->setRowCount(rows.size());
        auto setCell = [this](int row, int col, const QString &txt) {
            QTableWidgetItem *it = m_table->item(row, col);
            if (!it) {
                it = new QTableWidgetItem(txt);
                m_table->setItem(row, col, it);
            } else if (it->text() != txt) {
                it->setText(txt);
            }
        };
        for (int i = 0; i < rows.size(); ++i) {
            setCell(i, 0, QString::number(rows[i].pid));
            setCell(i, 1, rows[i].name);
            setCell(i, 2, rows[i].state);
            setCell(i, 3, QStringLiteral("%1 MB").arg(rows[i].rssKb / 1024.0, 0, 'f', 1));
            if (rows[i].pid == selPid) m_table->selectRow(i);
        }
        m_table->setUpdatesEnabled(true);
    }

    void signalSelected(int sig) {
        int r = m_table->currentRow();
        if (r < 0 || !m_table->item(r, 0)) return;
        int pid = m_table->item(r, 0)->text().toInt();
        if (pid > 1) ::kill(pid, sig);
        refreshProcesses();
    }

    Velqi::SegmentedControl *m_seg = nullptr;
    QStackedWidget *m_stack = nullptr;
    TelemetryGraph *m_cpuGraph = nullptr;
    TelemetryGraph *m_memGraph = nullptr;
    QLabel *m_diskBig = nullptr;
    QLabel *m_diskSub = nullptr;
    QLabel *m_netBig = nullptr;
    QLabel *m_netSub = nullptr;
    Velqi::SearchBar *m_search = nullptr;
    QTableWidget *m_table = nullptr;
    QTimer *m_timer = nullptr;
    QElapsedTimer m_netElapsed;
    quint64 m_prevCpuTot = 0, m_prevCpuIdle = 0, m_prevRx = 0, m_prevTx = 0;
    int m_procTick = 0;
    int m_diskTick = 0;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("velqi-sysmon"));
    SysMonWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
