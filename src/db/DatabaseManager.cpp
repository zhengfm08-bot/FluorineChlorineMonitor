/**
 * @file DatabaseManager.cpp
 * @brief 本地 SQLite 数据库管理类实现
 */

#include "DatabaseManager.h"
#include "models/ExperimentModels.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {
constexpr const char *kConnectionName = "FluorineChlorineMonitorConn";

QString nowIsoString() {
    return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
}
} // namespace

DatabaseManager& DatabaseManager::instance() {
    static DatabaseManager inst;
    return inst;
}

DatabaseManager::~DatabaseManager() {
    close();
}

bool DatabaseManager::initialize(const QString &dbFilePath) {
    if (m_initialized && m_db.isOpen()) {
        return true;
    }

    if (dbFilePath.trimmed().isEmpty()) {
        const QString appDir = QCoreApplication::applicationDirPath();
        m_dbPath = QDir(appDir).filePath("FluorineChlorineMonitor.db");
    } else {
        m_dbPath = dbFilePath;
    }

    QDir().mkpath(QFileInfo(m_dbPath).absolutePath());

    if (QSqlDatabase::contains(kConnectionName)) {
        m_db = QSqlDatabase::database(kConnectionName);
    } else {
        m_db = QSqlDatabase::addDatabase("QSQLITE", kConnectionName);
    }
    m_db.setDatabaseName(m_dbPath);

    if (!m_db.open()) {
        m_lastError = m_db.lastError().text();
        return false;
    }

    {
        QSqlQuery pragma(m_db);
        pragma.exec("PRAGMA journal_mode=WAL;");
        pragma.exec("PRAGMA synchronous=NORMAL;");
        pragma.exec("PRAGMA foreign_keys=ON;");
    }

    if (!createTables()) {
        return false;
    }

    m_initialized = true;
    seedDefaultsIfEmpty();
    return true;
}

void DatabaseManager::close() {
    if (m_db.isValid()) {
        if (m_db.isOpen()) {
            m_db.close();
        }
        m_db = QSqlDatabase();
        if (QSqlDatabase::contains(kConnectionName)) {
            QSqlDatabase::removeDatabase(kConnectionName);
        }
    }
    m_initialized = false;
}

