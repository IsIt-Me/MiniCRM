#include "filemanagerwidget.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString accessGroup(QFileDevice::Permissions permissions,
                    QFileDevice::Permission read, QFileDevice::Permission write,
                    QFileDevice::Permission execute)
{
    return QString(permissions.testFlag(read) ? QLatin1Char('r') : QLatin1Char('-'))
        + (permissions.testFlag(write) ? QLatin1Char('w') : QLatin1Char('-'))
        + (permissions.testFlag(execute) ? QLatin1Char('x') : QLatin1Char('-'));
}

} // namespace

FileManagerWidget::FileManagerWidget(const QString &initialDirectory, QWidget *parent)
    : QWidget(parent)
    , m_model(new QFileSystemModel(this))
    , m_tree(new QTreeView(this))
    , m_directory(new QLabel(this))
    , m_properties(new QLabel(this))
{
    auto *layout = new QVBoxLayout(this);
    auto *directoryRow = new QHBoxLayout;
    auto *chooseDirectory = new QPushButton(tr("Выбрать папку…"), this);
    m_directory->setTextFormat(Qt::PlainText);
    m_directory->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_directory->setWordWrap(true);
    directoryRow->addWidget(m_directory, 1);
    directoryRow->addWidget(chooseDirectory);
    layout->addLayout(directoryRow);

    m_tree->setModel(m_model);
    m_tree->setSortingEnabled(true);
    m_tree->sortByColumn(0, Qt::AscendingOrder);
    m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    layout->addWidget(m_tree, 1);

    m_properties->setTextFormat(Qt::PlainText);
    m_properties->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_properties->setWordWrap(true);
    layout->addWidget(m_properties);

    connect(chooseDirectory, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getExistingDirectory(this, tr("Выберите папку"),
                                                               m_model->rootPath());
        if (!path.isEmpty())
            setDirectory(path);
    });
    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &FileManagerWidget::showProperties);
    connect(m_tree, &QTreeView::doubleClicked, this, &FileManagerWidget::openEntry);
    connect(m_tree, &QTreeView::customContextMenuRequested, this, &FileManagerWidget::showContextMenu);
    connect(m_model, &QFileSystemModel::fileRenamed, this, [this] {
        showProperties(m_tree->currentIndex());
    });
    connect(m_model, &QAbstractItemModel::dataChanged, this, [this] {
        showProperties(m_tree->currentIndex());
    });

    const QFileInfo initial(initialDirectory);
    setDirectory(initial.isDir() && initial.isReadable() ? initial.absoluteFilePath()
                                                         : QDir::homePath());
}

void FileManagerWidget::setDirectory(const QString &path)
{
    const QFileInfo directory(path);
    if (!directory.exists() || !directory.isDir() || !directory.isReadable()) {
        showError(tr("Не удалось открыть папку: %1").arg(path));
        return;
    }
    m_tree->setRootIndex(m_model->setRootPath(directory.absoluteFilePath()));
    m_tree->selectionModel()->clear();
    m_directory->setText(directory.absoluteFilePath());
    showProperties({});
}

void FileManagerWidget::showProperties(const QModelIndex &index)
{
    if (!index.isValid()) {
        m_properties->setText(tr("Выберите файл или папку, чтобы увидеть свойства."));
        return;
    }

    const QFileInfo file(m_model->filePath(index));
    if (!file.exists()) {
        m_properties->setText(tr("Файл больше не существует."));
        return;
    }

    const auto permissions = file.permissions();
    const QString owner = accessGroup(permissions, QFileDevice::ReadOwner,
                                      QFileDevice::WriteOwner, QFileDevice::ExeOwner);
    const QString group = accessGroup(permissions, QFileDevice::ReadGroup,
                                      QFileDevice::WriteGroup, QFileDevice::ExeGroup);
    const QString others = accessGroup(permissions, QFileDevice::ReadOther,
                                       QFileDevice::WriteOther, QFileDevice::ExeOther);
    const QString size = file.isDir() ? tr("Папка") : tr("%1 байт").arg(QLocale().toString(file.size()));
    const QString modified = QLocale().toString(file.lastModified(), QLocale::ShortFormat);

    m_properties->setText(tr("%1\nРазмер: %2  |  Изменён: %3\n"
                             "Права Qt: владелец %4, группа %5, остальные %6")
                          .arg(file.absoluteFilePath(), size, modified, owner, group, others));
}

