/**
 * @file main.cpp
 * @brief Пример использования QMountManager
 */

#include <QApplication>
#include <QMainWindow>
#include <QPushButton>
#include <QVBoxLayout>
#include <QTextEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QLabel>
#include <QHBoxLayout>
#include <QStatusBar>
#include <QComboBox>
#include <QMenu>
#include <QAction>
#include <QInputDialog>
#include <QDebug>
#include "qmountmanager.h"

class MountDemoWindow : public QMainWindow {
    Q_OBJECT

public:
    MountDemoWindow(QWidget* parent = nullptr) 
        : QMainWindow(parent) 
    {
        setupUi();
        // Сначала создаем менеджер
        m_manager = new QMountManager(this);
        // Потом настраиваем соединения
        setupConnections();
        // Обновляем список
        updateMountList();
        
        statusBar()->showMessage("Ready");
    }

private slots:
    void onMount() {
        QString source = m_deviceCombo->currentText();
        if (source.isEmpty()) {
            QMessageBox::warning(this, "Error", "Please select a device");
            return;
        }
        
        QString target = "/mnt/" + source.split("/").last();
        QString fstype = "auto";
        QString options = "rw,noatime";
        
        m_manager->mount(source, target, fstype, options);
    }
    
    void onUnmount() {
        QListWidgetItem* item = m_mountList->currentItem();
        if (!item) {
            QMessageBox::warning(this, "Error", "Please select a mount point");
            return;
        }
        
        QString target = item->text().split("|")[1].trimmed();
        m_manager->unmount(target, false, false);
    }
    
    void onRefresh() {
        m_manager->refreshMounts();
        updateMountList();
    }
    
    void onMountFinished(const QString& target, const QString& source) {
        m_log->append(QString("✓ Mounted: %1 -> %2").arg(source).arg(target));
        statusBar()->showMessage(QString("Mounted %1 to %2").arg(source).arg(target), 3000);
        updateMountList();
    }
    
    void onMountError(const QString& target, int errorCode, const QString& errorMsg) {
        m_log->append(QString("✗ Mount error: %1 (code: %2)").arg(errorMsg).arg(errorCode));
        statusBar()->showMessage(QString("Error: %1").arg(errorMsg), 5000);
        QMessageBox::warning(this, "Mount Error", 
                            QString("Failed to mount %1\n\n%2").arg(target).arg(errorMsg));
    }
    
    void onUnmountFinished(const QString& target) {
        m_log->append(QString("✓ Unmounted: %1").arg(target));
        statusBar()->showMessage(QString("Unmounted %1").arg(target), 3000);
        updateMountList();
    }
    
    void onUnmountError(const QString& target, int errorCode, const QString& errorMsg) {
        m_log->append(QString("✗ Unmount error: %1 (code: %2)").arg(errorMsg).arg(errorCode));
        statusBar()->showMessage(QString("Error: %1").arg(errorMsg), 5000);
        QMessageBox::warning(this, "Unmount Error", 
                            QString("Failed to unmount %1\n\n%2").arg(target).arg(errorMsg));
    }
    
    void onProgress(const QString& target, int progress, const QString& status) {
        m_log->append(QString("Progress %1%: %2 - %3").arg(progress).arg(target).arg(status));
        statusBar()->showMessage(QString("%1: %2% - %3").arg(target).arg(progress).arg(status), 2000);
    }
    
    void showContextMenu(const QPoint& pos) {
        QMenu menu(this);
        QAction* unmountAction = menu.addAction("Unmount");
        QAction* refreshAction = menu.addAction("Refresh");
        QAction* infoAction = menu.addAction("Info");
        QAction* remountAction = menu.addAction("Remount with options...");
        
        QAction* selected = menu.exec(m_mountList->mapToGlobal(pos));
        if (!selected) return;
        
        QListWidgetItem* item = m_mountList->itemAt(pos);
        if (!item) return;
        
        QString target = item->text().split("|")[1].trimmed();
        
        if (selected == unmountAction) {
            m_manager->unmount(target, false, false);
        } else if (selected == refreshAction) {
            onRefresh();
        } else if (selected == infoAction) {
            showMountInfo(target);
        } else if (selected == remountAction) {
            QString newOptions = QInputDialog::getText(this, "Remount", 
                "Enter new mount options:", QLineEdit::Normal, 
                "rw,noatime");
            if (!newOptions.isEmpty()) {
                m_manager->remount(target, newOptions);
            }
        }
    }

private:
    void showMountInfo(const QString& target) {
        auto info = m_manager->getMountInfo(target);
        QString msg = QString("📁 Mount Information\n"
                             "═══════════════════════\n\n"
                             "Device:    %1\n"
                             "Mount:     %2\n"
                             "Type:      %3\n"
                             "Options:   %4\n"
                             "Size:      %5\n"
                             "Used:      %6 (%7%)\n"
                             "Available: %8\n"
                             "Read-only: %9\n"
                             "Network:   %10")
                     .arg(info.source)
                     .arg(info.target)
                     .arg(info.fstype)
                     .arg(info.options)
                     .arg(info.sizeHuman())
                     .arg(info.usedHuman())
                     .arg(info.usagePercent())
                     .arg(info.availableHuman())
                     .arg(info.isReadOnly ? "Yes" : "No")
                     .arg(info.isNetwork ? "Yes" : "No");
        
        QMessageBox::information(this, "Mount Information", msg);
    }
    
