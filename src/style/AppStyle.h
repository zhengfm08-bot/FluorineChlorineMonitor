/**
 * @file AppStyle.h
 * @brief 全局界面样式与浅色调色板配置
 *
 * 集中定义应用程序的颜色主题、卡片容器、橙色主/次按钮、
 * 表格表头、输入控件及滚动条等 QSS 样式规则，方便统一调整视觉风格。
 */

#pragma once

#include <QPalette>
#include <QString>

namespace AppStyle {

/**
 * @brief 构建浅色调色板，防止系统深色主题覆盖导致文本与背景对比度不足
 * @param basePalette 应用程序当前基础调色板
 * @return 配置完成后的浅色调色板
 */
inline QPalette createLightPalette(QPalette basePalette) {
    basePalette.setColor(QPalette::Window, QColor("#F4F6F9"));         // 主窗口浅灰背景
    basePalette.setColor(QPalette::WindowText, QColor("#2C3E50"));     // 全局深灰文本
    basePalette.setColor(QPalette::Base, QColor("#FFFFFF"));           // 输入框/表格底色
    basePalette.setColor(QPalette::AlternateBase, QColor("#FAFAFA"));  // 表格交替行底色
    basePalette.setColor(QPalette::Text, QColor("#2C3E50"));           // 输入框文本颜色
    basePalette.setColor(QPalette::Button, QColor("#FFFFFF"));         // 按钮默认底色
    basePalette.setColor(QPalette::ButtonText, QColor("#2C3E50"));     // 按钮默认文字颜色
    basePalette.setColor(QPalette::BrightText, QColor("#FFFFFF"));     // 高亮反白文字
    basePalette.setColor(QPalette::Highlight, QColor("#FFE0B2"));      // 选中项浅橙背景
    basePalette.setColor(QPalette::HighlightedText, QColor("#2C3E50"));// 选中项深灰文字
    return basePalette;
}

/**
 * @brief 返回主界面全局 QSS 样式表
 */
inline QString mainStyleSheet() {
    return QStringLiteral(R"(
        QMainWindow, QDialog { background-color: #F4F6F9; }
        QWidget { font-family: -apple-system, "PingFang SC", "Helvetica Neue", sans-serif; color: #2C3E50; }

        /* 左侧导航栏 */
        QListWidget {
            background-color: #FFFFFF;
            border: none;
            border-right: 1px solid #E0E6ED;
            font-size: 15px;
            font-weight: 500;
            outline: none;
            padding-top: 15px;
        }
        QListWidget::item {
            height: 48px;
            padding-left: 20px;
            border-left: 4px solid transparent;
            color: #546E7A;
        }
        QListWidget::item:hover {
            background-color: #FFF3E0;
            color: #FF6D00;
        }
        QListWidget::item:selected {
            background-color: #FFF3E0;
            color: #FF6D00;
            font-weight: bold;
            border-left: 4px solid #FF6D00;
        }

        /* 白色圆角卡片容器 */
        QFrame#CardFrame {
            background-color: #FFFFFF;
            border-radius: 8px;
            border: 1px solid #E4E7ED;
        }

        /* 橙色实心主按钮（用于核心操作：开始实验、增加样品、下发参数等） */
        QPushButton#PrimaryBtn {
            background-color: #FF6D00;
            color: #FFFFFF;
            border: none;
            border-radius: 6px;
            padding: 8px 16px;
            font-size: 14px;
            font-weight: bold;
        }
        QPushButton#PrimaryBtn:hover { background-color: #FF8F00; }
        QPushButton#PrimaryBtn:pressed { background-color: #E65100; }

        /* 橙色描边次级按钮（用于辅助操作：升温、初始化、刷新等） */
        QPushButton#SecondaryBtn {
            background-color: #FFFFFF;
            color: #FF6D00;
            border: 1.5px solid #FF6D00;
            border-radius: 6px;
            padding: 8px 14px;
            font-size: 14px;
            font-weight: bold;
        }
        QPushButton#SecondaryBtn:hover { background-color: #FFF3E0; }

        /* 警告/停止状态按钮（红色，用于停止实验、紧急复位） */
        QPushButton#DangerBtn {
            background-color: #E53935;
            color: #FFFFFF;
            border: none;
            border-radius: 6px;
            padding: 8px 16px;
            font-size: 14px;
            font-weight: bold;
        }
        QPushButton#DangerBtn:hover { background-color: #EF5350; }

        /* 紧凑型小按钮（用于硬件调试等密集操作区） */
        QPushButton#SmallPrimaryBtn {
            background-color: #FF6D00;
            color: #FFFFFF;
            border: none;
            border-radius: 5px;
            padding: 4px 10px;
            font-size: 12px;
            font-weight: bold;
        }
        QPushButton#SmallPrimaryBtn:hover { background-color: #FF8F00; }
        QPushButton#SmallPrimaryBtn:pressed { background-color: #E65100; }

        QPushButton#SmallSecondaryBtn {
            background-color: #FFFFFF;
            color: #FF6D00;
            border: 1.5px solid #FF6D00;
            border-radius: 5px;
            padding: 4px 10px;
            font-size: 12px;
            font-weight: bold;
        }
        QPushButton#SmallSecondaryBtn:hover { background-color: #FFF3E0; }

        QLabel { color: #2C3E50; }
        QScrollArea#TransparentScroll, QWidget#TransparentScroll {
            background: transparent;
            border: none;
        }

        /* 输入控件样式（文本、下拉框、数值微调框） */
        QLineEdit, QComboBox, QDoubleSpinBox, QSpinBox {
            background-color: #FFFFFF;
            color: #2C3E50;
            border: 1px solid #CFD8DC;
            border-radius: 5px;
            padding: 6px 10px;
            font-size: 14px;
        }
        QLineEdit:focus, QComboBox:focus, QDoubleSpinBox:focus, QSpinBox:focus {
            border: 1.5px solid #FF6D00;
        }

        /* 数据表格与表头样式 */
        QTableWidget {
            background-color: #FFFFFF;
            border: 1px solid #E4E7ED;
            border-radius: 6px;
            gridline-color: #F0F2F5;
            font-size: 13px;
            selection-background-color: #FFE0B2;
            selection-color: #2C3E50;
        }
        QHeaderView::section {
            background-color: #FAFAFA;
            color: #37474F;
            font-weight: bold;
            padding: 8px;
            border: none;
            border-bottom: 2px solid #FF6D00;
            border-right: 1px solid #EEEEEE;
        }

        /* 水平滚动条样式 */
        QScrollBar:horizontal {
            height: 10px;
            background: #F4F6F9;
            border-radius: 5px;
        }
        QScrollBar::handle:horizontal {
            background: #CFD8DC;
            border-radius: 5px;
            min-width: 30px;
        }
        QScrollBar::handle:horizontal:hover {
            background: #B0BEC5;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
            width: 0px;
        }

        /* 右键上下文菜单样式 */
        QMenu {
            background-color: #FFFFFF;
            border: 1px solid #E0E6ED;
            border-radius: 6px;
            padding: 4px;
        }
        QMenu::item {
            padding: 6px 18px;
            border-radius: 4px;
            font-size: 13px;
        }
        QMenu::item:selected {
            background-color: #FFF3E0;
            color: #FF6D00;
        }

        /* 右侧设备运行状态指标卡片 */
        QFrame#StatusMetricBox {
            background-color: #FAFBFC;
            border: 1px solid #E4E7ED;
            border-radius: 6px;
        }
    )");
}

} // namespace AppStyle
