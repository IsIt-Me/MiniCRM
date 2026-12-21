#include "adminsettings.h"

#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QInputDialog>
#include <QMessageBox>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <iostream>

namespace {
bool runDialog(const QStringList &passwords, bool expectAdmin)
{
    int entered = 0;
    bool adminSeen = false, warningSeen = false, timedOut = false;
    QElapsedTimer clock;
    clock.start();
    QTimer driver;
    QObject::connect(&driver, &QTimer::timeout, &driver, [&] {
        auto *active = QApplication::activeModalWidget();
        auto *dialog = qobject_cast<QDialog *>(active);
        if (!dialog) return;
        if (clock.elapsed() > 7000) {
            timedOut = true;
            dialog->reject();
        } else if (auto *input = qobject_cast<QInputDialog *>(active)) {
            if (entered >= passwords.size()) {
                dialog->reject();
                return;
            }
            input->setTextValue(passwords.at(entered++));
            dialog->accept();
        } else if (qobject_cast<QMessageBox *>(active)) {
            warningSeen = true;
            dialog->done(QMessageBox::Ok);
        } else if (auto *tabs = active->findChild<QTabWidget *>()) {
            adminSeen = tabs->count() == 2 && tabs->tabText(0) == QStringLiteral("PostgreSQL")
                       && tabs->tabText(1) == QStringLiteral("Ollama");
            dialog->reject();
        }
    });
    driver.start(25);
    AdminSettings::open(nullptr);
    return !timedOut && entered == passwords.size() && adminSeen == expectAdmin
        && warningSeen == !expectAdmin;
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QTemporaryDir storage;
    if (!storage.isValid()) return 2;
    QCoreApplication::setOrganizationName(QStringLiteral("MiniCRM-test"));
    QCoreApplication::setApplicationName(QStringLiteral("AdminPassword"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, storage.path());

    const QString correct = QStringLiteral("isolated-test-password");
    if (!runDialog({correct, correct}, true)) {
        std::cerr << "Initial password confirmation and settings dialog failed\n";
        return 1;
    }
    const auto record = QSettings().value(QStringLiteral("admin/auth")).toMap();
    if (record.value(QStringLiteral("salt")).toByteArray().size() != 16
        || record.value(QStringLiteral("verifier")).toByteArray().size() != 32
        || record.contains(QStringLiteral("password"))) {
        std::cerr << "Password verifier was not stored in the expected format\n";
        return 1;
    }
    if (!runDialog({QStringLiteral("incorrect-test-password")}, false) || !runDialog({correct}, true)) {
        std::cerr << "Password gate did not reject or accept credentials as expected\n";
        return 1;
    }
    return 0;
}