bool DatabaseManager::createTables() {
    QSqlQuery q(m_db);

    const QStringList ddlList = {
        R"(
        CREATE TABLE IF NOT EXISTS users (
            id            INTEGER PRIMARY KEY AUTOINCREMENT,
            username      TEXT NOT NULL UNIQUE,
            password_hash TEXT NOT NULL,
            display_name  TEXT NOT NULL DEFAULT '',
            role          TEXT NOT NULL DEFAULT 'operator',
            is_active     INTEGER NOT NULL DEFAULT 1,
            created_at    TEXT NOT NULL,
            updated_at    TEXT NOT NULL
        );
        )",
        R"(
        CREATE TABLE IF NOT EXISTS fluorine_standards (
            id               INTEGER PRIMARY KEY AUTOINCREMENT,
            name             TEXT NOT NULL UNIQUE,
            dry_value_ug_g   REAL NOT NULL,
            sort_order       INTEGER NOT NULL DEFAULT 0,
            updated_at       TEXT NOT NULL
        );
        )",
        R"(
        CREATE TABLE IF NOT EXISTS chlorine_standards (
            id               INTEGER PRIMARY KEY AUTOINCREMENT,
            name             TEXT NOT NULL UNIQUE,
            dry_value_pct    REAL NOT NULL,
            sort_order       INTEGER NOT NULL DEFAULT 0,
            updated_at       TEXT NOT NULL
        );
        )",
        R"(
        CREATE TABLE IF NOT EXISTS analysis_methods (
            id            INTEGER PRIMARY KEY AUTOINCREMENT,
            name          TEXT NOT NULL UNIQUE,
            f_slope       REAL NOT NULL DEFAULT 1.0,
            f_intercept   REAL NOT NULL DEFAULT 0.0,
            cl_slope      REAL NOT NULL DEFAULT 1.0,
            cl_intercept  REAL NOT NULL DEFAULT 0.0,
            sort_order    INTEGER NOT NULL DEFAULT 0,
            updated_at    TEXT NOT NULL
        );
        )",
        R"(
        CREATE TABLE IF NOT EXISTS experiment_records (
            id             INTEGER PRIMARY KEY AUTOINCREMENT,
            seq_no         INTEGER NOT NULL,
            test_type      TEXT NOT NULL,
            method_name    TEXT NOT NULL DEFAULT '-',
            status         TEXT NOT NULL DEFAULT '',
            cup_channel    TEXT NOT NULL DEFAULT '-',
            sample_name    TEXT NOT NULL,
            weight_str     TEXT NOT NULL DEFAULT '-',
            water_str      TEXT NOT NULL DEFAULT '-',
            f_air_val      TEXT NOT NULL DEFAULT '待测',
            f_dry_val      TEXT NOT NULL DEFAULT '待测',
            cl_air_val     TEXT NOT NULL DEFAULT '待测',
            cl_dry_val     TEXT NOT NULL DEFAULT '待测',
            fk_v1          TEXT NOT NULL DEFAULT '-',
            fk_v2          TEXT NOT NULL DEFAULT '-',
            fk_v3          TEXT NOT NULL DEFAULT '-',
            fk_v4          TEXT NOT NULL DEFAULT '-',
            fk_v5          TEXT NOT NULL DEFAULT '-',
            sample_f_e1    TEXT NOT NULL DEFAULT '-',
            sample_f_e2    TEXT NOT NULL DEFAULT '-',
            cl_agno3_vol   TEXT NOT NULL DEFAULT '-',
            cl_endpoint_mv TEXT NOT NULL DEFAULT '-',
            has_f_raw      INTEGER NOT NULL DEFAULT 0,
            f_raw_air      REAL NOT NULL DEFAULT 0.0,
            has_cl_raw     INTEGER NOT NULL DEFAULT 0,
            cl_raw_air     REAL NOT NULL DEFAULT 0.0,
            test_time      TEXT NOT NULL DEFAULT '等待运行',
            operator_name  TEXT NOT NULL DEFAULT '张工',
            remark         TEXT NOT NULL DEFAULT '',
            created_at     TEXT NOT NULL,
            updated_at     TEXT NOT NULL
        );
        )",
        R"(
        CREATE TABLE IF NOT EXISTS cl_titration_points (
            id          INTEGER PRIMARY KEY AUTOINCREMENT,
            record_id   INTEGER NOT NULL,
            point_index INTEGER NOT NULL,
            volume_ml   REAL NOT NULL,
            voltage_mv  REAL NOT NULL,
            deriv_mv_ml REAL NOT NULL DEFAULT 0.0,
            recorded_at TEXT NOT NULL,
            FOREIGN KEY(record_id) REFERENCES experiment_records(id) ON DELETE CASCADE
        );
        )",
        R"(
        CREATE INDEX IF NOT EXISTS idx_cl_points_record_id ON cl_titration_points(record_id);
        )"
    };

    for (const QString &ddl : ddlList) {
        if (!q.exec(ddl)) {
            m_lastError = q.lastError().text();
            return false;
        }
    }

    // 兼容旧版数据库：自动补充新增列
    QStringList existingCols;
    if (q.exec("PRAGMA table_info(experiment_records)")) {
        while (q.next()) {
            existingCols << q.value(1).toString();
        }
    }
    const QList<QPair<QString, QString>> migrations = {
        {"cup_channel", "TEXT NOT NULL DEFAULT '-'"},
        {"fk_v1", "TEXT NOT NULL DEFAULT '-'"},
        {"fk_v2", "TEXT NOT NULL DEFAULT '-'"},
        {"fk_v3", "TEXT NOT NULL DEFAULT '-'"},
        {"fk_v4", "TEXT NOT NULL DEFAULT '-'"},
        {"fk_v5", "TEXT NOT NULL DEFAULT '-'"},
        {"sample_f_e1", "TEXT NOT NULL DEFAULT '-'"},
        {"sample_f_e2", "TEXT NOT NULL DEFAULT '-'"},
        {"cl_agno3_vol", "TEXT NOT NULL DEFAULT '-'"},
        {"cl_endpoint_mv", "TEXT NOT NULL DEFAULT '-'"},
        {"remark", "TEXT NOT NULL DEFAULT ''"}
    };
    for (const auto &col : migrations) {
        if (!existingCols.contains(col.first)) {
            if (!q.exec(QString("ALTER TABLE experiment_records ADD COLUMN %1 %2").arg(col.first, col.second))) {
                m_lastError = q.lastError().text();
                return false;
            }
        }
    }
    return true;
}

