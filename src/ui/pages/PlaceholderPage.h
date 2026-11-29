/**
 * @file PlaceholderPage.h
 * @brief 通用占位页面组件
 *
 * 用于尚未开发完成的导航模块（如“标样参数”、“记录查询”），
 * 以统一的白色圆角卡片风格展示功能说明。
 */

#pragma once

#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

/**
 * @brief 通用功能占位页面
 */
class PlaceholderPage : public QWidget {
    Q_OBJECT

public:
    /**
     * @brief 构造函数
     * @param title 页面主标题
     * @param desc  页面功能简介
     */
    explicit PlaceholderPage(const QString &title, const QString &desc, QWidget *parent = nullptr)
        : QWidget(parent) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(20, 20, 20, 20);

        auto *card = new QFrame();
        card->setObjectName("CardFrame");
        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setAlignment(Qt::AlignCenter);
        cardLayout->setSpacing(12);

        auto *titleLbl = new QLabel(title);
        titleLbl->setStyleSheet("font-size: 20px; font-weight: bold; color: #FF6D00;");
        titleLbl->setAlignment(Qt::AlignCenter);

        auto *descLbl = new QLabel(desc);
        descLbl->setStyleSheet("font-size: 14px; color: #78909C;");
        descLbl->setAlignment(Qt::AlignCenter);

        cardLayout->addWidget(titleLbl);
        cardLayout->addWidget(descLbl);
        layout->addWidget(card);
    }
};
