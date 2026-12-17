#pragma once

#include "client.h"

class QWidget;

void exportClients(QWidget *parent, const QVector<Client> &clients, bool xml);
void compareClientFormats(QWidget *parent, const QVector<Client> &clients);
bool importClients(QWidget *parent, QVector<Client> &clients);
