#pragma once

#include <QString>
#include <QVector>

struct HelpTopic
{
    QString id;
    QString title;
    QString text;
};

QString bundledUserGuide();
QVector<HelpTopic> findHelpTopics(const QString &guide, const QString &question,
                                 const QString &previousTopic = {});
bool isHelpFollowUp(const QString &question);
