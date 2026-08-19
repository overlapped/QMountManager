#include <libmount/libmount.h>
#include <QDebug>
#include <QTimer>
#include <QFile>
#include <QDir>
#include <sys/statvfs.h>
#include <errno.h>

#include "qmountmanager.h"

MountWorker::MountWorker(QObject *parent)
    : QObject(parent)
{
    // Создаем отдельный контекст для рабочего потока
    // Это необходимо, так как libmount не является потокобезопасным
    m_workerContext = mnt_new_context();

    if (!m_workerContext)
    {
        qCritical() << "MountWorker: Failed to create context";
    }
    else
    {
        qDebug() << "MountWorker: Context created successfully";
    }
}

MountWorker::~MountWorker()
{
    if (m_workerContext)
    {
        mnt_free_context(m_workerContext);
        qDebug() << "MountWorker: Context freed";
    }
}

void MountWorker::doWork(const Task &task)
{
    qDebug() << "MountWorker::doWork:" << task.taskId << "type:" << task.type;

    emit progress(0, "Starting operation...");

    bool success = false;
    int errorCode = 0;
    QString errorMsg;

    // Выполняем задачу в зависимости от типа
    switch (task.type)
    {
        case Task::Mount:
            success = doMount(task, errorCode, errorMsg);
            break;

        case Task::Unmount:
            success = doUnmount(task, errorCode, errorMsg);
            break;

        case Task::Remount:
            success = doRemount(task, errorCode, errorMsg);
            break;

        default:
            errorMsg = "Unknown task type";
            errorCode = -1;
            success = false;
            break;
    }

    emit progress(100, success ? "Completed successfully" : "Failed: " + errorMsg);
    emit taskFinished(task, success, errorCode, errorMsg);

    qDebug() << "MountWorker::doWork finished:" << task.taskId
             << "success:" << success << "error:" << errorCode;
}

bool MountWorker::doMount(const Task &task, int &errorCode, QString &errorMsg)
{
    qDebug() << "MountWorker::doMount:" << task.source << "->" << task.target;

    if (!m_workerContext)
    {
        errorMsg = "Context not initialized";
        errorCode = -1;
        return false;
    }

    // Сбрасываем контекст перед использованием
    mnt_reset_context(m_workerContext);

    // Настраиваем параметры монтирования
    mnt_context_set_source(m_workerContext, task.source.toUtf8().constData());
    mnt_context_set_target(m_workerContext, task.target.toUtf8().constData());
    mnt_context_set_fstype(m_workerContext, task.fstype.toUtf8().constData());
    mnt_context_set_options(m_workerContext, task.options.toUtf8().constData());

    emit progress(50, "Executing mount...");

    // Выполняем монтирование
    int rc = mnt_context_mount(m_workerContext);

    if (rc == 0)
    {
        qDebug() << "MountWorker: Mount successful";
        return true;
    }
    else
    {
        char buf[256];
        errorCode = mnt_context_get_excode(m_workerContext, rc, buf, sizeof(buf));
        errorMsg = QString::fromUtf8(buf);

        if (errorMsg.isEmpty())
        {
            errorMsg = getErrorMessage(errorCode);
        }

        qWarning() << "MountWorker: Mount failed:" << errorMsg << "(code:" << errorCode << ")";
        return false;
    }
}

bool MountWorker::doUnmount(const Task &task, int &errorCode, QString &errorMsg)
{
    qDebug() << "MountWorker::doUnmount:" << task.target;

    if (!m_workerContext)
    {
        errorMsg = "Context not initialized";
        errorCode = -1;
        return false;
    }

    mnt_reset_context(m_workerContext);

    // Настраиваем параметры размонтирования
    if (task.force)
    {
        mnt_context_set_options(m_workerContext, "force");
    }

    if (task.lazy)
    {
        mnt_context_set_options(m_workerContext, "lazy");
    }

    mnt_context_set_target(m_workerContext, task.target.toUtf8().constData());

    emit progress(50, "Executing unmount...");

    // Выполняем размонтирование
    int rc = mnt_context_umount(m_workerContext);

    if (rc == 0)
    {
        qDebug() << "MountWorker: Unmount successful";
        return true;
    }
    else
    {
        char buf[256];
        errorCode = mnt_context_get_excode(m_workerContext, rc, buf, sizeof(buf));
        errorMsg = QString::fromUtf8(buf);

        if (errorMsg.isEmpty())
        {
            errorMsg = getErrorMessage(errorCode);
        }

        qWarning() << "MountWorker: Unmount failed:" << errorMsg << "(code:" << errorCode << ")";
        return false;
    }
}