void DatabaseManager::seedDefaultsIfEmpty() {
    auto tableCount = [this](const QString &tableName) -> int {
        QSqlQuery q(m_db);
        if (q.exec(QString("SELECT COUNT(*) FROM %1").arg(tableName)) && q.next()) {
            return q.value(0).toInt();
        }
        return -1;
    };

    // 1. 默认管理员账号（admin / admin123）
    if (tableCount("users") == 0) {
        createUser("admin", "admin123", "系统管理员", "admin");
        createUser("zhanggong", "123456", "张工", "operator");
    }

    // 2. 预置氟标样
    if (tableCount("fluorine_standards") == 0) {
        addFluorineStandard("GBW11121 煤标样-低氟", 48.0);
        addFluorineStandard("GBW11122 煤标样-中氟", 125.0);
        addFluorineStandard("GBW11123 煤标样-高氟", 268.0);
    }

    // 3. 预置氯标样
    if (tableCount("chlorine_standards") == 0) {
        addChlorineStandard("GBW11125 煤标样-低氯", 0.0320);
        addChlorineStandard("GBW11126 煤标样-中氯", 0.1180);
        addChlorineStandard("GBW11127 煤标样-高氯", 0.2850);
    }

    // 4. 预置分析方法
    if (tableCount("analysis_methods") == 0) {
        addMethod("煤炭氟氯标准方法", 1.0185, 0.3500, 1.0218, 0.0003);
        addMethod("矿石精粉通用方法", 1.0000, 0.0000, 1.0000, 0.0000);
    }

    // 5. 预置实验记录（包含已完成与未测试样）
    if (tableCount("experiment_records") == 0) {
        using ExperimentModels::formatDryBasis;
        auto makeRec = [](int seq, const QString &type, const QString &method, const QString &status,
                          const QString &cup, const QString &name, const QString &w, const QString &m,
                          const QString &fA, const QString &fD, const QString &clA, const QString &clD,
                          const QString &v1, const QString &v2, const QString &v3, const QString &v4, const QString &v5,
                          const QString &e1, const QString &e2, const QString &agVol, const QString &clMv,
                          bool hasF, double fRaw, bool hasCl, double clRaw,
                          const QString &time, const QString &op, const QString &remark) {
            ExperimentRecord r;
            r.seqNo = seq; r.testType = type; r.methodName = method; r.status = status;
            r.cupChannel = cup; r.sampleName = name; r.weightStr = w; r.waterStr = m;
            r.fAirVal = fA; r.fDryVal = fD; r.clAirVal = clA; r.clDryVal = clD;
            r.fkV1 = v1; r.fkV2 = v2; r.fkV3 = v3; r.fkV4 = v4; r.fkV5 = v5;
            r.sampleFE1 = e1; r.sampleFE2 = e2; r.clAgno3Vol = agVol; r.clEndpointMv = clMv;
            r.hasFRaw = hasF; r.fRawAir = fRaw; r.hasClRaw = hasCl; r.clRawAir = clRaw;
            r.testTime = time; r.operatorName = op; r.remark = remark;
            return r;
        };
        const QList<ExperimentRecord> defaults = {
            makeRec(1, "Fk+Clt", "-", "滴定完成", "-", "NaF + 5mL NaCl标液", "-", "-",
                    "斜率: 58.6 mV", "-", "终点: 245.2 mV", "-",
                    "-69.8", "-98.2", "-115.6", "-128.4", "-139.2",
                    "-", "-", "2.500", "245.2",
                    false, 0.0, false, 0.0, "2026-11-26 09:15:00", "张工", "日校准基准"),
            makeRec(2, "标样测试", "煤炭氟氯标准方法", "滴定完成", "1号", "GBW11121 煤标样-低氟", "500.00", "2.00",
                    "45.9", formatDryBasis(45.9, 2.00), "303.8", formatDryBasis(303.8, 2.00),
                    "-", "-", "-", "-", "-",
                    "-108.4", "-145.2", "0.428", "245.1",
                    true, 45.9, true, 303.8, "2026-11-26 09:28:10", "张工", "低氟煤标样"),
            makeRec(3, "标样测试", "煤炭氟氯标准方法", "滴定完成", "2号", "GBW11122 煤标样-中氟", "500.00", "2.00",
                    "120.0", formatDryBasis(120.0, 2.00), "1127.0", formatDryBasis(1127.0, 2.00),
                    "-", "-", "-", "-", "-",
                    "-121.6", "-149.8", "1.589", "245.3",
                    true, 120.0, true, 1127.0, "2026-11-26 09:34:20", "张工", "中氟煤标样"),
            makeRec(4, "标样测试", "煤炭氟氯标准方法", "滴定完成", "1号", "GBW11123 煤标样-高氟", "500.00", "2.00",
                    "258.2", formatDryBasis(258.2, 2.00), "2734.2", formatDryBasis(2734.2, 2.00),
                    "-", "-", "-", "-", "-",
                    "-136.5", "-156.4", "3.856", "245.4",
                    true, 258.2, true, 2734.2, "2026-11-26 09:38:05", "张工", "高氟煤标样"),
            makeRec(5, "样品测试", "煤炭氟氯标准方法", "滴定完成", "2号", "标准煤样-A1", "502.40", "4.25",
                    "128.4", formatDryBasis(128.4, 4.25), "342.1", formatDryBasis(342.1, 4.25),
                    "-", "-", "-", "-", "-",
                    "-123.1", "-150.5", "0.485", "245.0",
                    true, 128.4, true, 342.1, "2026-11-26 09:40:12", "张工", ""),
            makeRec(6, "样品测试", "矿石精粉通用方法", "滴定中", "1号", "矿石精粉-B4", "498.60", "1.80",
                    "45.2", formatDryBasis(45.2, 1.80), "待测", "待测",
                    "-", "-", "-", "-", "-",
                    "-108.0", "-144.9", "待测", "待测",
                    true, 45.2, false, 0.0, "2026-11-26 10:05:38", "张工", ""),
            makeRec(7, "样品测试", "煤炭氟氯标准方法", "", "2号", "煤样-C2", "510.00", "3.10",
                    "待测", "待测", "待测", "待测",
                    "-", "-", "-", "-", "-",
                    "待测", "待测", "待测", "待测",
                    false, 0.0, false, 0.0, "等待运行", "张工", "待测煤样"),
            makeRec(8, "Fk+Clt", "-", "", "-", "NaF + 5mL NaCl标液-2", "-", "-",
                    "待测", "-", "待测", "-",
                    "待测", "待测", "待测", "待测", "待测",
                    "-", "-", "待测", "待测",
                    false, 0.0, false, 0.0, "等待运行", "张工", "")
        };
        for (const ExperimentRecord &rec : defaults) {
            addExperimentRecord(rec);
        }
    }
}