void FileManagerWidget::openEntry(const QModelIndex &index)
{
    if (!index.isValid())
        return;
    const QString path = m_model->filePath(index);
    if (QFileInfo(path).isDir())
        return; // QTreeView сам разворачивает и сворачивает каталоги.
    if (!checkFile(path))
        return;
    if (!QFileInfo(path).isReadable() || !QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
        showError(tr("Не удалось открыть файл: %1").arg(path));
}

void FileManagerWidget::showContextMenu(const QPoint &position)
{
    const QModelIndex index = m_tree->indexAt(position);
    if (!index.isValid())
        return;

    m_tree->setCurrentIndex(index);
    const QString path = m_model->filePath(index);
    if (m_model->isDir(index))
        return;

    QMenu menu(this);
    auto *open = menu.addAction(tr("Открыть файл"));
    auto *copy = menu.addAction(tr("Копировать…"));
    auto *rename = menu.addAction(tr("Переименовать…"));
    auto *remove = menu.addAction(tr("Удалить…"));
    const QAction *action = menu.exec(m_tree->viewport()->mapToGlobal(position));
    if (action == open)
        openEntry(m_model->index(path));
    else if (action == copy)
        copyFile(path);
    else if (action == rename)
        renameFile(path);
    else if (action == remove)
        deleteFile(path);
}

bool FileManagerWidget::checkFile(const QString &path)
{
    const QFileInfo info(path);
    if (info.isFile() || (info.isSymLink() && !info.isDir()))
        return true;
    showError(tr("Файл не найден или недоступен: %1").arg(path));
    return false;
}

void FileManagerWidget::copyFile(const QString &path)
{
    if (!checkFile(path))
        return;

    const QString destination = QFileDialog::getSaveFileName(this, tr("Копировать файл"), path,
        {}, nullptr, QFileDialog::DontConfirmOverwrite);
    if (destination.isEmpty())
        return;
    if (QFileInfo::exists(destination) || QFileInfo(destination).isSymLink()) {
        showError(tr("Файл назначения уже существует: %1").arg(destination));
        return;
    }

    QFile source(path);
    if (!source.copy(destination))
        showError(tr("Не удалось скопировать файл: %1").arg(source.errorString()));
}

void FileManagerWidget::renameFile(const QString &path)
{
    if (!checkFile(path))
        return;

    const QFileInfo info(path);
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("Переименование файла"), tr("Новое имя:"),
        QLineEdit::Normal, info.fileName(), &accepted);
    if (!accepted || name == info.fileName())
        return;
    if (name.trimmed().isEmpty() || name == "." || name == ".." || name.contains('/')
        || name.contains(QChar(0x5c)) || name.contains(':')) {
        showError(tr("Введите имя файла без компонентов пути."));
        return;
    }

    const QString destination = info.absoluteDir().filePath(name);
    if (QFileInfo::exists(destination) || QFileInfo(destination).isSymLink()) {
        showError(tr("Имя уже занято: %1").arg(name));
        return;
    }

    QFile source(path);
    if (!source.rename(destination))
        showError(tr("Не удалось переименовать файл: %1").arg(source.errorString()));
}

void FileManagerWidget::deleteFile(const QString &path)
{
    if (!checkFile(path))
        return;

    if (QMessageBox::question(this, tr("Удаление файла"),
                              tr("Удалить файл «%1»?").arg(path),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    QFile file(path);
    if (!file.remove())
        showError(tr("Не удалось удалить файл: %1").arg(file.errorString()));
}

void FileManagerWidget::showError(const QString &message)
{
    QMessageBox::warning(this, tr("Файловый менеджер"), message);
}