bool MountWorker::doRemount(const Task &task, int &errorCode, QString &errorMsg)
{
    qDebug() << "MountWorker::doRemount:" << task.target << "with" << task.options;

    // Сначала размонтируем
    Task unmountTask = task;
    unmountTask.type = Task::Unmount;
    unmountTask.force = false;
    unmountTask.lazy = false;

    if (!doUnmount(unmountTask, errorCode, errorMsg))
    {
        return false;
    }

    // Затем монтируем с новыми опциями
    Task mountTask = task;
    mountTask.type = Task::Mount;

    return doMount(mountTask, errorCode, errorMsg);
}

QString MountWorker::getErrorMessage(int errorCode)
{
    switch (errorCode)
    {
        case EPERM:
            return "Operation not permitted (try with sudo)";

        case ENOENT:
            return "No such file or directory";

        case EIO:
            return "I/O error";

        case ENODEV:
            return "No such device";

        case ENOTBLK:
            return "Block device required";

        case EBUSY:
            return "Device or resource is busy";

        case EINVAL:
            return "Invalid argument";

        case EACCES:
            return "Permission denied";

        case EMFILE:
            return "Too many open files";

        case ENOTDIR:
            return "Not a directory";

        case EISDIR:
            return "Is a directory";

        case ENXIO:
            return "No such device or address";

        case ENOMEM:
            return "Out of memory";

        case EROFS:
            return "Read-only filesystem";

        case ETIMEDOUT:
            return "Operation timed out";

        default:
            return QString("Unknown error: %1").arg(errorCode);
    }
}

QMountManager::QMountManager(QObject *parent)
    : QObject(parent)
    , m_context(nullptr)
    , m_table(nullptr)
    , m_cache(nullptr)
{
    qDebug() << "QMountManager: Creating instance";

    // Создаем наблюдатель за изменениями /proc/mounts
    m_watcher = new QFileSystemWatcher(this);

    if (m_watcher->addPath("/proc/mounts"))
    {
        qDebug() << "QMountManager: Watching /proc/mounts";
    }
    else
    {
        qWarning() << "QMountManager: Cannot watch /proc/mounts";
    }

    connect(m_watcher, &QFileSystemWatcher::fileChanged,
            this, &QMountManager::onMountInfoChanged);

    // Создаем рабочий поток для асинхронных операций
    m_workerThread = new QThread(this);
    m_worker = new MountWorker();
    m_worker->moveToThread(m_workerThread);

    // Подключаем сигналы от рабочего
    connect(m_worker, &MountWorker::taskFinished,
            this, &QMountManager::onTaskFinished);
    connect(m_worker, &MountWorker::progress,
            this, &QMountManager::onProgress);

    // Запускаем поток
    m_workerThread->start();
    qDebug() << "QMountManager: Worker thread started";

    // Инициализируем
    initialize();
}

QMountManager::~QMountManager()
{
    qDebug() << "QMountManager: Destroying instance";

    // Останавливаем рабочий поток
    if (m_workerThread)
    {
        m_workerThread->quit();
        m_workerThread->wait();
        delete m_worker;
        delete m_workerThread;
    }

    // Освобождаем ресурсы libmount
    if (m_context)
    {
        mnt_free_context(m_context);
    }

    if (m_table)
    {
        mnt_unref_table(m_table);
    }

    if (m_cache)
    {
        mnt_unref_cache(m_cache);
    }

    qDebug() << "QMountManager: Destroyed";
}

