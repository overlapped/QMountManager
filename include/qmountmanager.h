/**
 * @file qmountmanager.h
 * @brief Qt-обертка для libmount с поддержкой сигналов/слотов и многопоточности
 *
 * QMountManager предоставляет удобный интерфейс для управления файловыми
 * системами в Linux через libmount. Поддерживает асинхронные операции,
 * сигналы и слоты, автоматическое обновление списка монтирований.
 *
 * @author Серебряков АО <overlapped@gmail.com>
 * @version 1.0.0
 * @date 2024
 * @author Серебряков АО <overlapped@gmail.com>
 */

#ifndef QMOUNTMANAGER_H
#define QMOUNTMANAGER_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QList>
#include <QFileSystemWatcher>
#include <QDateTime>
#include <QThread>
#include <QMutex>
#include <QDebug>
#include <QDir>

struct libmnt_context;
struct libmnt_table;
struct libmnt_fs;
struct libmnt_cache;

/**
 * @brief Структура для хранения информации о точке монтирования
 */
struct QMountInfo
{
    QString source;        ///< Устройство или источник (например, /dev/sdb1)
    QString target;        ///< Точка монтирования (например, /mnt/data)
    QString fstype;        ///< Тип файловой системы (ext4, ntfs, etc.)
    QString options;       ///< Опции монтирования (rw, ro, noexec, etc.)
    QString uuid;          ///< UUID устройства (если доступен)
    QString label;         ///< Метка устройства (если доступна)
    quint64 size = 0;      ///< Размер раздела в байтах
    quint64 used = 0;      ///< Использованное пространство в байтах
    quint64 available = 0; ///< Доступное пространство в байтах
    bool isMounted = false; ///< Монтировано ли в данный момент
    bool isReadOnly = false; ///< Смонтировано только для чтения
    bool isNetwork = false; ///< Сетевая файловая система (NFS, SMB, etc.)

    /**
     * @brief Проверка валидности данных
     * @return true если источник и точка монтирования не пустые
     */
    bool isValid() const {
        return !source.isEmpty() && !target.isEmpty();
    }

    /**
     * @brief Получить процент использования
     * @return Процент использования (0-100)
     */
    int usagePercent() const {
        if (size == 0) {
            return 0;
        }

        return static_cast<int>((static_cast<double>(used) / size) * 100);
    }

    /**
     * @brief Человекочитаемый размер
     * @return Строка с размером в KB/MB/GB/TB
     */
    QString sizeHuman() const {
        return formatSize(size);
    }

    /**
     * @brief Человекочитаемый использованный размер
     * @return Строка с размером в KB/MB/GB/TB
     */
    QString usedHuman() const {
        return formatSize(used);
    }

    /**
     * @brief Человекочитаемый доступный размер
     * @return Строка с размером в KB/MB/GB/TB
     */
    QString availableHuman() const {
        return formatSize(available);
    }

private:
    /**
     * @brief Форматировать размер в человекочитаемый вид
     * @param bytes Размер в байтах
     * @return Строка с размером и единицей измерения
     */
    static QString formatSize(quint64 bytes) {
        const char *units[] = {"B", "KB", "MB", "GB", "TB"};
        int unitIndex = 0;
        double size = static_cast<double>(bytes);

        while (size >= 1024.0 && unitIndex < 4) {
            size /= 1024.0;
            unitIndex++;
        }

        return QString("%1 %2").arg(size, 0, 'f', 1).arg(units[unitIndex]);
    }
};

/**
 * @brief Структура для записи fstab
 */
struct QFstabEntry
{
    QString source;   ///< Устройство или UUID
    QString target;   ///< Точка монтирования
    QString fstype;   ///< Тип файловой системы
    QString options;  ///< Опции монтирования
    int dump = 0;     ///< Флаг dump (0 или 1)
    int pass = 0;     ///< Порядок проверки (0, 1, 2)
    bool isActive = true; ///< Активна ли запись (не закомментирована)
};

/**
 * @brief Внутренний класс для выполнения операций монтирования в отдельном потоке
 *
 * Используется для асинхронного выполнения длительных операций без блокировки UI.
 * Создает свой собственный контекст libmount для потокобезопасности.
 *
 * @note Выполняет только длительные операции (mount, unmount, remount)
 * @note Refresh выполняется в основном потоке (быстрая операция)
 */
class MountWorker : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Структура задачи для выполнения
     */
    struct Task
    {
        enum Type
        {
            Mount,      ///< Монтирование
            Unmount,    ///< Размонтирование
            Remount     ///< Перемонтирование
        };
        Type type = Mount;
        QString source;     ///< Источник (для Mount)
        QString target;     ///< Точка монтирования
        QString fstype;     ///< Тип ФС
        QString options;    ///< Опции
        bool force = false; ///< Принудительное размонтирование
        bool lazy = false;  ///< Ленивое размонтирование
        QString taskId;     ///< Уникальный ID задачи
    };

    /**
     * @brief Конструктор
     * @param parent Родительский объект
     */
    explicit MountWorker(QObject *parent = nullptr);

    /**
     * @brief Деструктор
     */
    ~MountWorker() override;