// ================= 氟标样 =================

QList<StandardRecord> DatabaseManager::loadFluorineStandards() const {
    QList<StandardRecord> list;
    if (!isOpen()) return list;

    QSqlQuery q(m_db);
    if (q.exec("SELECT id, name, dry_value_ug_g FROM fluorine_standards ORDER BY sort_order ASC, id ASC")) {
        while (q.next()) {
            list.append({q.value(0).toInt(), q.value(1).toString(), q.value(2).toDouble()});
        }
    }
    return list;
}

int DatabaseManager::addFluorineStandard(const QString &name, double dryValueUgG) {
    if (!isOpen()) return -1;

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO fluorine_standards (name, dry_value_ug_g, sort_order, updated_at) "
              "VALUES (?, ?, (SELECT COALESCE(MAX(sort_order), 0) + 1 FROM fluorine_standards), ?)");
    q.addBindValue(name.trimmed());
    q.addBindValue(dryValueUgG);
    q.addBindValue(nowIsoString());
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool DatabaseManager::updateFluorineStandard(int id, const QString &name, double dryValueUgG) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE fluorine_standards SET name = ?, dry_value_ug_g = ?, updated_at = ? WHERE id = ?");
    q.addBindValue(name.trimmed());
    q.addBindValue(dryValueUgG);
    q.addBindValue(nowIsoString());
    q.addBindValue(id);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deleteFluorineStandard(int id) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("DELETE FROM fluorine_standards WHERE id = ?");
    q.addBindValue(id);
    return q.exec();
}

// ================= 氯标样 =================

QList<StandardRecord> DatabaseManager::loadChlorineStandards() const {
    QList<StandardRecord> list;
    if (!isOpen()) return list;

    QSqlQuery q(m_db);
    if (q.exec("SELECT id, name, dry_value_pct FROM chlorine_standards ORDER BY sort_order ASC, id ASC")) {
        while (q.next()) {
            list.append({q.value(0).toInt(), q.value(1).toString(), q.value(2).toDouble()});
        }
    }
    return list;
}