    void setupUi() {
        setWindowTitle("Mount Manager");
        resize(700, 500);
        
        auto* centralWidget = new QWidget(this);
        auto* layout = new QVBoxLayout(centralWidget);
        
        layout->addWidget(new QLabel("📂 Mounted Filesystems:"));
        m_mountList = new QListWidget(this);
        m_mountList->setContextMenuPolicy(Qt::CustomContextMenu);
        layout->addWidget(m_mountList);
        
        auto* deviceLayout = new QHBoxLayout();
        deviceLayout->addWidget(new QLabel("💾 Device:"));
        m_deviceCombo = new QComboBox(this);
        m_deviceCombo->setEditable(true);
        m_deviceCombo->addItem("/dev/sdb1");
        m_deviceCombo->addItem("/dev/sdc1");
        m_deviceCombo->addItem("/dev/sdd1");
        m_deviceCombo->addItem("/dev/nvme0n1p1");
        deviceLayout->addWidget(m_deviceCombo);
        
        m_mountBtn = new QPushButton("🔌 Mount", this);
        m_unmountBtn = new QPushButton("🔌 Unmount", this);
        m_refreshBtn = new QPushButton("🔄 Refresh", this);
        
        deviceLayout->addWidget(m_mountBtn);
        deviceLayout->addWidget(m_unmountBtn);
        deviceLayout->addWidget(m_refreshBtn);
        layout->addLayout(deviceLayout);
        
        layout->addWidget(new QLabel("📋 Log:"));
        m_log = new QTextEdit(this);
        m_log->setReadOnly(true);
        m_log->setMaximumHeight(150);
        layout->addWidget(m_log);
        
        setCentralWidget(centralWidget);
        statusBar()->showMessage("Ready");
    }
    
    void setupConnections() {
        // Проверяем, что менеджер создан
        if (!m_manager) {
            qWarning() << "Manager is null, connections skipped";
            return;
        }
        
        // Подключаем кнопки
        connect(m_mountBtn, &QPushButton::clicked, this, &MountDemoWindow::onMount);
        connect(m_unmountBtn, &QPushButton::clicked, this, &MountDemoWindow::onUnmount);
        connect(m_refreshBtn, &QPushButton::clicked, this, &MountDemoWindow::onRefresh);
        
        connect(m_mountList, &QListWidget::customContextMenuRequested,
                this, &MountDemoWindow::showContextMenu);
        
        // Подключаем сигналы менеджера
        connect(m_manager, &QMountManager::mountFinished, 
                this, &MountDemoWindow::onMountFinished);
        connect(m_manager, &QMountManager::mountError, 
                this, &MountDemoWindow::onMountError);
        connect(m_manager, &QMountManager::unmountFinished, 
                this, &MountDemoWindow::onUnmountFinished);
        connect(m_manager, &QMountManager::unmountError, 
                this, &MountDemoWindow::onUnmountError);
        connect(m_manager, &QMountManager::progress, 
                this, &MountDemoWindow::onProgress);
        connect(m_manager, &QMountManager::mountsChanged, 
                this, &MountDemoWindow::updateMountList);
        
        qDebug() << "Connections established successfully";
    }
    
    void updateMountList() {
        if (!m_manager) return;
        
        m_mountList->clear();
        auto mounts = m_manager->getAllMounts();
        
        std::sort(mounts.begin(), mounts.end(), 
            [](const QMountInfo& a, const QMountInfo& b) {
                return a.target < b.target;
            });
        
        for (const auto& mount : mounts) {
            QString text = QString("%1 | %2 | %3 | %4")
                          .arg(mount.source, -15)
                          .arg(mount.target, -20)
                          .arg(mount.fstype, -10)
                          .arg(mount.usagePercent() > 0 ? 
                               QString("%1% used").arg(mount.usagePercent()) : 
                               "n/a");
            m_mountList->addItem(text);
        }
        
        m_log->append(QString("🔄 Refreshed: %1 mounts found").arg(mounts.size()));
    }

    QMountManager* m_manager = nullptr;
    QListWidget* m_mountList = nullptr;
    QComboBox* m_deviceCombo = nullptr;
    QPushButton* m_mountBtn = nullptr;
    QPushButton* m_unmountBtn = nullptr;
    QPushButton* m_refreshBtn = nullptr;
    QTextEdit* m_log = nullptr;
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Mount Manager");
    app.setApplicationVersion("1.0.0");
    app.setStyle("Fusion");
    
    MountDemoWindow window;
    window.show();
    
    return app.exec();
}

#include "main.moc"