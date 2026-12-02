/**
 * @file main.cpp
 * @brief 智能氟氯元素分析仪上位机系统程序入口
 *
 * 负责初始化 Qt 应用程序实例、统一切换为 Fusion 跨平台风格、
 * 强制应用浅色调色板、初始化程序同级目录下的本地 SQLite 数据库，
 * 最后创建并显示主窗口。
 */

#include "db/DatabaseManager.h"
#include "style/AppStyle.h"
#include "ui/AnalyzerMainWindow.h"

#include <QApplication>
#include <QMessageBox>
#include <QStyleFactory>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    // 使用 Fusion 风格，保证 macOS 与 Windows 下控件外观一致
    app.setStyle(QStyleFactory::create("Fusion"));

    // 强制使用浅色调色板，避免 macOS 系统深色模式下文字反白导致看不清
    app.setPalette(AppStyle::createLightPalette(app.palette()));

    // 初始化本地 SQLite 数据库（存放在程序同级目录下）
    if (!DatabaseManager::instance().initialize()) {
        QMessageBox::warning(
            nullptr,
            "数据库初始化警告",
            QString("本地数据库打开失败，数据将无法持久化保存：\n%1\n路径：%2")
                .arg(DatabaseManager::instance().lastError(),
                     DatabaseManager::instance().databasePath()));
    }

    // 创建并显示主窗口
    AnalyzerMainWindow window;
    window.show();

    const int exitCode = app.exec();
    DatabaseManager::instance().close();
    return exitCode;
}