int DatabaseManager::addChlorineStandard(const QString &name, double dryValuePct) {
    if (!isOpen()) return -1;

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO chlorine_standards (name, dry_value_pct, sort_order, updated_at) "
              "VALUES (?, ?, (SELECT COALESCE(MAX(sort_order), 0) + 1 FROM chlorine_standards), ?)");
    q.addBindValue(name.trimmed());
    q.addBindValue(dryValuePct);
    q.addBindValue(nowIsoString());
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool DatabaseManager::updateChlorineStandard(int id, const QString &name, double dryValuePct) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE chlorine_standards SET name = ?, dry_value_pct = ?, updated_at = ? WHERE id = ?");
    q.addBindValue(name.trimmed());
    q.addBindValue(dryValuePct);
    q.addBindValue(nowIsoString());
    q.addBindValue(id);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deleteChlorineStandard(int id) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("DELETE FROM chlorine_standards WHERE id = ?");
    q.addBindValue(id);
    return q.exec();
}

// ================= 分析方法 =================

QList<MethodRecord> DatabaseManager::loadMethods() const {
    QList<MethodRecord> list;
    if (!isOpen()) return list;

    QSqlQuery q(m_db);
    if (q.exec("SELECT id, name, f_slope, f_intercept, cl_slope, cl_intercept "
               "FROM analysis_methods ORDER BY sort_order ASC, id ASC")) {
        while (q.next()) {
            list.append({
                q.value(0).toInt(),
                q.value(1).toString(),
                q.value(2).toDouble(),
                q.value(3).toDouble(),
                q.value(4).toDouble(),
                q.value(5).toDouble()
            });
        }
    }
    return list;
}

int DatabaseManager::addMethod(const QString &name, double fSlope, double fIntercept,
                               double clSlope, double clIntercept) {
    if (!isOpen()) return -1;

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO analysis_methods "
              "(name, f_slope, f_intercept, cl_slope, cl_intercept, sort_order, updated_at) "
              "VALUES (?, ?, ?, ?, ?, (SELECT COALESCE(MAX(sort_order), 0) + 1 FROM analysis_methods), ?)");
    q.addBindValue(name.trimmed());
    q.addBindValue(fSlope);
    q.addBindValue(fIntercept);
    q.addBindValue(clSlope);
    q.addBindValue(clIntercept);
    q.addBindValue(nowIsoString());
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool DatabaseManager::updateMethod(int id, const QString &name, double fSlope, double fIntercept,
                                   double clSlope, double clIntercept) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE analysis_methods "
              "SET name = ?, f_slope = ?, f_intercept = ?, cl_slope = ?, cl_intercept = ?, updated_at = ? "
              "WHERE id = ?");
    q.addBindValue(name.trimmed());
    q.addBindValue(fSlope);
    q.addBindValue(fIntercept);
    q.addBindValue(clSlope);
    q.addBindValue(clIntercept);
    q.addBindValue(nowIsoString());
    q.addBindValue(id);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deleteMethod(int id) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("DELETE FROM analysis_methods WHERE id = ?");
    q.addBindValue(id);
    return q.exec();
}

// ================= 实验任务与结果 =================

QList<ExperimentRecord> DatabaseManager::loadExperimentRecords() const {
    QList<ExperimentRecord> list;
    if (!isOpen()) return list;

    QSqlQuery q(m_db);
    if (q.exec("SELECT id, seq_no, test_type, method_name, status, cup_channel, sample_name, "
               "weight_str, water_str, f_air_val, f_dry_val, cl_air_val, cl_dry_val, "
               "fk_v1, fk_v2, fk_v3, fk_v4, fk_v5, sample_f_e1, sample_f_e2, "
               "cl_agno3_vol, cl_endpoint_mv, has_f_raw, f_raw_air, has_cl_raw, cl_raw_air, "
               "test_time, operator_name, remark "
               "FROM experiment_records ORDER BY seq_no ASC, id ASC")) {
        while (q.next()) {
            ExperimentRecord rec;
            rec.id = q.value(0).toInt();
            rec.seqNo = q.value(1).toInt();
            rec.testType = q.value(2).toString();
            rec.methodName = q.value(3).toString();
            rec.status = q.value(4).toString();
            rec.cupChannel = q.value(5).toString();
            rec.sampleName = q.value(6).toString();
            rec.weightStr = q.value(7).toString();
            rec.waterStr = q.value(8).toString();
            rec.fAirVal = q.value(9).toString();
            rec.fDryVal = q.value(10).toString();
            rec.clAirVal = q.value(11).toString();
            rec.clDryVal = q.value(12).toString();
            rec.fkV1 = q.value(13).toString();
            rec.fkV2 = q.value(14).toString();
            rec.fkV3 = q.value(15).toString();
            rec.fkV4 = q.value(16).toString();
            rec.fkV5 = q.value(17).toString();
            rec.sampleFE1 = q.value(18).toString();
            rec.sampleFE2 = q.value(19).toString();
            rec.clAgno3Vol = q.value(20).toString();
            rec.clEndpointMv = q.value(21).toString();
            rec.hasFRaw = (q.value(22).toInt() != 0);
            rec.fRawAir = q.value(23).toDouble();
            rec.hasClRaw = (q.value(24).toInt() != 0);
            rec.clRawAir = q.value(25).toDouble();
            rec.testTime = q.value(26).toString();
            rec.operatorName = q.value(27).toString();
            rec.remark = q.value(28).toString();
            list.append(rec);
        }
    }
    return list;
}

