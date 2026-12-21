#include "adminsettings.h"
#include "postgresstartup.h"

#include <QSettings>
#include <QWidget>
#ifdef Q_OS_WIN
#include <QByteArray>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFormLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSpinBox>
#include <QSqlDatabase>
#include <QTabWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <qt_windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#endif

namespace AdminSettings {
#ifdef Q_OS_WIN
namespace {
QByteArray protectedBytes(const QByteArray &value, bool encrypt)
{
    if (value.isEmpty()) return {};
    DATA_BLOB input{DWORD(value.size()), reinterpret_cast<BYTE *>(const_cast<char *>(value.constData()))}, output{};
    const auto ok = encrypt
        ? CryptProtectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)
        : CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output);
    if (!ok) return {};
    const QByteArray result(reinterpret_cast<const char *>(output.pbData), output.cbData);
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return result;
}

QByteArray verifier(const QString &password, const QByteArray &salt)
{
    BCRYPT_ALG_HANDLE alg{};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
        return {};
    QByteArray input = password.toUtf8(), saltCopy = salt, result(32, '\0');
    const auto status = BCryptDeriveKeyPBKDF2(alg, reinterpret_cast<PUCHAR>(input.data()), ULONG(input.size()),
        reinterpret_cast<PUCHAR>(saltCopy.data()), ULONG(saltCopy.size()), 600000,
        reinterpret_cast<PUCHAR>(result.data()), ULONG(result.size()), 0);
    SecureZeroMemory(input.data(), size_t(input.size()));
    BCryptCloseAlgorithmProvider(alg, 0);
    return status < 0 ? QByteArray{} : result;
}

bool equalVerifier(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != 32 || b.size() != 32) return false;
    unsigned diff = 0;
    for (int i = 0; i < 32; ++i) diff |= uchar(a[i]) ^ uchar(b[i]);
    return diff == 0;
}

bool saveValue(QSettings &settings, const QString &key, const QVariant &value = {})
{
    const bool existed = settings.contains(key);
    const auto previous = settings.value(key);
    if (value.isValid()) settings.setValue(key, value);
    else settings.remove(key);
    settings.sync();
    if (settings.status() == QSettings::NoError) return true;
    if (existed) settings.setValue(key, previous);
    else settings.remove(key);
    settings.sync();
    return false;
}
bool unlock(QWidget *parent)
{
    QSettings settings;
    const auto auth = settings.value("admin/auth").toMap();
    auto salt = auth.value("salt").toByteArray();
    const auto oldVerifier = auth.value("verifier").toByteArray();
    const bool first = !settings.contains("admin/auth");
    const auto title = QObject::tr("Администрирование");
    bool ok = false;
    const auto pass = QInputDialog::getText(parent, title,
        first ? QObject::tr("Задайте пароль администратора (от 12 символов):") : QObject::tr("Пароль администратора:"),
        QLineEdit::Password, {}, &ok);
    if (!ok) return false;
    if (!first) {
        if (pass.size() <= 1024 && salt.size() == 16 && equalVerifier(oldVerifier, verifier(pass, salt))) return true;
        QMessageBox::warning(parent, title, QObject::tr("Неверный пароль администратора."));
        return false;
    }
    if (pass.size() < 12 || pass.size() > 1024) {
        QMessageBox::warning(parent, title, QObject::tr("Пароль должен содержать от 12 до 1024 символов."));
        return false;
    }
    const auto second = QInputDialog::getText(parent, title, QObject::tr("Повторите пароль:"),
        QLineEdit::Password, {}, &ok);
    if (!ok) return false;
    if (pass != second) {
        QMessageBox::warning(parent, title, QObject::tr("Пароли не совпадают."));
        return false;
    }
    salt.resize(16);
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(salt.data()), ULONG(salt.size()),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return false;
    const auto hash = verifier(pass, salt);
    if (hash.isEmpty()) return false;
    if (saveValue(settings, "admin/auth", QVariantMap{{"salt", salt}, {"verifier", hash}})) return true;
    QMessageBox::warning(parent, title, QObject::tr("Не удалось сохранить пароль администратора."));
    return false;
}

