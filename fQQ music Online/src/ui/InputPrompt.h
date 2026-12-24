#ifndef SNOWAR_INPUTPROMPT_H
#define SNOWAR_INPUTPROMPT_H

#include <QDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QString>
#include <QWidget>

// 统一的主题化中文文本输入框：按钮固定显示「确定 / 取消」（避免 Qt 未加载翻译时显示 OK/Cancel）
namespace UiPrompt {

inline bool text(QWidget *parent, const QString &title, const QString &label,
                 QString &value, const QString &initial = QString())
{
    QInputDialog dlg(parent);
    dlg.setWindowTitle(title);
    dlg.setLabelText(label);
    dlg.setOkButtonText(QStringLiteral("确定"));
    dlg.setCancelButtonText(QStringLiteral("取消"));
    dlg.setTextEchoMode(QLineEdit::Normal);
    dlg.setTextValue(initial);
    dlg.setInputMode(QInputDialog::TextInput);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    value = dlg.textValue().trimmed();
    return !value.isEmpty();
}

} // namespace UiPrompt

#endif // SNOWAR_INPUTPROMPT_H
