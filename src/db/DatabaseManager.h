/**
 * @file DatabaseManager.h
 * @brief 本地 SQLite 数据库管理类
 *
 * 数据库文件默认存放在可执行程序同级目录（QCoreApplication::applicationDirPath()），
 * 文件名为 FluorineChlorineMonitor.db，负责持久化存储：
 * 1. 实验任务与测试结果（含未测试样、分解中、滴定中、滴定完成及 Fk+Clt 记录）
 * 2. 氟标样与氯标样
 * 3. 分析方法及拟合系数
 * 4. 登陆人员账号与加盐哈希密码
 */

#pragma once

#include <QList>
#include <QPair>
#include <QSqlDatabase>
#include <QString>

struct StandardRecord {
    int id = -1;
    QString name;
    double dryValue = 0.0;
};

struct MethodRecord {
    int id = -1;
    QString name;
    double fSlope = 1.0;
    double fIntercept = 0.0;
    double clSlope = 1.0;
    double clIntercept = 0.0;
};

struct ExperimentRecord {
    int id = -1;
    int seqNo = 1;
    QString testType;
    QString methodName;
    QString status;
    QString cupChannel = "-";
    QString sampleName;
    QString weightStr;
    QString waterStr;
    QString fAirVal;
    QString fDryVal;
    QString clAirVal;
    QString clDryVal;
    QString fkV1 = "-";
    QString fkV2 = "-";
    QString fkV3 = "-";
    QString fkV4 = "-";
    QString fkV5 = "-";
    QString sampleFE1 = "-";
    QString sampleFE2 = "-";
    QString clAgno3Vol = "-";
    QString clEndpointMv = "-";
    bool hasFRaw = false;
    double fRawAir = 0.0;
    bool hasClRaw = false;
    double clRawAir = 0.0;
    QString testTime;
    QString operatorName;
    QString remark;
};

struct ClTitrationPoint {
    int pointIndex = 0;
    double volumeMl = 0.0;
    double voltageMv = 0.0;
    double deriv = 0.0;
};

struct UserAccount {
    int id = -1;
    QString username;
    QString displayName;
    QString role;
    bool isActive = true;
    QString createdAt;
};

class DatabaseManager {
public:
    static DatabaseManager& instance();

    /// 初始化并打开数据库（默认路径为程序同级目录下的 FluorineChlorineMonitor.db）
    bool initialize(const QString &dbFilePath = QString());

    /// 关闭数据库连接
    void close();

    /// 获取当前数据库文件路径
    QString databasePath() const { return m_dbPath; }

    /// 数据库是否已成功打开
    bool isOpen() const { return m_initialized && m_db.isOpen(); }

    /// 获取最近一次错误信息
    QString lastError() const { return m_lastError; }

    // ================= 氟标样 =================
    QList<StandardRecord> loadFluorineStandards() const;
    int addFluorineStandard(const QString &name, double dryValueUgG);
    bool updateFluorineStandard(int id, const QString &name, double dryValueUgG);
    bool deleteFluorineStandard(int id);

    // ================= 氯标样 =================
    QList<StandardRecord> loadChlorineStandards() const;
    int addChlorineStandard(const QString &name, double dryValuePct);
    bool updateChlorineStandard(int id, const QString &name, double dryValuePct);
    bool deleteChlorineStandard(int id);

    // ================= 分析方法 =================
    QList<MethodRecord> loadMethods() const;
    int addMethod(const QString &name, double fSlope, double fIntercept,
                  double clSlope, double clIntercept);
    bool updateMethod(int id, const QString &name, double fSlope, double fIntercept,
                      double clSlope, double clIntercept);
    bool deleteMethod(int id);

    // ================= 实验任务与结果（含未测试样） =================
    QList<ExperimentRecord> loadExperimentRecords() const;
    int addExperimentRecord(const ExperimentRecord &rec);
    bool updateExperimentRecord(const ExperimentRecord &rec);
    bool updateExperimentStatus(int id, const QString &status);
    bool updateExperimentMethod(int id, const QString &methodName);
    bool updateExperimentRemark(int id, const QString &remark);
    bool deleteExperimentRecord(int id);
    bool updateExperimentSeqNumbers(const QList<QPair<int, int>> &idSeqPairs);

    // ================= 氯滴定全过程电压点（仅后台数据库记录） =================
    bool saveClTitrationPoints(int recordId, const QList<ClTitrationPoint> &points);
    QList<ClTitrationPoint> loadClTitrationPoints(int recordId) const;

    // ================= 人员账号与密码管理 =================
    bool createUser(const QString &username, const QString &plainPassword,
                    const QString &displayName, const QString &role = QStringLiteral("operator"));
    bool verifyUser(const QString &username, const QString &plainPassword,
                    UserAccount *outUser = nullptr) const;
    bool updateUserPassword(const QString &username, const QString &newPlainPassword);
    bool setUserActive(const QString &username, bool active);
    bool deleteUser(const QString &username);
    QList<UserAccount> loadUsers() const;

private:
    DatabaseManager() = default;
    ~DatabaseManager();
    DatabaseManager(const DatabaseManager&) = delete;
    DatabaseManager& operator=(const DatabaseManager&) = delete;

    bool createTables();
    void seedDefaultsIfEmpty();

    static QString hashPassword(const QString &plainPassword, const QString &saltHex = QString());
    static bool verifyPasswordHash(const QString &plainPassword, const QString &storedHash);

    QSqlDatabase m_db;
    QString m_dbPath;
    QString m_lastError;
    bool m_initialized = false;
};
