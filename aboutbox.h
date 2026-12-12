#ifndef ABOUTBOX_H
#define ABOUTBOX_H

#include <QDialog>
#include <QScopedPointer>

namespace Ui {
class AboutBox;
}

class AboutBox : public QDialog
{
    Q_OBJECT

public:
    explicit AboutBox(QWidget *parent = nullptr);
    ~AboutBox();

    Q_DISABLE_COPY_MOVE(AboutBox)

private:
    QScopedPointer<Ui::AboutBox> ui;
};

#endif // ABOUTBOX_H