public slots:
    /**
     * @brief Выполнить задачу в отдельном потоке
     * @param task Задача для выполнения
     */
    void doWork(const Task &task);

signals:
    /**
     * @brief Сигнал о завершении задачи
     * @param task Выполненная задача
     * @param success true если успешно
     * @param errorCode Код ошибки (0 если успешно)
     * @param errorMsg Сообщение об ошибке
     */
    void taskFinished(const Task &task, bool success, int errorCode, const QString &errorMsg);

    /**
     * @brief Сигнал о прогрессе выполнения
     * @param percent Процент выполнения (0-100)
     * @param status Текстовый статус
     */
    void progress(int percent, const QString &status);

private:
    /**
     * @brief Выполнить монтирование
     * @param task Задача
     * @param errorCode Код ошибки
     * @param errorMsg Сообщение об ошибке
     * @return true если успешно
     */
    bool doMount(const Task &task, int &errorCode, QString &errorMsg);

    /**
     * @brief Выполнить размонтирование
     * @param task Задача
     * @param errorCode Код ошибки
     * @param errorMsg Сообщение об ошибке
     * @return true если успешно
     */
    bool doUnmount(const Task &task, int &errorCode, QString &errorMsg);

    /**
     * @brief Выполнить перемонтирование
     * @param task Задача
     * @param errorCode Код ошибки
     * @param errorMsg Сообщение об ошибке
     * @return true если успешно
     */
    bool doRemount(const Task &task, int &errorCode, QString &errorMsg);

    /**
     * @brief Получить текст ошибки по коду
     * @param errorCode Код ошибки
     * @return Текст ошибки
     */
    QString getErrorMessage(int errorCode);

    libmnt_context *m_workerContext = nullptr; ///< Контекст libmount для рабочего потока
};

/**
 * @brief Класс для управления файловыми системами в Qt
 *
 * Предоставляет удобный интерфейс для монтирования, размонтирования
 * и получения информации о файловых системах с использованием сигналов.
 *
 * @note Все длительные операции выполняются асинхронно в отдельном потоке
 * @note Refresh выполняется синхронно (быстрая операция)
 * @note Требуется libmount-dev для сборки
 */
class QMountManager : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool isInitialized READ isInitialized NOTIFY initializedChanged)
    Q_PROPERTY(QStringList mountedTargets READ mountedTargets NOTIFY mountsChanged)
    Q_PROPERTY(int mountCount READ mountCount NOTIFY mountsChanged)

public:
    /**
     * @brief Конструктор
     * @param parent Родительский объект
     */
    explicit QMountManager(QObject *parent = nullptr);

    /**
     * @brief Деструктор
     */
    ~QMountManager() override;

    /**
     * @brief Проверить, инициализирован ли менеджер
     * @return true если инициализирован
     */
    bool isInitialized() const { return m_initialized; }

    /**
     * @brief Получить список точек монтирования (targets)
     * @return Список путей точек монтирования
     */
    QStringList mountedTargets() const;

    /**
     * @brief Получить количество смонтированных разделов
     * @return Количество разделов
     */
    int mountCount() const { return static_cast<int>(m_mounts.size()); }

    /**
     * @brief Инициализировать менеджер
     * @return true если успешно
     */
    bool initialize();

    /**
     * @brief Получить информацию о точке монтирования
     * @param target Точка монтирования
     * @return Структура с информацией или пустая структура
     */
    QMountInfo getMountInfo(const QString &target) const;

    /**
     * @brief Получить список всех смонтированных разделов
     * @return Список структур с информацией
     */
    QList<QMountInfo> getAllMounts() const { return m_mounts; }

    /**
     * @brief Получить список записей из fstab
     * @return Список структур с записями
     */
    QList<QFstabEntry> getFstabEntries() const;

    /**
     * @brief Проверить, смонтирована ли точка
     * @param target Точка монтирования
     * @return true если смонтирована
     */
    bool isMounted(const QString &target) const;

    /**
     * @brief Найти точку монтирования по устройству
     * @param source Устройство
     * @return Путь точки монтирования или пустая строка
     */
    QString findMountBySource(const QString &source) const;

    /**
     * @brief Найти устройство по точке монтирования
     * @param target Точка монтирования
     * @return Устройство или пустая строка
     */
    QString findSourceByTarget(const QString &target) const;

