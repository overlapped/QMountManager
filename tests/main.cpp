/**
 * @file main.cpp
 * @brief Пример использования QMountManager
 */

#include <QApplication>
#include <QPushButton>
#include <QVBoxLayout>
#include <QTextEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QLabel>
#include <QHBoxLayout>
#include <QDebug>
#include "qmountmanager.h"

class MountDemoWindow : public QWidget {
    Q_OBJECT

public:
    MountDemoWindow(QWidget* parent = nullptr) : QWidget(parent) {
        setupUi();
        // Сначала создаем менеджер
        m_manager = new QMountManager(this);
        // Потом настраиваем соединения
        setupConnections();
        // Обновляем список
        updateMountList();
    }

private slots:
    void onMount() {
        QString source = "/dev/sdb1";
        QString target = "/mnt/usb";
        QString fstype = "auto";
        QString options = "rw,noatime";
        
        m_manager->mount(source, target, fstype, options);
    }
    
    void onUnmount() {
        // Находим первую USB-флешку в списке и размонтируем её
        auto mounts = m_manager->getAllMounts();
        for (const auto& mount : mounts) {
            if (mount.source.contains("sd") && mount.source != "/dev/nvme0n1p6") {
                m_manager->unmount(mount.target, false, false);
                return;
            }
        }
        // Если не нашли, размонтируем /mnt/usb
        m_manager->unmount("/mnt/usb", false, false);
    }
    
    void onRefresh() {
        m_manager->refreshMounts();
        updateMountList();
    }
    
    void onMountFinished(const QString& target, const QString& source) {
        m_log->append(QString("✓ Mounted: %1 -> %2").arg(source).arg(target));
        updateMountList();
    }
    
    void onMountError(const QString& target, int errorCode, const QString& errorMsg) {
        m_log->append(QString("✗ Mount error: %1 (code: %2)").arg(errorMsg).arg(errorCode));
        QMessageBox::warning(this, "Mount Error", 
                            QString("Failed to mount %1\n\n%2").arg(target).arg(errorMsg));
    }
    
    void onUnmountFinished(const QString& target) {
        m_log->append(QString("✓ Unmounted: %1").arg(target));
        updateMountList();
    }
    
    void onUnmountError(const QString& target, int errorCode, const QString& errorMsg) {
        m_log->append(QString("✗ Unmount error: %1 (code: %2)").arg(errorMsg).arg(errorCode));
        QMessageBox::warning(this, "Unmount Error", 
                            QString("Failed to unmount %1\n\n%2").arg(target).arg(errorMsg));
    }
    
    void onProgress(const QString& target, int progress, const QString& status) {
        m_log->append(QString("Progress %1%: %2 - %3").arg(progress).arg(target).arg(status));
    }

private:
    void setupUi() {
        setWindowTitle("Mount Manager Demo");
        resize(600, 400);
        
        auto* layout = new QVBoxLayout(this);
        
        m_mountList = new QListWidget(this);
        layout->addWidget(new QLabel("Mounted Filesystems:"));
        layout->addWidget(m_mountList);
        
        auto* btnLayout = new QHBoxLayout();
        m_mountBtn = new QPushButton("Mount USB (/dev/sdb1)", this);
        m_unmountBtn = new QPushButton("Unmount USB", this);
        m_refreshBtn = new QPushButton("Refresh", this);
        
        btnLayout->addWidget(m_mountBtn);
        btnLayout->addWidget(m_unmountBtn);
        btnLayout->addWidget(m_refreshBtn);
        layout->addLayout(btnLayout);
        
        m_log = new QTextEdit(this);
        m_log->setReadOnly(true);
        m_log->setMaximumHeight(150);
        layout->addWidget(new QLabel("Log:"));
        layout->addWidget(m_log);
    }
    
    void setupConnections() {
        // Проверяем, что менеджер создан
        if (!m_manager) {
            qWarning() << "Manager is null, connections skipped";
            return;
        }
        
        connect(m_mountBtn, &QPushButton::clicked, this, &MountDemoWindow::onMount);
        connect(m_unmountBtn, &QPushButton::clicked, this, &MountDemoWindow::onUnmount);
        connect(m_refreshBtn, &QPushButton::clicked, this, &MountDemoWindow::onRefresh);
        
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
        
        // Сортируем по точке монтирования
        std::sort(mounts.begin(), mounts.end(), 
            [](const QMountInfo& a, const QMountInfo& b) {
                return a.target < b.target;
            });
        
        for (const auto& mount : mounts) {
            QString text = QString("%1  |  %2  |  %3  |  %4")
                          .arg(mount.source, -15)
                          .arg(mount.target, -20)
                          .arg(mount.fstype, -10)
                          .arg(mount.usagePercent() > 0 ? 
                               QString("%1% used").arg(mount.usagePercent()) : 
                               "n/a");
            m_mountList->addItem(text);
        }
        
        m_log->append(QString("Refreshed: %1 mounts found").arg(mounts.size()));
    }

    QMountManager* m_manager = nullptr;
    QListWidget* m_mountList = nullptr;
    QPushButton* m_mountBtn = nullptr;
    QPushButton* m_unmountBtn = nullptr;
    QPushButton* m_refreshBtn = nullptr;
    QTextEdit* m_log = nullptr;
};

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    
    // Устанавливаем стиль для лучшего отображения
    app.setStyle("Fusion");
    
    MountDemoWindow window;
    window.show();
    
    return app.exec();
}

#include "main.moc"