bool QMountManager::initialize()
{
    if (m_initialized)
    {
        return true;
    }

    qDebug() << "QMountManager: Initializing...";

    // Создаем кэш
    m_cache = mnt_new_cache();

    if (!m_cache)
    {
        qCritical() << "QMountManager: Failed to create cache";
        return false;
    }

    // Создаем таблицу
    m_table = mnt_new_table();

    if (!m_table)
    {
        qCritical() << "QMountManager: Failed to create table";
        return false;
    }

    // Создаем контекст
    m_context = mnt_new_context();

    if (!m_context)
    {
        qCritical() << "QMountManager: Failed to create context";
        return false;
    }

    // Загружаем список монтирований
    if (!loadMounts())
    {
        qWarning() << "QMountManager: Failed to load initial mounts";
    }

    m_initialized = true;
    emit initializedChanged();

    qDebug() << "QMountManager: Initialized successfully";
    return true;
}

bool QMountManager::loadMounts()
{
    if (!m_table)
    {
        return false;
    }

    // Очищаем таблицу
    mnt_reset_table(m_table);

    // Парсим /proc/self/mountinfo (более информативный формат)
    if (mnt_table_parse_file(m_table, "/proc/self/mountinfo") != 0)
    {
        // Fallback на /proc/mounts
        if (mnt_table_parse_file(m_table, "/proc/mounts") != 0)
        {
            qWarning() << "QMountManager: Failed to parse mounts";
            return false;
        }
    }

    // Обновляем список
    m_mounts.clear();

    struct libmnt_iter *iter = mnt_new_iter(MNT_ITER_FORWARD);

    if (!iter)
    {
        return false;
    }

    struct libmnt_fs *fs;

    while (mnt_table_next_fs(m_table, iter, &fs) == 0)
    {
        QMountInfo info = convertToQMountInfo(fs);

        if (info.isValid())
        {
            m_mounts.append(info);
        }
    }

    mnt_free_iter(iter);

    qDebug() << "QMountManager: Loaded" << m_mounts.size() << "mounts";
    return true;
}

QMountInfo QMountManager::convertToQMountInfo(libmnt_fs *fs)
{
    QMountInfo info;

    // Основная информация
    info.source = QString::fromUtf8(mnt_fs_get_source(fs) ? : "");
    info.target = QString::fromUtf8(mnt_fs_get_target(fs) ? : "");
    info.fstype = QString::fromUtf8(mnt_fs_get_fstype(fs) ? : "");
    info.options = QString::fromUtf8(mnt_fs_get_options(fs) ? : "");

    // Определяем флаги
    info.isReadOnly = info.options.contains("ro");
    info.isMounted = true;

    // Определяем сетевую ФС
    info.isNetwork = info.fstype.contains("nfs") ||
                     info.fstype.contains("cifs") ||
                     info.fstype.contains("smb");

    // Пробуем получить статистику диска
    if (!info.source.isEmpty() && !info.target.isEmpty())
    {
        struct statvfs stat;

        if (statvfs(info.target.toUtf8().constData(), &stat) == 0)
        {
            info.size = static_cast<quint64>(stat.f_blocks) * stat.f_frsize;
            info.used = (static_cast<quint64>(stat.f_blocks) - stat.f_bfree) * stat.f_frsize;
            info.available = static_cast<quint64>(stat.f_bavail) * stat.f_frsize;
        }
    }

    return info;
}

QStringList QMountManager::mountedTargets() const
{
    QStringList targets;

    for (const auto &mount : m_mounts)
    {
        targets.append(mount.target);
    }

    return targets;
}

QMountInfo QMountManager::getMountInfo(const QString &target) const
{
    for (const auto &mount : m_mounts)
    {
        if (mount.target == target)
        {
            return mount;
        }
    }

    return QMountInfo();
}

bool QMountManager::isMounted(const QString &target) const
{
    return !getMountInfo(target).source.isEmpty();
}

QString QMountManager::findMountBySource(const QString &source) const
{
    for (const auto &mount : m_mounts)
    {
        if (mount.source == source)
        {
            return mount.target;
        }
    }

    return QString();
}

QString QMountManager::findSourceByTarget(const QString &target) const
{
    QMountInfo info = getMountInfo(target);
    return info.source;
}

