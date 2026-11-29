/**
 * @file main.cpp
 * @brief 智能氟氯元素分析仪上位机系统程序入口
 *
 * 负责初始化 Qt 应用程序实例、统一切换为 Fusion 跨平台风格，
 * 并强制应用浅色调色板，最后创建并显示主窗口。
 */

#include "style/AppStyle.h"
#include "ui/AnalyzerMainWindow.h"

#include <QApplication>
#include <QStyleFactory>

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

    // 使用 Fusion 风格，保证 macOS 与 Windows 下控件外观一致
    app.setStyle(QStyleFactory::create("Fusion"));

    // 强制使用浅色调色板，避免 macOS 系统深色模式下文字反白导致看不清
    app.setPalette(AppStyle::createLightPalette(app.palette()));

    // 创建并显示主窗口
    AnalyzerMainWindow window;
    window.show();

    return app.exec();
}