bool testDatabase(const Database &profile)
{
    // Load the client library in a Qt Creator build without starting any server.
    if (!prepareLocalPostgres(true).isEmpty()) return false;
    const auto name = QStringLiteral("admin-test-") + QUuid::createUuid().toString();
    bool ok;
    {
        auto db = QSqlDatabase::addDatabase("QPSQL", name);
        db.setHostName(profile.host);
        db.setPort(profile.port);
        db.setDatabaseName(profile.database);
        db.setUserName(profile.user);
        db.setPassword(profile.password);
        db.setConnectOptions("connect_timeout=5");
        ok = db.open();
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return ok;
}

bool testOllama(const Ollama &profile)
{
    QNetworkAccessManager manager;
    auto url = profile.endpoint;
    url.setPath(url.path() + QStringLiteral("/api/tags"));
    QNetworkRequest request(url);
    request.setTransferTimeout(5000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto *reply = manager.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished()) loop.exec(QEventLoop::ExcludeUserInputEvents);
    if (reply->error() != QNetworkReply::NoError) return false;
    const auto models = QJsonDocument::fromJson(reply->readAll()).object().value("models").toArray();
    for (const auto &entry : models) {
        const auto m = entry.toObject().value("name").toString();
        if (m == profile.model || m == profile.model + QStringLiteral(":latest")) return true;
    }
    return false;
}
}
#endif

std::optional<Database> database()
{
#ifdef Q_OS_WIN
    QSettings s;
    const auto p = s.value("admin/database").toMap();
    if (!p.isEmpty()) return Database{p.value("host").toString(), p.value("name").toString(),
        p.value("user").toString(), QString::fromUtf8(protectedBytes(p.value("secret").toByteArray(), false)),
        p.value("port").toInt()};
#endif
    return std::nullopt;
}

