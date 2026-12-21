#pragma once

#include "client.h"

class QByteArray;
class QWidget;

namespace ClientExchange {
QByteArray encodeXml(const QVector<Client> &clients);
bool decodeXml(const QByteArray &bytes, QVector<Client> &clients, QString &error);
}

void exportClients(QWidget *parent, const QVector<Client> &clients, bool xml);
void compareClientFormats(QWidget *parent, const QVector<Client> &clients);
bool importClients(QWidget *parent, QVector<Client> &clients);