int DatabaseManager::addExperimentRecord(const ExperimentRecord &rec) {
    if (!isOpen()) return -1;

    const QString now = nowIsoString();
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO experiment_records "
              "(seq_no, test_type, method_name, status, cup_channel, sample_name, weight_str, water_str, "
              "f_air_val, f_dry_val, cl_air_val, cl_dry_val, "
              "fk_v1, fk_v2, fk_v3, fk_v4, fk_v5, sample_f_e1, sample_f_e2, cl_agno3_vol, cl_endpoint_mv, "
              "has_f_raw, f_raw_air, has_cl_raw, cl_raw_air, test_time, operator_name, remark, created_at, updated_at) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(rec.seqNo);
    q.addBindValue(rec.testType);
    q.addBindValue(rec.methodName);
    q.addBindValue(rec.status);
    q.addBindValue(rec.cupChannel);
    q.addBindValue(rec.sampleName);
    q.addBindValue(rec.weightStr);
    q.addBindValue(rec.waterStr);
    q.addBindValue(rec.fAirVal);
    q.addBindValue(rec.fDryVal);
    q.addBindValue(rec.clAirVal);
    q.addBindValue(rec.clDryVal);
    q.addBindValue(rec.fkV1);
    q.addBindValue(rec.fkV2);
    q.addBindValue(rec.fkV3);
    q.addBindValue(rec.fkV4);
    q.addBindValue(rec.fkV5);
    q.addBindValue(rec.sampleFE1);
    q.addBindValue(rec.sampleFE2);
    q.addBindValue(rec.clAgno3Vol);
    q.addBindValue(rec.clEndpointMv);
    q.addBindValue(rec.hasFRaw ? 1 : 0);
    q.addBindValue(rec.fRawAir);
    q.addBindValue(rec.hasClRaw ? 1 : 0);
    q.addBindValue(rec.clRawAir);
    q.addBindValue(rec.testTime);
    q.addBindValue(rec.operatorName);
    q.addBindValue(rec.remark);
    q.addBindValue(now);
    q.addBindValue(now);

    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool DatabaseManager::updateExperimentRecord(const ExperimentRecord &rec) {
    if (!isOpen() || rec.id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE experiment_records SET "
              "seq_no = ?, test_type = ?, method_name = ?, status = ?, cup_channel = ?, sample_name = ?, "
              "weight_str = ?, water_str = ?, f_air_val = ?, f_dry_val = ?, "
              "cl_air_val = ?, cl_dry_val = ?, fk_v1 = ?, fk_v2 = ?, fk_v3 = ?, fk_v4 = ?, fk_v5 = ?, "
              "sample_f_e1 = ?, sample_f_e2 = ?, cl_agno3_vol = ?, cl_endpoint_mv = ?, "
              "has_f_raw = ?, f_raw_air = ?, has_cl_raw = ?, cl_raw_air = ?, "
              "test_time = ?, operator_name = ?, remark = ?, updated_at = ? "
              "WHERE id = ?");
    q.addBindValue(rec.seqNo);
    q.addBindValue(rec.testType);
    q.addBindValue(rec.methodName);
    q.addBindValue(rec.status);
    q.addBindValue(rec.cupChannel);
    q.addBindValue(rec.sampleName);
    q.addBindValue(rec.weightStr);
    q.addBindValue(rec.waterStr);
    q.addBindValue(rec.fAirVal);
    q.addBindValue(rec.fDryVal);
    q.addBindValue(rec.clAirVal);
    q.addBindValue(rec.clDryVal);
    q.addBindValue(rec.fkV1);
    q.addBindValue(rec.fkV2);
    q.addBindValue(rec.fkV3);
    q.addBindValue(rec.fkV4);
    q.addBindValue(rec.fkV5);
    q.addBindValue(rec.sampleFE1);
    q.addBindValue(rec.sampleFE2);
    q.addBindValue(rec.clAgno3Vol);
    q.addBindValue(rec.clEndpointMv);
    q.addBindValue(rec.hasFRaw ? 1 : 0);
    q.addBindValue(rec.fRawAir);
    q.addBindValue(rec.hasClRaw ? 1 : 0);
    q.addBindValue(rec.clRawAir);
    q.addBindValue(rec.testTime);
    q.addBindValue(rec.operatorName);
    q.addBindValue(rec.remark);
    q.addBindValue(nowIsoString());
    q.addBindValue(rec.id);

    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::updateExperimentStatus(int id, const QString &status) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE experiment_records SET status = ?, updated_at = ? WHERE id = ?");
    q.addBindValue(status);
    q.addBindValue(nowIsoString());
    q.addBindValue(id);
    return q.exec();
}

bool DatabaseManager::updateExperimentMethod(int id, const QString &methodName) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE experiment_records SET method_name = ?, updated_at = ? WHERE id = ?");
    q.addBindValue(methodName);
    q.addBindValue(nowIsoString());
    q.addBindValue(id);
    return q.exec();
}