public slots:
    /**
     * @brief Смонтировать устройство
     * @param source Устройство (например, /dev/sdb1)
     * @param target Точка монтирования
     * @param fstype Тип ФС ("auto" для автоматического определения)
     * @param options Опции монтирования (например, "rw,noatime")
     * @param async true для асинхронного выполнения
     */
    void mount(const QString &source,
               const QString &target,
               const QString &fstype = "auto",
               const QString &options = "defaults",
               bool async = true);

    /**
     * @brief Размонтировать устройство
     * @param target Точка монтирования
     * @param force Принудительное размонтирование
     * @param lazy Ленивое размонтирование (MNT_DETACH)
     * @param async true для асинхронного выполнения
     */
    void unmount(const QString &target,
                 bool force = false,
                 bool lazy = false,
                 bool async = true);

    /**
     * @brief Обновить список смонтированных разделов (синхронно)
     */
    void refreshMounts();

    /**
     * @brief Перемонтировать раздел с новыми опциями
     * @param target Точка монтирования
     * @param options Новые опции
     */
    void remount(const QString &target, const QString &options);

signals:
    /**
     * @brief Сигнал об успешном монтировании
     * @param target Точка монтирования
     * @param source Устройство
     */
    void mountFinished(const QString &target, const QString &source);

    /**
     * @brief Сигнал об ошибке монтирования
     * @param target Точка монтирования
     * @param errorCode Код ошибки
     * @param errorMessage Текст ошибки
     */
    void mountError(const QString &target, int errorCode, const QString &errorMessage);

    /**
     * @brief Сигнал об успешном размонтировании
     * @param target Точка монтирования
     */
    void unmountFinished(const QString &target);

    /**
     * @brief Сигнал об ошибке размонтирования
     * @param target Точка монтирования
     * @param errorCode Код ошибки
     * @param errorMessage Текст ошибки
     */
    void unmountError(const QString &target, int errorCode, const QString &errorMessage);

    /**
     * @brief Сигнал об изменении списка смонтированных разделов
     */
    void mountsChanged();

    /**
     * @brief Сигнал об изменении состояния инициализации
     */
    void initializedChanged();

    /**
     * @brief Сигнал о прогрессе операции
     * @param target Точка монтирования
     * @param progress Процент выполнения (0-100)
     * @param status Текстовый статус
     */
    void progress(const QString &target, int progress, const QString &status);

private slots:
    /**
     * @brief Обработка завершения задачи от рабочего потока
     */
    void onTaskFinished(const MountWorker::Task &task, bool success,
                        int errorCode, const QString &errorMsg);

    /**
     * @brief Обработка прогресса от рабочего потока
     */
    void onProgress(int percent, const QString &status);

    /**
     * @brief Обработка изменения файловой системы
     */
    void onMountInfoChanged();

private:
    /**
     * @brief Загрузить список смонтированных разделов
     * @return true если успешно
     */
    bool loadMounts();

    /**
     * @brief Конвертировать libmnt_fs в QMountInfo
     * @param fs Структура libmount
     * @return Структура QMountInfo
     */
    QMountInfo convertToQMountInfo(libmnt_fs *fs);

    /**
     * @brief Получить текст ошибки по коду
     * @param errorCode Код ошибки
     * @return Текст ошибки
     */
    QString getErrorMessage(int errorCode);

    /**
     * @brief Синхронное монтирование (вызывается из основного потока)
     * @param task Задача
     * @param errorMsg Сообщение об ошибке
     * @return true если успешно
     */
    bool doMountSync(MountWorker::Task &task, QString &errorMsg);

    /**
     * @brief Синхронное размонтирование (вызывается из основного потока)
     * @param task Задача
     * @param errorMsg Сообщение об ошибке
     * @return true если успешно
     */
    bool doUnmountSync(MountWorker::Task &task, QString &errorMsg);

    libmnt_context *m_context = nullptr;   ///< Контекст libmount для основного потока
    libmnt_table *m_table = nullptr;       ///< Таблица монтирований
    libmnt_cache *m_cache = nullptr;       ///< Кэш libmount

    QList<QMountInfo> m_mounts;            ///< Список смонтированных разделов
    bool m_initialized = false;            ///< Флаг инициализации
    QFileSystemWatcher *m_watcher = nullptr; ///< Мониторинг изменений /proc/mounts

    // Поток для асинхронных операций
    QThread *m_workerThread = nullptr;     ///< Рабочий поток
    MountWorker *m_worker = nullptr;       ///< Рабочий объект

    // Текущая задача
    MountWorker::Task m_currentTask;       ///< Текущая выполняемая задача
    QMutex m_taskMutex;                    ///< Мьютекс для защиты данных задачи
    int m_taskCounter = 0;                 ///< Счетчик задач для генерации ID
};

#endif // QMOUNTMANAGER_H

