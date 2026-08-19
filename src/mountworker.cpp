#include <libmount/libmount.h>
#include <QDebug>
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