bool DatabaseManager::updateExperimentRemark(int id, const QString &remark) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE experiment_records SET remark = ?, updated_at = ? WHERE id = ?");
    q.addBindValue(remark);
    q.addBindValue(nowIsoString());
    q.addBindValue(id);
    return q.exec();
}

bool DatabaseManager::deleteExperimentRecord(int id) {
    if (!isOpen() || id <= 0) return false;

    QSqlQuery q(m_db);
    q.prepare("DELETE FROM experiment_records WHERE id = ?");
    q.addBindValue(id);
    return q.exec();
}

bool DatabaseManager::updateExperimentSeqNumbers(const QList<QPair<int, int>> &idSeqPairs) {
    if (!isOpen() || idSeqPairs.isEmpty()) return true;

    m_db.transaction();
    QSqlQuery q(m_db);
    q.prepare("UPDATE experiment_records SET seq_no = ? WHERE id = ?");
    if (!idSeqPairs.isEmpty()) {
        for (const auto &pair : idSeqPairs) {
            q.addBindValue(pair.second);
            q.addBindValue(pair.first);
            if (!q.exec()) {
                m_db.rollback();
                return false;
            }
        }
    }
    return m_db.commit();
}

bool DatabaseManager::saveClTitrationPoints(int recordId, const QList<ClTitrationPoint> &points) {
    if (!isOpen() || recordId <= 0) return false;

    m_db.transaction();
    QSqlQuery delQ(m_db);
    delQ.prepare("DELETE FROM cl_titration_points WHERE record_id = ?");
    delQ.addBindValue(recordId);
    if (!delQ.exec()) {
        m_lastError = delQ.lastError().text();
        m_db.rollback();
        return false;
    }

    if (!points.isEmpty()) {
        const QString now = nowIsoString();
        QSqlQuery insQ(m_db);
        insQ.prepare("INSERT INTO cl_titration_points "
                     "(record_id, point_index, volume_ml, voltage_mv, deriv_mv_ml, recorded_at) "
                     "VALUES (?, ?, ?, ?, ?, ?)");
        for (int i = 0; i < points.size(); ++i) {
            const ClTitrationPoint &pt = points[i];
            insQ.addBindValue(recordId);
            insQ.addBindValue(pt.pointIndex > 0 ? pt.pointIndex : (i + 1));
            insQ.addBindValue(pt.volumeMl);
            insQ.addBindValue(pt.voltageMv);
            insQ.addBindValue(pt.deriv);
            insQ.addBindValue(now);
            if (!insQ.exec()) {
                m_lastError = insQ.lastError().text();
                m_db.rollback();
                return false;
            }
        }
    }
    return m_db.commit();
}

QList<ClTitrationPoint> DatabaseManager::loadClTitrationPoints(int recordId) const {
    QList<ClTitrationPoint> list;
    if (!isOpen() || recordId <= 0) return list;

    QSqlQuery q(m_db);
    q.prepare("SELECT point_index, volume_ml, voltage_mv, deriv_mv_ml "
              "FROM cl_titration_points WHERE record_id = ? ORDER BY point_index ASC, id ASC");
    q.addBindValue(recordId);
    if (q.exec()) {
        while (q.next()) {
            list.append({
                q.value(0).toInt(),
                q.value(1).toDouble(),
                q.value(2).toDouble(),
                q.value(3).toDouble()
            });
        }
    }
    return list;
}

