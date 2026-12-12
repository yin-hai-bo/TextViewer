#include "lineheightdialog.h"

#include "ui_lineheightdialog.h"

#include <QtGlobal>

static int validateValue(int value, const QSpinBox & spinBox)
{
    return qBound(spinBox.minimum(), value, spinBox.maximum());
}

LineHeightDialog::LineHeightDialog(QWidget * parent, Config & config)
    : QDialog(parent)
    , ui(new Ui::LineHeightDialog)
{
    ui->setupUi(this);
    int value = validateValue(config.lineHeight(), *ui->spinBox);
    ui->spinBox->setValue(value);
}

int LineHeightDialog::lineHeight() const
{
    return validateValue(ui->spinBox->value(), *ui->spinBox);
}

LineHeightDialog::~LineHeightDialog() = default;
