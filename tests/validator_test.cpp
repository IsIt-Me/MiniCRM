#include "validator.h"

#include <QCoreApplication>

#include <iostream>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 2) {
        std::cerr << "Expected one test case name\n";
        return 2;
    }

    // Start from a valid card; change only the fields relevant to this case.
    Client client;
    client.name = QStringLiteral("Demo Client");
    client.email = QStringLiteral("demo@example.com");
    QString expectedField;
    const auto &test = args.at(1);
    if (test == QStringLiteral("blank_name")) {
        client.name = QStringLiteral("   ");
        expectedField = QStringLiteral("name");
    } else if (test == QStringLiteral("missing_contact")) {
        client.email.clear();
        // Phone starts empty.
        expectedField = QStringLiteral("phone");
    } else if (test != QStringLiteral("email_without_phone")) {
        std::cerr << "Unknown validator test: " << test.toStdString() << '\n';
        return 2;
    }

    Validator validator;
    const bool expectedValid = expectedField.isEmpty();
    const bool accepted = validator.validateClient(client);
    if (accepted != expectedValid || validator.lastField() != expectedField ||
        validator.lastError().isEmpty() != expectedValid) {
        std::cerr << test.toStdString() << ": expected accepted=" << expectedValid
                  << ", field='" << expectedField.toStdString() << "'; got accepted=" << accepted
                  << ", field='" << validator.lastField().toStdString() << "'\n";
        return 1;
    }
    return 0;
}