// ================= 人员账号与密码管理 =================

QString DatabaseManager::hashPassword(const QString &plainPassword, const QString &saltHex) {
    QString salt = saltHex;
    if (salt.isEmpty()) {
        QByteArray rawSalt(16, 0);
        for (int i = 0; i < 16; ++i) {
            rawSalt[i] = static_cast<char>(QRandomGenerator::global()->bounded(256));
        }
        salt = QString::fromLatin1(rawSalt.toHex());
    }
    const QByteArray payload = (salt + ":" + plainPassword).toUtf8();
    const QByteArray digest = QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex();
    return salt + "$" + QString::fromLatin1(digest);
}

bool DatabaseManager::verifyPasswordHash(const QString &plainPassword, const QString &storedHash) {
    const QStringList parts = storedHash.split('$');
    if (parts.size() != 2) return false;
    const QString expected = hashPassword(plainPassword, parts[0]);
    return expected == storedHash;
}

bool DatabaseManager::createUser(const QString &username, const QString &plainPassword,
                                 const QString &displayName, const QString &role) {
    if (!isOpen() || username.trimmed().isEmpty() || plainPassword.isEmpty()) return false;

    const QString now = nowIsoString();
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO users (username, password_hash, display_name, role, is_active, created_at, updated_at) "
              "VALUES (?, ?, ?, ?, 1, ?, ?)");
    q.addBindValue(username.trimmed());
    q.addBindValue(hashPassword(plainPassword));
    q.addBindValue(displayName.trimmed().isEmpty() ? username.trimmed() : displayName.trimmed());
    q.addBindValue(role.trimmed().isEmpty() ? QStringLiteral("operator") : role.trimmed());
    q.addBindValue(now);
    q.addBindValue(now);

    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::verifyUser(const QString &username, const QString &plainPassword,
                                 UserAccount *outUser) const {
    if (!isOpen() || username.trimmed().isEmpty()) return false;

    QSqlQuery q(m_db);
    q.prepare("SELECT id, username, password_hash, display_name, role, is_active, created_at "
              "FROM users WHERE username = ?");
    q.addBindValue(username.trimmed());
    if (!q.exec() || !q.next()) return false;

    const bool active = (q.value(5).toInt() != 0);
    if (!active) return false;

    const QString storedHash = q.value(2).toString();
    if (!verifyPasswordHash(plainPassword, storedHash)) return false;

    if (outUser) {
        outUser->id = q.value(0).toInt();
        outUser->username = q.value(1).toString();
        outUser->displayName = q.value(3).toString();
        outUser->role = q.value(4).toString();
        outUser->isActive = active;
        outUser->createdAt = q.value(6).toString();
    }
    return true;
}

bool DatabaseManager::updateUserPassword(const QString &username, const QString &newPlainPassword) {
    if (!isOpen() || username.trimmed().isEmpty() || newPlainPassword.isEmpty()) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE users SET password_hash = ?, updated_at = ? WHERE username = ?");
    q.addBindValue(hashPassword(newPlainPassword));
    q.addBindValue(nowIsoString());
    q.addBindValue(username.trimmed());
    return q.exec() && q.numRowsAffected() > 0;
}

bool DatabaseManager::setUserActive(const QString &username, bool active) {
    if (!isOpen() || username.trimmed().isEmpty()) return false;

    QSqlQuery q(m_db);
    q.prepare("UPDATE users SET is_active = ?, updated_at = ? WHERE username = ?");
    q.addBindValue(active ? 1 : 0);
    q.addBindValue(nowIsoString());
    q.addBindValue(username.trimmed());
    return q.exec();
}

bool DatabaseManager::deleteUser(const QString &username) {
    if (!isOpen() || username.trimmed().isEmpty()) return false;

    QSqlQuery q(m_db);
    q.prepare("DELETE FROM users WHERE username = ?");
    q.addBindValue(username.trimmed());
    return q.exec();
}

QList<UserAccount> DatabaseManager::loadUsers() const {
    QList<UserAccount> list;
    if (!isOpen()) return list;

    QSqlQuery q(m_db);
    if (q.exec("SELECT id, username, display_name, role, is_active, created_at FROM users ORDER BY id ASC")) {
        while (q.next()) {
            list.append({
                q.value(0).toInt(),
                q.value(1).toString(),
                q.value(2).toString(),
                q.value(3).toString(),
                q.value(4).toInt() != 0,
                q.value(5).toString()
            });
        }
    }
    return list;
}