QList<QFstabEntry> QMountManager::getFstabEntries() const
{
    QList<QFstabEntry> entries;

    struct libmnt_table *fstab = mnt_new_table();

    if (!fstab)
    {
        return entries;
    }

    if (mnt_table_parse_file(fstab, "/etc/fstab") == 0)
    {
        struct libmnt_iter *iter = mnt_new_iter(MNT_ITER_FORWARD);

        if (iter)
        {
            struct libmnt_fs *fs;

            while (mnt_table_next_fs(fstab, iter, &fs) == 0)
            {
                QFstabEntry entry;
                entry.source = QString::fromUtf8(mnt_fs_get_source(fs) ? : "");
                entry.target = QString::fromUtf8(mnt_fs_get_target(fs) ? : "");
                entry.fstype = QString::fromUtf8(mnt_fs_get_fstype(fs) ? : "");
                entry.options = QString::fromUtf8(mnt_fs_get_options(fs) ? : "");
                entry.isActive = true;
                entries.append(entry);
            }

            mnt_free_iter(iter);
        }
    }

    mnt_unref_table(fstab);
    return entries;
}

void QMountManager::mount(const QString &source,
                          const QString &target,
                          const QString &fstype,
                          const QString &options,
                          bool async)
{
    qDebug() << "QMountManager::mount" << source << "->" << target;

    // Проверяем, не смонтировано ли уже
    if (isMounted(target))
    {
        emit mountError(target, -1, "Target is already mounted");
        return;
    }

    // Создаем директорию, если не существует
    QDir dir;

    if (!dir.mkpath(target))
    {
        emit mountError(target, -1, "Failed to create mount point");
        return;
    }

    // Создаем задачу
    MountWorker::Task task;
    task.type = MountWorker::Task::Mount;
    task.source = source;
    task.target = target;
    task.fstype = fstype;
    task.options = options;
    task.taskId = QString("mount_%1").arg(++m_taskCounter);

    if (async)
    {
        // Асинхронное выполнение
        m_taskMutex.lock();
        m_currentTask = task;
        m_taskMutex.unlock();

        emit progress(target, 0, "Queued for mounting");

        // Вызываем doWork в рабочем потоке
        QMetaObject::invokeMethod(m_worker, "doWork",
                                  Qt::QueuedConnection,
                                  Q_ARG(MountWorker::Task, task));
    }
    else
    {
        // Синхронное выполнение (в текущем потоке)
        QString errorMsg;
        bool success = doMountSync(task, errorMsg);

        if (success)
        {
            refreshMounts();
            emit mountFinished(target, source);
        }
        else
        {
            emit mountError(target, -1, errorMsg);
        }
    }
}

void QMountManager::unmount(const QString &target,
                            bool force,
                            bool lazy,
                            bool async)
{
    qDebug() << "QMountManager::unmount" << target;

    if (!isMounted(target))
    {
        emit unmountError(target, -1, "Target is not mounted");
        return;
    }

    // Создаем задачу
    MountWorker::Task task;
    task.type = MountWorker::Task::Unmount;
    task.target = target;
    task.force = force;
    task.lazy = lazy;
    task.taskId = QString("unmount_%1").arg(++m_taskCounter);

    if (async)
    {
        m_taskMutex.lock();
        m_currentTask = task;
        m_taskMutex.unlock();

        emit progress(target, 0, "Queued for unmounting");

        QMetaObject::invokeMethod(m_worker, "doWork",
                                  Qt::QueuedConnection,
                                  Q_ARG(MountWorker::Task, task));
    }
    else
    {
        QString errorMsg;
        bool success = doUnmountSync(task, errorMsg);

        if (success)
        {
            refreshMounts();
            emit unmountFinished(target);
        }
        else
        {
            emit unmountError(target, -1, errorMsg);
        }
    }
}

void QMountManager::refreshMounts()
{
    if (loadMounts())
    {
        emit mountsChanged();
    }
}

void QMountManager::remount(const QString &target, const QString &options)
{
    qDebug() << "QMountManager::remount" << target << "with" << options;

    QMountInfo info = getMountInfo(target);

    if (!info.isValid())
    {
        emit mountError(target, -1, "Mount point not found");
        return;
    }

    // Сначала размонтируем
    unmount(target, false, false, false);

    // Затем монтируем с новыми опциями
    mount(info.source, target, info.fstype, options, false);
}