void open(QWidget *parent)
{
#ifdef Q_OS_WIN
    if (!unlock(parent)) return;
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Администрирование"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *tabs = new QTabWidget(&dialog);
    layout->addWidget(tabs);
    QSettings settings;
    auto tab = [&](const QString &title) {
        auto *page = new QWidget(tabs);
        tabs->addTab(page, title);
        return new QFormLayout(page);
    };
    auto field = [](QFormLayout *form, const QString &label, const QString &value) {
        auto *edit = new QLineEdit(value);
        form->addRow(label, edit);
        return edit;
    };
    auto report = [&](bool ok, const QString &body) {
        if (ok) QMessageBox::information(&dialog, dialog.windowTitle(), body);
        else QMessageBox::warning(&dialog, dialog.windowTitle(), body);
    };
    const auto pg = database().value_or(Database{
        qEnvironmentVariable("PGHOST", "localhost"), qEnvironmentVariable("PGDATABASE", "minicrm"),
        qEnvironmentVariable("PGUSER", "postgres"), {}, qEnvironmentVariable("PGPORT", "5432").toInt()});
    auto *dbForm = tab(QStringLiteral("PostgreSQL"));
    auto *host = field(dbForm, QObject::tr("Адрес:"), pg.host);
    auto *port = new QSpinBox(&dialog);
    port->setRange(1, 65535);
    port->setValue(pg.port > 0 && pg.port <= 65535 ? pg.port : 5432);
    dbForm->addRow(QObject::tr("Порт:"), port);
    auto *name = field(dbForm, QObject::tr("База:"), pg.database);
    auto *user = field(dbForm, QObject::tr("Пользователь:"), pg.user);
    auto *secret = field(dbForm, QObject::tr("Пароль:"), pg.password);
    secret->setEchoMode(QLineEdit::Password);
    auto addActions = [&](QFormLayout *form, const QString &key, auto action) {
        auto *test = new QPushButton(QObject::tr("Проверить подключение"));
        auto *save = new QPushButton(QObject::tr("Проверить и сохранить"));
        auto *reset = new QPushButton(QObject::tr("Убрать сохранённый профиль"));
        form->addRow(test);
        form->addRow(save);
        form->addRow(reset);
        QObject::connect(test, &QPushButton::clicked, &dialog, [=]{ action(false); });
        QObject::connect(save, &QPushButton::clicked, &dialog, [=]{ action(true); });
        QObject::connect(reset, &QPushButton::clicked, &dialog, [&, key]{
            if (QMessageBox::question(&dialog, dialog.windowTitle(), QObject::tr("Вернуть обычные настройки подключения?"))
                    != QMessageBox::Yes) return;
            const bool ok = saveValue(settings, key);
            report(ok, ok
                ? QObject::tr("Сохранённый профиль удалён. Перезапустите MiniCRM.") : QObject::tr("Не удалось удалить профиль."));
        });
    };
    addActions(dbForm, "admin/database", [&](bool save) {
        const Database p{host->text().trimmed(), name->text().trimmed(), user->text().trimmed(), secret->text(), port->value()};
        if (p.host.isEmpty() || p.database.isEmpty() || p.user.isEmpty() ||
                p.host.contains(',') || p.host.contains('/') || p.host.contains(' ')) {
            report(false, QObject::tr("Укажите один адрес сервера, базу и пользователя."));
            return;
        }
        if (!testDatabase(p)) {
            report(false, QObject::tr("Не удалось подключиться. Проверьте драйвер QPSQL, адрес и данные входа. Прежний профиль не изменён."));
            return;
        }
        bool ok = true;
        if (save) {
            const auto sealed = protectedBytes(p.password.toUtf8(), true);
            if (!p.password.isEmpty() && sealed.isEmpty()) {
                report(false, QObject::tr("Windows не смогла защитить пароль. Прежний профиль не изменён."));
                return;
            }
            ok = saveValue(settings, "admin/database", QVariantMap{{"host", p.host}, {"port", p.port}, {"name", p.database},
                {"user", p.user}, {"secret", sealed}});
        }
        report(ok, !ok ? QObject::tr("Не удалось сохранить профиль.") : save
            ? QObject::tr("Профиль сохранён. Перезапустите MiniCRM для смены подключения.")
            : QObject::tr("Подключение работает. Карточки не изменены."));
    });
    const auto ai = ollama().value_or(Ollama{QUrl(QStringLiteral("http://127.0.0.1:11434")), QStringLiteral("qwen3.5:4b")});
    auto *aiForm = tab(QStringLiteral("Ollama"));
    auto *address = field(aiForm, QObject::tr("Адрес сервера:"), ai.endpoint.toString());
    auto *model = field(aiForm, QObject::tr("Имя модели:"), ai.model);
    addActions(aiForm, "admin/ollama", [&](bool save) {
        Ollama p{QUrl(address->text().trimmed(), QUrl::StrictMode), model->text().trimmed()};
        if (!p.endpoint.isValid() || p.endpoint.host().isEmpty() || p.endpoint.hasFragment() ||
            p.endpoint.hasQuery() || !p.endpoint.userInfo().isEmpty() ||
            (p.endpoint.scheme() != "http" && p.endpoint.scheme() != "https") || p.model.isEmpty()) {
            report(false, QObject::tr("Введите корректный HTTP(S)-адрес сервера и имя модели."));
            return;
        }
        auto path = p.endpoint.path();
        while (path.endsWith('/')) path.chop(1);
        p.endpoint.setPath(path);
        const auto h = p.endpoint.host().toLower();
        if (h != "localhost" && h != "127.0.0.1" && h != "::1" &&
            QMessageBox::question(&dialog, dialog.windowTitle(), QObject::tr(
                "Этот сервер находится вне компьютера. После сохранения вопросы и сводки графиков будут отправляться на указанный сервер. Продолжить?")) != QMessageBox::Yes)
            return;
        if (!testOllama(p)) {
            report(false, QObject::tr("Сервер не ответил или указанной модели нет. Прежний профиль не изменён."));
            return;
        }
        const bool ok = !save || saveValue(settings, "admin/ollama",
            QVariantMap{{"endpoint", p.endpoint}, {"model", p.model}});
        report(ok, !ok ? QObject::tr("Не удалось сохранить профиль.") : save
            ? QObject::tr("Профиль сохранён. Перезапустите MiniCRM для применения настроек.")
            : QObject::tr("Сервер доступен, модель найдена."));
    });
    auto *close = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    QObject::connect(close, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(close);
    dialog.exec();
#else
    Q_UNUSED(parent);
#endif
}
}
