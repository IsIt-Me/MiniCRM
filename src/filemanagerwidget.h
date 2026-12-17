#ifndef FILEMANAGERWIDGET_H
#define FILEMANAGERWIDGET_H

#include <QWidget>

class QFileSystemModel;
class QLabel;
class QModelIndex;
class QTreeView;

class FileManagerWidget : public QWidget
{
public:
    explicit FileManagerWidget(const QString &initialDirectory, QWidget *parent = nullptr);

private:
    void setDirectory(const QString &path);
    void showProperties(const QModelIndex &index);
    void openEntry(const QModelIndex &index);
    void showContextMenu(const QPoint &position);
    void copyFile(const QString &path);
    void renameFile(const QString &path);
    void deleteFile(const QString &path);
    bool checkFile(const QString &path);
    void showError(const QString &message);

    QFileSystemModel *m_model;
    QTreeView *m_tree;
    QLabel *m_directory;
    QLabel *m_properties;
};

#endif