void QMountManager::onTaskFinished(const MountWorker::Task &task,
                                   bool success,
                                   int errorCode,
                                   const QString &errorMsg)
{
    qDebug() << "QMountManager::onTaskFinished" << task.taskId
             << "success:" << success;

    if (task.type == MountWorker::Task::Mount)
    {
        if (success)
        {
            refreshMounts();
            emit mountFinished(task.target, task.source);
        }
        else
        {
            emit mountError(task.target, errorCode, errorMsg);
        }
    }
    else if (task.type == MountWorker::Task::Unmount)
    {
        if (success)
        {
            refreshMounts();
            emit unmountFinished(task.target);
        }
        else
        {
            emit unmountError(task.target, errorCode, errorMsg);
        }
    }
    else if (task.type == MountWorker::Task::Remount)
    {
        if (success)
        {
            refreshMounts();
            emit mountFinished(task.target, task.source);
        }
        else
        {
            emit mountError(task.target, errorCode, errorMsg);
        }
    }
}

void QMountManager::onProgress(int percent, const QString &status)
{
    m_taskMutex.lock();
    QString target = m_currentTask.target;
    m_taskMutex.unlock();

    if (!target.isEmpty())
    {
        emit progress(target, percent, status);
    }
}

void QMountManager::onMountInfoChanged()
{
    qDebug() << "QMountManager: Mount info changed";
    refreshMounts();
}

bool QMountManager::doMountSync(MountWorker::Task &task, QString &errorMsg)
{
    qDebug() << "doMountSync:" << task.source << "->" << task.target;

    mnt_context_set_source(m_context, task.source.toUtf8().constData());
    mnt_context_set_target(m_context, task.target.toUtf8().constData());
    mnt_context_set_fstype(m_context, task.fstype.toUtf8().constData());
    mnt_context_set_options(m_context, task.options.toUtf8().constData());

    int rc = mnt_context_mount(m_context);

    if (rc == 0)
    {
        return true;
    }
    else
    {
        char buf[256];
        int errorCode = mnt_context_get_excode(m_context, rc, buf, sizeof(buf));
        errorMsg = QString::fromUtf8(buf);

        if (errorMsg.isEmpty())
        {
            errorMsg = getErrorMessage(errorCode);
        }

        return false;
    }
}

bool QMountManager::doUnmountSync(MountWorker::Task &task, QString &errorMsg)
{
    qDebug() << "doUnmountSync:" << task.target;

    if (task.force)
    {
        mnt_context_set_options(m_context, "force");
    }

    if (task.lazy)
    {
        mnt_context_set_options(m_context, "lazy");
    }

    mnt_context_set_target(m_context, task.target.toUtf8().constData());

    int rc = mnt_context_umount(m_context);

    if (rc == 0)
    {
        return true;
    }
    else
    {
        char buf[256];
        int errorCode = mnt_context_get_excode(m_context, rc, buf, sizeof(buf));
        errorMsg = QString::fromUtf8(buf);

        if (errorMsg.isEmpty())
        {
            errorMsg = getErrorMessage(errorCode);
        }

        return false;
    }
}

QString QMountManager::getErrorMessage(int errorCode)
{
    switch (errorCode)
    {
        case EPERM: return "Operation not permitted (try with sudo)";

        case ENOENT: return "No such file or directory";

        case EIO: return "I/O error";

        case ENODEV: return "No such device";

        case ENOTBLK: return "Block device required";

        case EBUSY: return "Device or resource is busy";

        case EINVAL: return "Invalid argument";

        case EACCES: return "Permission denied";

        case EMFILE: return "Too many open files";

        case ENOTDIR: return "Not a directory";

        case EISDIR: return "Is a directory";

        case ENXIO: return "No such device or address";

        case ENOMEM: return "Out of memory";

        case EROFS: return "Read-only filesystem";

        case ETIMEDOUT: return "Operation timed out";

        default: return QString("Unknown error: %1").arg(errorCode);
    }
}
